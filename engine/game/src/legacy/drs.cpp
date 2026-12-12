#include "legacy.hpp"

#include "../debug.hpp"
#include "../engine/endian.h"

#include <stdexcept>
#include <string>
#include <filesystem>
#include <algorithm>
#include <cctype>

namespace aoe {

namespace io {

/** Array of resource items. */
struct IO_DrsList final {
	uint32_t type;   /**< Data Resource format. */
	uint32_t offset; /**< Raw offset in archive. */
	uint32_t size;   /**< Size in bytes. */
};

struct DrsHdr final {
	char copyright[40];
	char version[16];
	uint32_t nlist;
	uint32_t listend;
};

DRS::DRS(const std::string &path, bool layer_expansion) : cf(path.c_str()), typed_items(), expansion() {
	ZoneScoped;

	DrsHdr hdr{ 0 };
	cf.read(&hdr, 1);

	hdr.nlist = le32toh(hdr.nlist);
	hdr.listend = le32toh(hdr.listend);

	//printf("%40s %16s\nnlist=%u, listend=%u\n", hdr.copyright, hdr.version, hdr.nlist, hdr.listend);

	// populate list of items

	// read lists
	std::vector<IO_DrsList> lists(hdr.nlist, { 0 });
	//cf.read((char*)lists.data(), hdr.nlist * sizeof(IO_DrsList));
	cf.read(lists.data(), hdr.nlist);

	// parse lists
	for (IO_DrsList &l : lists) {
		l.type = le32toh(l.type);
		l.offset = le32toh(l.offset);
		l.size = le32toh(l.size);

#ifdef BB_IOS
		if (l.type == 0x73687020u) // "shp " table, not used by the engine
			continue;
#endif
		// find list start
		cf.seek(l.offset, SEEK_SET);

		for (uint_fast32_t i = 0; i < l.size; ++i) {
			DrsItem item{ 0 };
			cf.read(&item, 1);

			item.id = le32toh(item.id);
			item.offset = le32toh(item.offset);
			item.size = le32toh(item.size);

			auto ins = typed_items[l.type].emplace(item);

			if (!ins.second) {
#ifdef BB_IOS
				fprintf(stderr, "DRS %s: duplicate ID %u ignored\n", path.c_str(), (unsigned)item.id);
				continue;
#else
				throw std::runtime_error(std::string("duplicate ID: ") + std::to_string(item.id));
#endif
			}
		}
	}

	// Rise of Rome overrides data/ entries by type + id and supplies additional sprites (e.g. Roman granary 722).
	if (layer_expansion) {
		std::filesystem::path base(path);
		std::string dir = base.parent_path().filename().string();
		std::transform(dir.begin(), dir.end(), dir.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		if (dir == "data") {
			auto extra = base.parent_path().parent_path() / "data2" / base.filename();
			if (std::filesystem::is_regular_file(extra)) expansion.reset(new DRS(extra.string(), false));
		}
	}
}

bool DRS::contains(DrsId id, DrsKind kind) const {
	if (expansion && expansion->contains(id, kind)) return true;
	auto table = typed_items.find((uint32_t)kind);
	return table != typed_items.end() && table->second.count(DrsItem{ (uint32_t)id, 0, 0 }) != 0;
}

}

}
