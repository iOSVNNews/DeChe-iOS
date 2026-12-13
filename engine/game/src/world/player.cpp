#include "../game.hpp"
#include "../server.hpp"

#include <minmax.hpp>

namespace aoe {

int64_t PlayerAchievements::recompute() noexcept {
	// https://ageofempires.fandom.com/wiki/Score
	score = 0;

	military_score = (uint32_t)(std::max<int64_t>(0, ((int64_t)kills - losses) / 2 + razings));

	// NOTE economy score might be negative when tribute is negative
	economy_score = gold / 100 + tribute / 60 + villager_count;

	religion_score = conversions * 2 + temples * 3 + ruins * 10 + artifacts * 10;

	technology_score = technologies * 2;

	// summarize each category
	score += military_score;
	score += economy_score;
	score += religion_score;
	score += technology_score;
	score += 100 * wonders;

	if (alive)
		score += 100;

	return score;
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
	v.score = achievements.score;

	return v;
}

PlayerAchievements Player::get_score() noexcept {
	achievements.alive = alive;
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
				Entity *next_target = nullptr;
				float best_score = 1e9f;
				for (auto hunt_type : {EntityType::dead_gazelle, EntityType::dead_elephant, EntityType::dead_lion, EntityType::dead_crocodile,
				                       EntityType::gazelle, EntityType::elephant, EntityType::lion, EntityType::crocodile}) {
					Entity *cand = wv.try_get_alive(e->x, e->y, hunt_type);
					if (!cand) continue;
					float dist = std::hypot(cand->x - e->x, cand->y - e->y);
					if (dist > 28.f || !wv.reachable(e->x, e->y, *cand)) continue;
					float score = dist - (is_carcass(hunt_type) ? 2.5f : 0.f);
					if (score < best_score) {
						best_score = score;
						next_target = cand;
					}
				}
				if (next_target) e->task_attack(*next_target);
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
