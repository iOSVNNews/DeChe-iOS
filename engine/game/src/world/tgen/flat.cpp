#include "../terrain.hpp"

#include <perlin_noise.hpp>

namespace aoe {

void Terrain::tgen_flat() {
	std::fill(tiles.begin(), tiles.end(), tile_id(TileType::grass, 0));
	std::fill(hmap.begin(), hmap.end(), 0);
}

}
