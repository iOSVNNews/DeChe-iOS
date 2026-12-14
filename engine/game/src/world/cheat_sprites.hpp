#pragma once

#include "entity_info.hpp"
#include <initializer_list>

namespace aoe {

// Named sheets from the Rise of Rome empires.dat and the corresponding DRS
// frame headers. Directions are the number actually stored, not nominal angles
// in the DAT: cars store half of 16 plus the shared endpoint, POW half of 8, and
// the Mech all 32. This table changes only art, not serialized animation timing.
struct CheatSpriteSheet {
	unsigned id, frames, directions;
};

enum class CheatPose { idle, moving, attack, dying, dead };

constexpr bool is_cheat_car(EntityType type) {
	return type == EntityType::bigdaddy || type == EntityType::big_momma;
}

constexpr CheatSpriteSheet cheat_sprite_sheet(EntityType type, CheatPose pose) {
	if (is_cheat_car(type)) {
		const bool white = type == EntityType::big_momma;
		switch (pose) {
		case CheatPose::idle: return { white ? 810u : 715u, 1, 9 }; // ZCarStill2 / ZCarStill
		case CheatPose::moving:
		case CheatPose::attack: return { white ? 809u : 713u, 4, 9 }; // ZCarMove2 / ZCarMove
		case CheatPose::dying: return { 496, 13, 1 }; // Big Explode
		case CheatPose::dead: return {}; // No corpse graphic for either car.
		}
	}
	if (type == EntityType::pow) {
		switch (pose) {
		case CheatPose::idle: return {807, 10, 5}; // Z Baby fidget
		case CheatPose::moving: return {808, 10, 5}; // Z Baby walk
		case CheatPose::attack: return {804, 15, 5}; // Z Baby attack
		case CheatPose::dying: return {805, 20, 5}; // Z Baby die
		case CheatPose::dead: return {806, 6, 5}; // Z Baby dead
		}
	}
	if (type == EntityType::stormbilly) {
		switch (pose) {
		case CheatPose::idle: return {782, 1, 32}; // Mech fidget
		case CheatPose::moving: return {795, 10, 32}; // Mech walk
		case CheatPose::attack: return {765, 6, 32}; // Mech battle
		case CheatPose::dying: return {785, 60, 1}; // Mech explode
		case CheatPose::dead: return {772, 1, 32}; // Mech dead
		}
	}
	return {};
}

// The renderer samples five facings and mirrors them. Preserve exactly the
// same source frames while avoiding unused car/Mech facings in the atlas.
constexpr unsigned cheat_direction_step(CheatSpriteSheet sheet) {
	return sheet.directions == 32 ? 4 : sheet.directions == 9 ? 2 : sheet.directions == 5 ? 1 : 0;
}
constexpr CheatSpriteSheet compact_cheat_sheet(unsigned slp_id) {
	for (auto type : {EntityType::bigdaddy, EntityType::big_momma, EntityType::stormbilly}) {
		for (auto pose : {CheatPose::idle, CheatPose::moving, CheatPose::attack, CheatPose::dead}) {
			auto sheet = cheat_sprite_sheet(type, pose);
			if (sheet.id == slp_id && cheat_direction_step(sheet) > 1) return sheet;
		}
	}
	return {};
}
constexpr unsigned compact_cheat_source_frame(CheatSpriteSheet sheet, unsigned index) {
	return (index / sheet.frames * cheat_direction_step(sheet)) * sheet.frames + index % sheet.frames;
}

constexpr unsigned cheat_sheet_frame(CheatSpriteSheet sheet, unsigned raw, unsigned stride, bool compact = false) {
	if (!sheet.frames || !stride) return 0;
	const unsigned logical_face = raw / stride < 4 ? raw / stride : 4;
	const unsigned direction_step = compact ? 1 : cheat_direction_step(sheet);
	const unsigned local_frame = unsigned(static_cast<unsigned long long>(raw % stride) * sheet.frames / stride);
	return logical_face * direction_step * sheet.frames + local_frame;
}

} // namespace aoe
