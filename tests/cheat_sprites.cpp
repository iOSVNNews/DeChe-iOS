// Standalone art/renderer regression; no original assets required.
// Build alongside engine/game/src/world/entity_info.cpp (C++17).
#include "../engine/game/src/world/cheat_sprites.hpp"

#include <array>
#include <cassert>
#include <iostream>

using namespace aoe;

int main() {
	using T = EntityType;
	using P = CheatPose;
	struct Unit {
		T type;
		unsigned idle, moving, attack, dying, dead;
	};
	const Unit expected[] = {
		{T::pow, 807, 808, 804, 805, 806},
		{T::bigdaddy, 715, 713, 713, 496, 0},
		{T::big_momma, 810, 809, 809, 496, 0},
		{T::stormbilly, 782, 795, 765, 785, 772},
	};
	constexpr std::array<P, 5> poses{P::idle, P::moving, P::attack, P::dying, P::dead};
	for (const auto &unit : expected) {
		const std::array<unsigned, 5> ids{unit.idle, unit.moving, unit.attack, unit.dying, unit.dead};
		const EntityImgInfo *info = nullptr;
		for (const auto &entry : entity_img_info)
			if (entry.type == unit.type) info = &entry;
		assert(info);
		const std::array<unsigned, 5> mapped{
			unsigned(info->slp_alive), unsigned(info->slp_moving), unsigned(info->slp_attack),
			unsigned(info->slp_die), unsigned(info->slp_decay)
		};
		const std::array<unsigned, 5> strides{info->alive, info->moving, info->attack, info->dying, info->decaying};
		for (unsigned p = 0; p < poses.size(); ++p) {
			const auto sheet = cheat_sprite_sheet(unit.type, poses[p]);
			assert(sheet.id == ids[p]);
			if (!sheet.id) {
				assert(is_cheat_car(unit.type) && poses[p] == P::dead);
				continue;
			}
			assert(mapped[p] == ids[p]);
			const auto stride = strides[p];
			const unsigned direction_stride = sheet.directions == 32 ? 4 : sheet.directions == 9 ? 2 : sheet.directions == 5 ? 1 : 0;
			for (unsigned face = 0; face < 5; ++face) {
				unsigned prev = cheat_sheet_frame(sheet, face * stride, stride);
				assert(prev == face * direction_stride * sheet.frames);
				for (unsigned f = 0; f < stride; ++f) {
					const unsigned next = cheat_sheet_frame(sheet, face * stride + f, stride);
					assert(next >= prev && next < (face * direction_stride + 1) * sheet.frames);
					assert(next < sheet.frames * sheet.directions);
					if (cheat_direction_step(sheet) > 1) {
						assert(compact_cheat_sheet(sheet.id).id == sheet.id);
						const auto compact = cheat_sheet_frame(sheet, face * stride + f, stride, true);
						assert(compact < 5 * sheet.frames);
						assert(compact_cheat_source_frame(sheet, compact) == next);
					}
					prev = next;
				}
			}
		}
	}
	assert(!compact_cheat_sheet(785).id); // Keep every frame of the Mech explosion.
	assert(!compact_cheat_sheet(496).id); // Keep every frame of the car explosion.
	assert(!compact_cheat_sheet(807).id); // Baby POW is not a Mech sheet.
	assert(!cheat_sprite_sheet(T::scout, P::idle).id);
	assert(!cheat_sprite_sheet(T::chariot, P::idle).id);
	std::cout << "PASS: four cheat units, authentic art and frame bounds in every pose/facing\n";
}
