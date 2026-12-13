#include "../terrain.hpp"
#include "../pc_random_maps.hpp"

#include <perlin_noise.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace aoe {

void Terrain::tgen_normal() {
	double frequency = 4;
	double octaves = 5;

	const siv::PerlinNoise perlin{ seed };
	const double fx = frequency / this->w;
	const double fy = frequency / this->h;

	for (int32_t y = 0; y < h; ++y) {
		for (int32_t x = 0; x < w; ++x) {
			double v = perlin.octave2D_01(x * fx, y * fy, octaves);
			size_t i = y * w + x;
			if (v > 0.5)
				tiles[i] = Terrain::tile_id(TileType::grass, (x * 13 + y * 29) % 9);
			else if (v > 0.2)
				tiles[i] = Terrain::tile_id(TileType::desert, (x * 17 + y * 31) % 9);
			else
				tiles[i] = Terrain::tile_id(TileType::water, 0);
		}
	}
}

bool Terrain::random_map_pc(unsigned script_index, unsigned player_count, std::vector<unsigned char> &raw) {
	if (script_index >= unsigned(pc_random_map_count) || w < min_size || h < min_size)
		return false;

	const auto &cfg = pc_random_maps[script_index];
	const siv::PerlinNoise perlin{ seed };
	const siv::PerlinNoise detail{ seed ^ 0x9e3779b9u };
	std::mt19937 rng(seed);
	raw.assign(size_t(w) * h, 0);

	const float cx = w * 0.5f, cy = h * 0.5f;
	const float max_r = std::min(w, h) * 0.48f;
	const unsigned players_n = std::max(2u, player_count);
	const int sectors[][2] = {{0,0},{2,2},{2,0},{0,2},{1,0},{1,2},{0,1},{2,1}};
	std::array<unsigned, 8> sec_order{0, 1, 2, 3, 4, 5, 6, 7};
	std::shuffle(sec_order.begin(), sec_order.end(), std::mt19937(seed));

	for (unsigned y = 0; y < h; ++y) {
		for (unsigned x = 0; x < w; ++x) {
			size_t idx = size_t(y) * w + x;
			float nx = float(x) / w, ny = float(y) / h;
			double n1 = perlin.octave2D_01(nx * 4.2, ny * 4.2, 5);
			double n2 = detail.octave2D_01(nx * 9.0, ny * 9.0, 3);

			float dist_center = std::hypot(float(x) - cx, float(y) - cy) / std::max(1.0f, max_r);
			float edge_margin = std::min({float(x), float(y), float(w - 1 - x), float(h - 1 - y)}) / std::max(1.0f, float(w) * 0.14f);
			bool is_sea = false;
			bool is_deep = false;
			bool is_ford = false;

			if (cfg.by_player) {
				// Separate island around each player's randomized sector.
				float best_island = 1e6f;
				int sec_size = int(w) / 3;
				for (unsigned p = 0; p < std::min(players_n, 8u); ++p) {
					const auto &sec = sectors[sec_order[p]];
					float ix = (sec[0] + 0.5f) * sec_size;
					float iy = (sec[1] + 0.5f) * sec_size;
					float r_lim = sec_size * (cfg.id == 0 ? 0.36f : 0.43f);
					float d = std::hypot(float(x) - ix, float(y) - iy) / std::max(8.0f, r_lim);
					best_island = std::min(best_island, d);
				}
				float shore = best_island + float(n1 - 0.5) * 0.42f;
				is_sea = shore > 0.92f;
				is_deep = shore > 1.25f;
			} else if (cfg.central_sea) {
				// Mediterranean: inland sea in center, land ring around it.
				float d = dist_center + float(n1 - 0.5) * 0.30f;
				is_sea = d < 0.44f || edge_margin < 0.25f;
				is_deep = d < 0.26f;
			} else if (cfg.rivers) {
				// Rivers: winding river bands across land with shallow ford crossings.
				double river_wave = std::sin(nx * 6.28318 * 1.15 + n1 * 2.2) * 0.16;
				double d_river = std::abs((ny - 0.5) - river_wave);
				double river2_wave = std::cos(ny * 6.28318 * 1.0 + n2 * 2.0) * 0.14;
				double d_river2 = std::abs((nx - 0.5) - river2_wave);
				bool in_river = d_river < 0.042 || (players_n > 4 && d_river2 < 0.036);
				if (in_river) {
					is_sea = true;
					// Periodic shallow ford crossings along the river.
					bool ford_x = std::abs(nx - 0.28f) < 0.03f || std::abs(nx - 0.72f) < 0.03f;
					bool ford_y = std::abs(ny - 0.28f) < 0.03f || std::abs(ny - 0.72f) < 0.03f;
					if (ford_x || ford_y) is_ford = true;
				}
			} else if (cfg.id == 8) {
				// Narrows: strait across the middle with land on both sides.
				double wave = std::sin(nx * 6.28318 + n1 * 1.8) * 0.12;
				double d_strait = std::abs((ny - 0.5) - wave);
				is_sea = d_strait < 0.14 || edge_margin < 0.35f;
				is_deep = d_strait < 0.06;
			} else if (cfg.id == 2) {
				// Coastal: mainland on one side, ocean on the other.
				float coast = nx * 0.7f + ny * 0.3f + float(n1 - 0.5) * 0.32f;
				is_sea = coast > 0.72f;
				is_deep = coast > 0.88f;
			} else if (cfg.water_base) {
				// Continental / Highland: landmass with sea border or lakes.
				float threshold = float(cfg.land_pct) / 100.0f;
				float mask = dist_center * 0.75f + float(1.0 - n1) * 0.45f;
				is_sea = mask > threshold + 0.10f || (cfg.border_usage >= 25 && edge_margin < 0.45f);
				is_deep = mask > threshold + 0.28f || edge_margin < 0.18f;
			} else {
				// Inland / Hill Country: 100% land with small occasional oases/ponds.
				if (n1 < 0.16 && dist_center < 0.75f && edge_margin > 0.8f) is_sea = true;
			}

			if (is_ford) {
				tiles[idx] = tile_id(TileType::water, 0);
				raw[idx] = 4; // shallow ford passable by land units
				hmap[idx] = 0;
			} else if (is_sea) {
				TileType wt = is_deep ? TileType::deepwater : TileType::water;
				tiles[idx] = tile_id(wt, 0);
				raw[idx] = is_deep ? 22 : 1;
				hmap[idx] = 0;
			} else {
				bool desert = (n2 > 0.66) || (cfg.id == 3 && n2 > 0.55);
				tiles[idx] = tile_id(desert ? TileType::desert : TileType::grass, (x * 17 + y * 31 + x * y) % 9);
				// Mark forest clusters for World::create_entities() to populate trees!
				if (n1 > 0.64 && n2 < 0.52) raw[idx] = desert ? 13 : 10;
				else raw[idx] = desert ? 6 : 0;
				if (cfg.has_hills) {
					double elev = detail.octave2D_01(nx * 5.5 + 3.1, ny * 5.5 + 1.7, 4);
					hmap[idx] = elev > 0.72 ? 3 : elev > 0.58 ? 2 : elev > 0.46 ? 1 : 0;
				} else {
					hmap[idx] = 0;
				}
			}
		}
	}

	fix_tile_transitions();
	fix_heightmap();
	return true;
}

} // namespace aoe
