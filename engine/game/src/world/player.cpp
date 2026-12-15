#include "../game.hpp"
#include "../server.hpp"

#include <minmax.hpp>

namespace aoe {

int64_t PlayerAchievements::recompute() noexcept {
	// Microsoft PC Technology Tree Foldout X03-33049 (1997), "Score System".
	// The scoreboard packet holds whole points. Keep the source counters
	// intact: e.g. a second kill completes the first half-point pair.
	const uint32_t generalship = kills > losses ? kills - losses : 0;
	military_score = kills / 2 + razings + generalship + 25 * largest_army;
	const auto exploration = explored_max ? uint64_t(explored_tiles) * 100 / (3 * explored_max) : 0;
	economy_score = int32_t(int64_t(gold / 100) + tribute / 60 + int64_t(villager_count) +
	                        int64_t(exploration) + 25 * (largest_population + most_explored));
	religion_score = conversions * 2 + temples * 3 + (ruins + artifacts) * 10 +
	                 25 * most_conversions + 50 * all_objectives;
	technology_score = technologies * 2 + 50 * most_technologies + 25 * (bronze_first + iron_first);
	score = int64_t(military_score) + economy_score + religion_score + technology_score +
	        100 * int64_t(wonders) - (alive ? 0 : 100);
	return score;
}

bool PlayerAchievements::same_score_packet(const PlayerAchievements &o) const noexcept {
	return score == o.score && team == o.team && alive == o.alive && age == o.age &&
	       kills == o.kills && losses == o.losses && razings == o.razings &&
	       economy_score == o.economy_score && military_score == o.military_score &&
	       religion_score == o.religion_score && technology_score == o.technology_score;
}

Player::Player(const PlayerSetting &ps, size_t explored_max)
	: init(ps), res(ps.res), achievements(), entities(), explored_max(explored_max), alive(true)
	, type(ps.type)
{
	achievements.alive = alive;
}

PlayerView Player::view() const noexcept {
	PlayerView v(init);

	v.res = res;
	v.age = development.age;
	v.score = achievements.score;

	return v;
}

PlayerAchievements Player::get_score() noexcept {
	achievements.alive = alive;
	achievements.team = init.team;
	achievements.age = static_cast<unsigned char>(development.age);
	achievements.recompute();
	return achievements;
}

void Player::new_entity(Entity &e) {
	entities.emplace(e.ref);
}

void Player::lost_entity(IdPoolRef ref, bool cnt) {
	if (!entities.erase(ref))
		return;

	if (cnt)
		++achievements.losses;
}

void Player::killed_unit() {
	++achievements.kills;
}

void Player::killed_building() {
	++achievements.razings;
}

void Player::tick_autotask(WorldView &wv) {
	for (IdPoolRef ref : entities) {
		Entity *e = wv.try_get(ref);

		if (!e || !e->autotask || e->delivering())
			continue;

		if (is_worker(e->type) && e->type != EntityType::villager && e->state == EntityState::alive) {
			// reasign worker
			EntityType tt = EntityType::desert_tree1;

			switch (e->type) {
			case EntityType::builder: case EntityType::farmer: continue;
			case EntityType::hunter: {
				if (auto *next = wv.nearest_prey(e->x,e->y,e->playerid,18.f))
					e->task_attack(*next);
				continue;
			}
			case EntityType::worker_gold: tt = EntityType::gold; break;
			case EntityType::worker_stone: tt = EntityType::stone; break;
			case EntityType::worker_berries: tt = EntityType::berries; break;
			}

			Entity *next_target = wv.try_get_alive(e->x, e->y, tt);
			if (next_target)
				e->task_attack(*next_target);
		}
	}
}

void Player::tick(WorldView &wv) {
	// CPU workers are allocated once per second by World::tick_strategy.
	if (type == PlayerType::human) tick_autotask(wv);
}

}
