#pragma once

#include "entity.hpp"

#include <array>
#include <string>
#include <vector>

namespace aoe::pc_ai {

// A small, read-only subset of the local PC data. These are preferences,
// never orders: the simulation still checks availability, prices and time.
struct Profile {
	struct Building { EntityType type; unsigned age; };
	struct Research { Upgrade tech; unsigned age; };
	struct Unit { EntityType type; unsigned weight; };
	std::vector<Building> buildings;
	std::vector<Research> research;
	std::array<std::vector<Unit>, 4> forces;
};

Profile load(const std::string &root, const std::string &civilization, bool water);
bool naval_map(const std::vector<unsigned char> &tiles);

}
