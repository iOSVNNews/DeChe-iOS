#pragma once

namespace aoe {

// Carcasses are passable, unlike trees and mines. Stop close to the body,
// but allow the nearest grid point even for a death halfway between four cells.
constexpr bool within_meat_reach(float dx, float dy, float slack = 0.f) noexcept {
	constexpr float radius = .75f;
	return dx * dx + dy * dy <= (radius + slack) * (radius + slack);
}

} // namespace aoe
