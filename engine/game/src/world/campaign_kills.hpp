#pragma once

#include "entity.hpp"
#include <array>
#include <cstdint>

namespace aoe::campaign {

// Per-player PC scenario records (44-byte lists following the placed objects).
// These quotas count combat events, never the absence of a unit on the map.
struct Kills {
	using Counts = std::array<uint8_t, 4>;
	// Nineveh uses no Standard countdown. Reserve this Wonder's saved
	// work_credit only there, after a successful P2 construction debit.
	static constexpr unsigned nineveh_paid = 1;
	uint8_t map = 0;
	Counts counts{};

	static constexpr Counts limits(unsigned index) {
		switch (index) {
		case 37: return {4,0,0,0}; // P5: P1 villagers
		case 38: return {1,1,0,0}; // P1: P2 and P3 Wonders, independently
		case 46: return {1,0,0,0}; // P1: P2 Wonder
		case 47: return {1,3,1,1}; // P1: UID 2722; P2: P1 kinds 76/58/37
		case 56: return {6,3,0,0}; // P1: P2 Axemen and Slingers
		default: return {};
		}
	}
	bool valid(unsigned index, size_t players) const {
		if (map != index || players <= (map == 37 ? 5u : map == 38 ? 4u : 2u)) return false;
		const auto cap = limits(index);
		for (size_t i = 0; i < cap.size(); ++i)
			if (counts[i] > cap[i]) return false;
		return cap[0] != 0;
	}
	bool needs_wonder(unsigned pid) const {
		return (map == 38 && pid == 3 && !counts[1]) || (map == 46 && pid == 2 && !counts[0]);
	}

	// Keep an authored tier on that actor without granting it to every unit
	// in the civilization when a subsequent unrelated technology completes.
	TechMask keep_tier(const Entity &unit, TechMask tech) const {
		if (map == 47 && unit.type == EntityType::swordsman && unit.has(Upgrade::broad_sword))
			tech.set(Upgrade::broad_sword);
		if (map == 56 && unit.type == EntityType::melee1 && unit.has(Upgrade::axeman))
			tech.set(Upgrade::axeman);
		return tech;
	}

	void record(unsigned attacker, const Entity &victim, bool complete, bool leader) {
		using E = EntityType;
		using U = Upgrade;
		auto put = [&](unsigned i) { if (counts[i] < limits(map)[i]) ++counts[i]; };
		const auto owner = victim.playerid;
		const auto type = victim.type;
		if (map == 37 && attacker == 5 && owner == 1 && is_worker(type)) put(0);
		// Nineveh is winnable before its lone worker finishes. Require the
		// paid enemy site to be destroyed in combat, never merely absent.
		if ((map == 38 || map == 46) && attacker == 1 && type == E::wonder &&
		    (complete || (map == 46 && victim.work_credit == nineveh_paid))) {
			if (owner == 2) put(0);
			if (map == 38 && owner == 3) put(1);
		}
		if (map == 47) {
			if (attacker == 1 && owner == 2 && leader && type == E::hero_xerxes) put(0);
			if (attacker == 2 && owner == 1) {
				if (type == E::swordsman && victim.has(U::broad_sword) &&
				    !victim.has(U::long_sword) && !victim.has(U::legion)) put(1);
				if (type == E::hero_perseus) put(2);
				if (type == E::cavalry && !victim.has(U::heavy_cavalry) && !victim.has(U::cataphract)) put(3);
			}
		}
		if (map == 56 && attacker == 1 && owner == 2) {
			if (type == E::melee1 && victim.has(U::axeman)) put(0);
			if (type == E::slinger) put(1);
		}
	}

	unsigned winner() const {
		if (map == 47) {
			if (counts[0]) return 1;
			return counts[1] == 3 && counts[2] && counts[3] ? 2 : 0;
		}
		return map && counts == limits(map) ? (map == 37 ? 5 : 1) : 0;
	}
};

} // namespace aoe::campaign
