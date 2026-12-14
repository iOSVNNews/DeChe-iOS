#include "../terrain.hpp"
#include "../pc_maps.hpp"
#include <fstream>
#include <cstring>
#include <cmath>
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

bool Terrain::campaign_scenario(const std::string &root, unsigned map, std::vector<unsigned char> &raw, CampaignData &out) {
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
		raw.resize(count);
		for (unsigned x=0; x<w; ++x) for (unsigned y=0; y<h; ++y) {
			size_t at = pos+12+3*(x*h+y), j = y*w+x;
			unsigned char id = raw[j] = data[at];
			if (id > 35 || data[at+1] > 8) { raw.clear(); return false; }
			TileType base = id==22 ? TileType::deepwater :
				(id==1 || id==3 || id==4 || id==15) ? TileType::water :
				(id==2 || id==6 || id==11 || id==13 || id==14) ? TileType::desert : TileType::grass;
			tiles[j] = tile_id(base, is_water(base) ? 0 : (x*17+y*31+x*y)%9);
			hmap[j] = data[at+1];
		}
		fix_tile_transitions();
		fix_heightmap();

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
				for (unsigned pid = 0; pid < np && q + 4 <= size; ++pid) {
					uint32_t cnt = word(&data[q]);
					q += 4;
					if (cnt > 25000 || q + size_t(cnt) * 23 > size) break;
					for (uint32_t i = 0; i < cnt; ++i) {
						const unsigned char *rec = &data[q];
						float x = f32le(rec), y = f32le(rec + 4);
						uint16_t ut = u16le(rec + 16);
						float rot = f32le(rec + 19);
						// Campaign terrain is kept in the engine's original (reflected)
						// grid orientation. Reflect scenario positions and facing into
						// that same grid; otherwise forests and ships occupy the wrong tiles.
						if (y >= 0 && y < float(w) && x >= 0 && x < float(h)) {
							constexpr float half_pi = 1.57079632679f, tau = 6.28318530718f;
							const float reflected = std::isfinite(rot) ? std::fmod(half_pi-rot,tau) : 0.f;
							out.objects.push_back({pid, ut, y, x, reflected < 0.f ? reflected+tau : reflected});
						}
						q += 23;
					}
				}
				// Parse diplomacy / player names after objects.
				if (q + 4 <= size) {
					uint32_t tail_np = word(&data[q]);
					q += 4;
					for (unsigned i = 0; i < 8 && i + 1 < tail_np && q + 2 <= size; ++i) {
						uint16_t nlen = u16le(&data[q]);
						q += 2;
						if (nlen > 64 || q + nlen + 15 + 9 > size) break;
						out.players[i].name.assign(reinterpret_cast<const char*>(&data[q]), nlen);
						while (!out.players[i].name.empty() && out.players[i].name.back() == '\0')
							out.players[i].name.pop_back();
						q += nlen;
						q += 15; // camX(4), camY(4), tileX(2), tileY(2), alliedVictory(1), dipCount(2)
						for (unsigned d = 0; d < 9 && q < size; ++d) {
							uint8_t st = data[q++];
							if (d >= 1 && d <= 8) out.players[i].diplomacy[d - 1] = st;
						}
						if (q + 44 <= size) q += 44; // u32 dip[9](36) + f32(4) + u32(4)?
						// Advance conservatively by searching for next plausible name header only for player 1+
						break;
					}
				}
			}
		}
		return true;
	}
	return false;
}

}
