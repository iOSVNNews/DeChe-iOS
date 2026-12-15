#include "../terrain.hpp"
#include "../pc_maps.hpp"
#include <algorithm>
#include <fstream>
#include <cstring>
#include <cstdlib>
#define MINIZ_HEADER_FILE_ONLY
#include <miniz.c>

namespace aoe {

// Original .cpn directory entries contain a size, offset, title and filename.
// A scenario has an uncompressed header followed by raw DEFLATE data.
bool Terrain::campaign_map(const std::string &root, unsigned map, std::vector<unsigned char> &raw) {
	CampaignData unused;
	return campaign_scenario(root, map, raw, unused);
}

bool Terrain::campaign_scenario(const std::string &root, unsigned map, std::vector<unsigned char> &raw,
                                CampaignData &out, bool align_with_objects) {
	raw.clear();
	out = CampaignData{};
	if (root.empty() || map >= pc_map_count || h != w || w != pc_maps[map].size) return false;
	const auto &source = pc_maps[map];
	unsigned index = source.ordinal;
	std::ifstream in(root + "/" + source.path, std::ios::binary | std::ios::ate);
	if (!in || in.tellg() < 264 || in.tellg() > 32*1024*1024) return false;
	std::vector<unsigned char> pack((size_t)in.tellg());
	in.seekg(0);
	if (!in.read((char*)pack.data(), pack.size())) return false;
	auto word = [](const unsigned char *p) -> uint32_t {
		return p[0] | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
	};
	auto u16le = [](const unsigned char *p) -> uint16_t {
		return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
	};
	auto f32le = [&](const unsigned char *p) -> float {
		uint32_t bits = word(p);
		float val = 0;
		std::memcpy(&val, &bits, 4);
		return val;
	};
	size_t entry = 264 + 520*index;
	if (index >= word(&pack[260]) || entry+8 > pack.size()) return false;
	size_t len = word(&pack[entry]), start = word(&pack[entry+4]);
	if (len < 24 || start+len > pack.size()) return false;
	size_t header = 8ull + word(&pack[start+4]);
	if (header >= len) return false;
	// Extract mission instructions from uncompressed scenario header.
	if (start + 20 <= start + header) {
		uint32_t ilen = word(&pack[start + 16]);
		if (20ull + ilen <= header) {
			out.instructions.assign(reinterpret_cast<const char*>(&pack[start + 20]), ilen);
			while (!out.instructions.empty() && out.instructions.back() == '\0') out.instructions.pop_back();
		}
	}
	std::vector<unsigned char> data(8*1024*1024);
	size_t size = tinfl_decompress_mem_to_mem(data.data(), data.size(), &pack[start+header], len-header, 0);
	if (size > data.size()) return false;
	// Terrain section follows the separator and two little-endian dimensions.
	const size_t count = size_t(w)*h;
	for (size_t pos=0; pos+12+count*3 <= size; ++pos) {
		if (data[pos]!=0x9d || word(&data[pos])!=0xffffff9d ||
		    word(&data[pos+4])!=w || word(&data[pos+8])!=h) continue;
		// Parse player starting resources and placed objects immediately after terrain.
		size_t q = pos + 12 + count * 3;
		if (q + 4 + 128 <= size) {
			uint32_t np = word(&data[q]);
			if (np >= 2 && np <= 9) {
				out.num_players = np;
				q += 4;
				for (unsigned i = 0; i < 8; ++i) {
					float f = f32le(&data[q + i * 16]);
					float wd = f32le(&data[q + i * 16 + 4]);
					float g = f32le(&data[q + i * 16 + 8]);
					float st = f32le(&data[q + i * 16 + 12]);
					out.players[i].food = int(std::max(0.f, std::min(50000.f, f)));
					out.players[i].wood = int(std::max(0.f, std::min(50000.f, wd)));
					out.players[i].gold = int(std::max(0.f, std::min(50000.f, g)));
					out.players[i].stone = int(std::max(0.f, std::min(50000.f, st)));
				}
				q += 128;
				unsigned pid = 0;
				for (; pid < np && q + 4 <= size; ++pid) {
					uint32_t cnt = word(&data[q]);
					q += 4;
					if (cnt > 25000 || q + size_t(cnt) * 23 > size) break;
					for (uint32_t i = 0; i < cnt; ++i) {
						const unsigned char *rec = &data[q];
						float x = f32le(rec), y = f32le(rec + 4);
						uint16_t ut = u16le(rec + 16);
						float rot = f32le(rec + 19);
						if (x >= 0 && x < float(w) && y >= 0 && y < float(h))
							out.objects.push_back({pid, ut, x, y, rot, word(rec + 12)});
						q += 23;
					}
				}
				// Only use the object roster if every owner block was read.
				out.roster_complete = pid == np;
				// CPN / CPX 1.10 and 1.11: Gaia plus eight player records.
				// Each player has a variable name AND a variable number of
				// 44-byte objectives before the next player. Never scan for names.
				if (out.roster_complete && q + 4 <= size) {
					const uint32_t rows = word(&data[q]);
					q += 4;
					unsigned i = 0;
					for (; i < 8 && i + 1 < rows && q + 2 <= size; ++i) {
						const uint16_t nlen = u16le(&data[q]);
						q += 2;
						if (nlen > 64 || q + nlen + 15 + 9 > size) break;
						if (!i) {
							auto &name = out.players[0].name;
							name.assign(reinterpret_cast<const char*>(&data[q]), nlen);
							while (!name.empty() && name.back() == '\0') name.pop_back();
						}
						q += nlen + 15; // camera, tile, allied victory, stance count
						const uint8_t *compact = &data[q];
						if (!align_with_objects) { // Keep the legacy online team projection.
							std::copy_n(compact + 1, 8, out.players[0].diplomacy);
							break;
						}
						if (rows != 9 || u16le(&data[q - 2]) != 9 || q + 45 + 8 + 9 > size) break;
						// The second array independently identifies self (1), allies
						// (2), neutrals (3) and enemies (4). The diagonal byte varies.
						bool valid = true;
						for (unsigned j = 0; j < 8; ++j) {
							const uint8_t st = compact[j + 1];
							const unsigned expected = j == i ? 1u : st == 0 ? 2u : st == 1 ? 3u : 4u;
							if (!valid_campaign_stance(st) || word(compact + 9 + (j + 1) * 4) != expected) valid = false;
						}
						if (!valid) break;
						std::copy_n(compact + 1, 8, out.players[i].diplomacy);
						q += 45 + 4; // compact[9], expanded[9], version
						const uint32_t goals = word(&data[q]);
						q += 4;
						if (goals > (size - q - 9) / 44) break;
						q += 44 * goals + 9;
					}
					out.diplomacy_complete = i == 8 && q == size;
				}
			}
		}

		// A complete mission uses (x,y) object coordinates and row-major
		// terrain records. Transposing just the land puts fleets on dry ground
		// and forests out at sea. Keep the old layout for terrain-only and LAN.
		const bool authored = align_with_objects && out.roster_complete;
		raw.resize(count);
		for (unsigned x=0; x<w; ++x) for (unsigned y=0; y<h; ++y) {
			const size_t j = y*w+x;
			const size_t at = pos+12+3*(authored ? j : x*h+y);
			unsigned char id = raw[j] = data[at];
			if (id > 35 || data[at+1] > 8) { raw.clear(); out = CampaignData{}; return false; }
			TileType base = id==22 ? TileType::deepwater :
				(id==1 || id==3 || id==4 || id==15) ? TileType::water :
				(id==2 || id==6 || id==11 || id==13 || id==14) ? TileType::desert : TileType::grass;
			tiles[j] = tile_id(base, is_water(base) ? 0 : (x*17+y*31+x*y)%9);
			hmap[j] = data[at+1];
		}
		fix_tile_transitions();
		fix_heightmap();
		return true;
	}
	return false;
}

}
