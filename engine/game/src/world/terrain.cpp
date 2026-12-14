#include "terrain.hpp"

#include <cassert>

#include <tracy/Tracy.hpp>
#include <minmax.hpp>

#include "../game.hpp"

namespace aoe {

void Terrain::mark_pc_fords(const std::vector<unsigned char> &raw) noexcept {
	if (raw.size() != tiles.size()) return;
	for (size_t i = 0; i < raw.size(); ++i)
		if (raw[i] == pc_ford_id && tile_type(tiles[i]) == TileType::water)
			tiles[i] = ford_tile;
}

Terrain::Terrain() : tiles(), hmap(), obstructed(false), w(0), h(0), seed(0), players(0), wrap(false), type(TerrainType::normal) {}

void Terrain::resize(unsigned width, unsigned height, unsigned seed, unsigned players, bool wrap, TerrainType type) {
	ZoneScoped;

	this->w = width;
	this->h = height;
	this->seed = seed;
	this->players = players;
	this->wrap = wrap;
	this->type = type;

	size_t count = (size_t)w * h;

	tiles.resize(count, 0);
	hmap.resize(count, 0);
	obstructed.assign(count, false);
}

tile_t Terrain::tile_at(unsigned x, unsigned y) {
	return tiles.at(y * w + x);
}

uint8_t Terrain::h_at(unsigned x, unsigned y) {
	x = std::clamp(x, 0u, w - 1);
	y = std::clamp(y, 0u, h - 1);
	return hmap.at(y * w + x);
}

void Terrain::add_building(EntityType t, unsigned x, unsigned y, bool occupied) {
	assert(is_building(t));
	if (t == EntityType::gate) return;
	unsigned size = (unsigned)entity_info.at((unsigned)t).size;
	unsigned x0 = x - size/2, y0 = y - size/2;
	assert(x0 + size <= w && y0 + size <= h);
	for (unsigned yy = y0; yy < y0+size; ++yy)
		for (unsigned xx = x0; xx < x0+size; ++xx)
			obstructed.at(yy*w+xx) = occupied;
}

void Terrain::fetch(std::vector<uint16_t> &tt, std::vector<uint8_t> &hm, unsigned x0, unsigned y0, unsigned &w, unsigned &h) {
	tt.clear();
	hm.clear();

	assert(x0 < this->w && y0 < this->h);

	unsigned x1 = std::min(x0 + w, this->w), y1 = std::min(y0 + h, this->h);

	for (unsigned y = y0; y < y1; ++y) {
		for (unsigned x = x0; x < x1; ++x) {
			tt.emplace_back(tiles[y * this->w + x]);
			hm.emplace_back(hmap [y * this->w + x]);
		}
	}

	w = x1 - x0;
	h = y1 - y0;
}

void Terrain::set(const std::vector<uint16_t> &tt, const std::vector<uint8_t> &hm, unsigned x0, unsigned y0, unsigned w, unsigned h) {
	assert(x0 < this->w && y0 < this->h);

	unsigned x1 = std::min(x0 + w, this->w), y1 = std::min(y0 + h, this->h);

	for (unsigned y = y0, ty = 0; y < y1; ++y, ++ty) {
		for (unsigned x = x0, tx = 0; x < x1; ++x, ++tx) {
			tiles[y * this->w + x] = tt[ty * w + tx];
			hmap [y * this->w + x] = hm[ty * w + tx];
		}
	}
}

}
