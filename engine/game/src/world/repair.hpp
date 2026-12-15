#pragma once
#include "entity.hpp"
#include "../legacy/limits.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace aoe::repair {

// Local simulation only. A worker never constructs itself, and a ship or a
// completed structure never consumes construction ticks again. Reuse that
// saved field with a tag so old completed buildings start with zero credit.
inline constexpr unsigned tag = 1u << 31;

inline bool ordered(const Entity &worker) noexcept {
	return worker.type == EntityType::builder && worker.build_ticks == tag;
}

inline bool eligible(const Entity &worker, const Entity &site) noexcept {
	return is_worker(worker.type) && worker.playerid && worker.playerid == site.playerid &&
	       worker.is_alive() && worker.stats.hp && !worker.is_garrisoned() &&
	       (site.is_building() || is_boat(site.type)) && !site.is_constructing() &&
	       site.is_alive() && !site.is_garrisoned() && site.stats.hp && site.stats.hp < site.stats.maxhp;
}

// A normal tap on a transport or farm keeps its original meaning. Only the
// explicit Repair command may divert a boarding or food-gathering order.
inline bool tap(const Entity &worker, const Entity &site, unsigned player, bool explicit_order) noexcept {
	return worker.playerid == player && eligible(worker, site) &&
	       (explicit_order || (site.type != EntityType::transport_boat && site.type != EntityType::farm));
}

inline bool adjacent(float x, float y, const Entity &site) noexcept {
	if (is_boat(site.type)) return std::hypot(x - site.x, y - site.y) <= 1.5f;
	const int size = int(entity_info.at(unsigned(site.type)).size);
	const float left = site.x - size / 2, top = site.y - size / 2;
	return std::hypot(std::max({left - x, x - left - size + 1, 0.f}),
	                  std::max({top - y, y - top - size + 1, 0.f})) <= 1.01f;
}

struct Step {
	unsigned credit, hp;
	Resources price;
};

// Rise of Rome DAT unit 156, task 106: 0.4 * 0.75 for a structure,
// 0.4 * 5 for ship classes 2/20/21/22. Accumulate on the target so two
// workers supply twice the work even when one HP takes many seconds.
inline Step next(const Entity &site, const Resources &original) {
	const uint64_t hp = site.stats.maxhp;
	const unsigned full = 10 * DEFAULT_TICKS_PER_SECOND * std::max(1u, entity_info.at(unsigned(site.type)).time);
	const unsigned work = is_boat(site.type) ? 20 : 3;
	const unsigned credit = (site.build_ticks & tag) ? (site.build_ticks & ~tag) % (2 * full) : 0;
	const uint64_t prior = credit * hp / full;
	const uint64_t end = prior + (hp - site.stats.hp);
	const unsigned progress = std::min(credit + work, unsigned((end * full + hp - 1) / hp));
	const unsigned gain = unsigned(std::min(end, progress * hp / full) - prior);

	// Deterministic approximation: half the owner's build price per full
	// bar. Round the cumulative bill up, not each worker, tick or order.
	// Check the next point up front but debit only when HP actually changes.
	auto due = [&](int price) {
		auto total = [&](uint64_t points) {
			return int((points * price + 2 * hp - 1) / (2 * hp));
		};
		return total(prior + std::max(gain, 1u)) - total(prior);
	};
	return {tag | (progress % (2 * full)), gain,
	        {due(original.wood), due(original.food), due(original.gold), due(original.stone)}};
}

} // namespace aoe::repair
