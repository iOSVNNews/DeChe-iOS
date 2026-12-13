#include "../terrain.hpp"
#include "../pc_maps.hpp"
#include <fstream>
#include <cstring>
#include <cstdlib>
#define MINIZ_HEADER_FILE_ONLY
#include <miniz.c>

namespace aoe {

// Original .cpn directory entries contain a size, offset, title and filename.
// A scenario has an uncompressed header followed by raw DEFLATE data.
bool Terrain::campaign_map(const std::string &root, unsigned map, std::vector<unsigned char> &raw) {
	raw.clear();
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
	size_t entry = 264 + 520*index;
	if (index >= word(&pack[260]) || entry+8 > pack.size()) return false;
	size_t len = word(&pack[entry]), start = word(&pack[entry+4]);
	if (len < 8 || start+len > pack.size()) return false;
	size_t header = 8ull + word(&pack[start+4]);
	if (header >= len) return false;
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
		return true;
	}
	return false;
}

}
