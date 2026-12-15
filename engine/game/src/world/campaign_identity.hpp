#pragma once

#include "entity.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace aoe::campaign {

// Original of the two named objects in Xenophon's March. The PC records
// identify them but do not document their proximity test. This port uses a
// shared tile edge with the building's actual occupied rectangular footprint.
inline constexpr unsigned xenophon_map = 37;
inline constexpr uint32_t xenophon_wagon = 5981, xenophon_center = 1058;
struct Footprint {
	int left, top, size;
	explicit Footprint(const Entity &b)
		: left(int(std::round(b.x))), top(int(std::round(b.y))),
		  size(int(entity_info.at(unsigned(b.type)).size)) {
		left -= size / 2;
		top -= size / 2;
	}
	bool shares_edge(int x, int y) const {
		const int dx = std::max({left - x, x - left - size + 1, 0});
		const int dy = std::max({top - y, y - top - size + 1, 0});
		return dx + dy == 1;
	}
};
inline bool footprint_contact(float x, float y, const Entity &building) {
	return Footprint(building).shares_edge(int(std::round(x)), int(std::round(y)));
}

template<class View>
std::optional<std::pair<int, int>> footprint_approach(View &view, const Entity &mover, const Entity &building) {
	// Coarse connected-land test makes failed cross-water taps cheap.
	if (!view.reachable(mover.x, mover.y, building)) return {};
	const Footprint f(building);
	std::vector<std::pair<int, int>> edges;
	for (int i = 0; i < f.size; ++i)
		for (auto p : {std::pair{f.left + i, f.top - 1}, {f.left + i, f.top + f.size},
		               {f.left - 1, f.top + i}, {f.left + f.size, f.top + i}})
			if (view.walkable(p.first, p.second, false, mover.playerid)) edges.push_back(p);
	const auto cost = [&](auto p) {
		const float dx = p.first - mover.x, dy = p.second - mover.y;
		return dx * dx + dy * dy;
	};
	std::stable_sort(edges.begin(), edges.end(), [&](auto a, auto b) { return cost(a) < cost(b); });
	for (auto p : edges) {
		// These target coordinates are unblocked; an ordinary route cannot
		// "succeed" by giving up a tile away as it can at a blocked target.
		Entity probe(mover.ref, mover.type, mover.playerid, mover.x, mover.y);
		probe.target_x = float(p.first);
		probe.target_y = float(p.second);
		if (view.route(probe, nullptr)) return p;
	}
	return {};
}

// Stable instance IDs from the PC scenario's serialized object records. Only
// objects consumed by campaign rules need a binding in the modern save.
struct IdentityTarget {
	unsigned map;
	uint32_t uid;
	uint16_t native_type;
	unsigned native_owner;
	EntityType type;
};
inline constexpr IdentityTarget identity_targets[] = {
	{7, 1093, 11, 2, EntityType::ballista},
	{14, 5998, 382, 3, EntityType::hero_archimedes},
	{24, 8217, 101, 2, EntityType::stable},
	{24, 8219, 101, 2, EntityType::stable},
	{24, 8294, 101, 2, EntityType::stable},
	{24, 4673, 159, 0, EntityType::artifact},
	{24, 4686, 159, 0, EntityType::artifact},
	{24, 5539, 159, 0, EntityType::artifact},
	{27, 22138, 375, 1, EntityType::hero_hannibal},
	{27, 6081, 345, 1, EntityType::war_elephant},
	{27, 6082, 345, 1, EntityType::war_elephant},
	{xenophon_map, xenophon_wagon, 159, 0, EntityType::artifact},
	{xenophon_map, xenophon_center, 82, 1, EntityType::government},
	{47, 2722, 63, 2, EntityType::hero_xerxes},
};
inline constexpr unsigned identity_count(unsigned map) {
	unsigned count = 0;
	for (const auto &target : identity_targets) count += target.map == map;
	return count;
}
inline constexpr const IdentityTarget *identity_target(unsigned map, uint32_t uid) {
	for (const auto &target : identity_targets)
		if (target.map == map && target.uid == uid) return &target;
	return nullptr;
}

} // namespace aoe::campaign
