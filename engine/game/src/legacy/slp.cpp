#include "legacy.hpp"

#include "../debug.hpp"

#include "../engine/endian.h"

#include <except.hpp>
#include <minmax.hpp>
#include <string.hpp>

namespace aoe {

namespace io {

struct SlpFrameInfo final {
	uint32_t cmd_table_offset;
	uint32_t outline_table_offset;
	uint32_t palette_offset;
	uint32_t properties;
	int32_t width, height;
	int32_t hotspot_x, hotspot_y;
};

Slp DRS::open_slp(DrsId k) {
	ZoneScoped;
	if (expansion && expansion->contains(k, DrsKind::slp)) return expansion->open_slp(k);
	const auto &items = typed_items[(uint32_t)DrsKind::slp];
	uint32_t id = (uint32_t)k;
	DrsItem key{ id, 0, 0 };
	auto it = items.find(key);
	if (it == items.end())
		throw std::runtime_error(std::string("invalid Slp ID: ") + std::to_string(id));

	Slp slp;
	const DrsItem &item = *it;

	// define the memlayout
	struct SlpHdr {
		char version[4];
		int32_t frame_count;
		char comment[24];
	} hdr;

	// fetch data
	off_t end = 0;
	int ret = cf.try_seek(end, SEEK_END);

	off_t start = item.offset;

	cf.try_seek(start, SEEK_SET);
	cf.read(&hdr, 1);

	// parse header
	cstrncpy(slp.version, hdr.version, 4);
	cstrncpy(slp.comment, hdr.comment, 24);

	int32_t frames = hdr.frame_count;

	std::vector<SlpFrameInfo> fi;

	{
		ZoneScopedN("parse frames");
		// parse frames (if available)
		if (frames <= 0)
			return slp;

		fi.resize(frames);
		cf.read(fi.data(), frames);

		for (auto &f : fi) {
			f.outline_table_offset = le32toh(f.outline_table_offset);
			f.cmd_table_offset = le32toh(f.cmd_table_offset);
		}
	}

	// these containers help with estimating how big a frame really is
	std::vector<uint32_t> edge_offset, cmd_offset;

	for (auto &f : fi) {
		edge_offset.emplace_back(f.outline_table_offset);
		cmd_offset.emplace_back(f.cmd_table_offset);
	}

	std::sort(edge_offset.begin(), edge_offset.end());
	std::sort(cmd_offset.begin(), cmd_offset.end());

	for (SlpFrameInfo &f : fi) {
		ZoneScopedN("frame info");
		SlpFrame &sf = slp.frames.emplace_back();

		if (f.width < 0 || f.height < 0)
			throw std::runtime_error("negative image dimensions");

		sf.w = f.width;
		sf.h = f.height;
		sf.hotspot_x = f.hotspot_x;
		sf.hotspot_y = f.hotspot_y;

		// read frame data
		// read frame row edge
		cf.seek(start + f.outline_table_offset, SEEK_SET);

		sf.frameEdges.resize(f.height);
		cf.read(sf.frameEdges.data(), f.height);

		for (SlpFrameRowEdge &e : sf.frameEdges) {
			e.left_space = le16toh(e.left_space);
			e.right_space = le16toh(e.right_space);
		}

		// Even a one-pixel frame needs a run, color byte and end marker.
		// Read the row table instead of estimating the size from pixel count.
		uint32_t first=f.cmd_table_offset+4u*f.height;
		uint32_t last=item.size;
		for (const auto *offsets : {&edge_offset,&cmd_offset}) {
			auto next=std::lower_bound(offsets->begin(),offsets->end(),first);
			if (next!=offsets->end()) last=std::min(last,*next);
		}
		if (first>last || start+last>end) throw std::runtime_error("Invalid SLP frame bounds");
		cf.seek(start+f.cmd_table_offset,SEEK_SET);
		sf.row_offsets.resize(f.height);
		cf.read(sf.row_offsets.data(),f.height);
		for (auto &row : sf.row_offsets) row=le32toh(row)-first;
		sf.cmd.resize(last-first);
		cf.read(sf.cmd.data(),sf.cmd.size());
	}

	return slp;
}

}

}
