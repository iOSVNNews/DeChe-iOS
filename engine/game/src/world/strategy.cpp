#include "../server.hpp"

#include <cmath>
#include <limits>

namespace aoe {

Entity *World::nearest_enemy(const Entity &unit, float radius) {
	Entity *nearest = nullptr;
	float best = radius < 0 ? std::numeric_limits<float>::max() : radius * radius;
	unsigned team = players.at(unit.playerid).init.team;
	for (auto &kv : entities) {
		Entity &other = kv.second;
		if (!other.is_alive() || other.playerid == Player::gaia || other.playerid == unit.playerid ||
		    other.type == EntityType::bird1 || is_resource(other.type)) continue;
		if (team && team == players.at(other.playerid).init.team) continue;
		float dx = other.x - unit.x, dy = other.y - unit.y;
		float distance = dx * dx + dy * dy;
		if (distance < best) { best = distance; nearest = &other; }
	}
	return nearest;
}

bool World::ai_build(Entity &worker, EntityType type, int x, int y) {
	if (!players.at(worker.playerid).res.can_afford(entity_info.at((unsigned)type).cost)) return false;
	for (int radius = 4; radius <= 14; ++radius) {
		for (int dy = -radius; dy <= radius; ++dy) {
			for (int dx = -radius; dx <= radius; ++dx) {
				if (std::abs(dx) != radius && std::abs(dy) != radius) continue;
				if (!can_place(type, x + dx, y + dy)) continue;
				task_build(worker, invalid_ref, type, x + dx, y + dy);
				return true;
			}
		}
	}
	return false;
}

void World::tick_strategy() {
	// Strategy runs once per game second, independently of the rendering frame rate.
	if (++strategy_ticks % DEFAULT_TICKS_PER_SECOND) return;
	for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
		Player &player = players[pid];
		if (!player.alive) continue;
		std::vector<IdPoolRef> workers, soldiers;
		Entity *center = nullptr, *barracks = nullptr;
		bool house_pending = false, barracks_pending = false;
		unsigned queued = 0;
		for (const auto &q : train_queues) {
			Entity *b = entities.try_get(q.first);
			if (b && b->playerid == pid) queued += (unsigned)q.second.units.size();
		}
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid != pid || !e.is_alive()) continue;
			if (is_worker(e.type)) workers.push_back(e.ref);
			if (e.type == EntityType::melee1) soldiers.push_back(e.ref);
			if (e.type == EntityType::town_center && !e.is_constructing()) center = &e;
			if (e.type == EntityType::barracks) {
				barracks_pending = e.is_constructing();
				if (!e.is_constructing()) barracks = &e;
			}
			if (e.type == EntityType::house && e.is_constructing()) house_pending = true;
		}
		bool cpu = player.type == PlayerType::cpu;
		if (cpu && center && !workers.empty()) {
			Entity *builder = nullptr;
			for (IdPoolRef ref : workers) {
				Entity &worker = entities.at(ref);
				Entity *target = entities.try_get(worker.target_ref);
				if (target && worker.can_build(*target)) continue;
				builder = &worker;
				break;
			}
			unsigned cap = 0, pop = population(pid, &cap);
			if (builder && !house_pending && cap < scn.popcap && pop + queued >= cap)
				ai_build(*builder, EntityType::house, (int)center->x, (int)center->y);
			else if (builder && !barracks && !barracks_pending)
				ai_build(*builder, EntityType::barracks, (int)center->x, (int)center->y);
			if (workers.size() < 8 && train_queues[center->ref].units.empty())
				queue_unit(*center, EntityType::villager);
			if (barracks && workers.size() >= 4 && train_queues[barracks->ref].units.empty())
				queue_unit(*barracks, EntityType::melee1);
		}
		// Idle soldiers defend nearby enemies for every player. CPU armies also raid the other base.
		bool raid = cpu && (soldiers.size() >= 4 || strategy_ticks >= 120 * DEFAULT_TICKS_PER_SECOND);
		for (IdPoolRef ref : soldiers) {
			Entity &soldier = entities.at(ref);
			if (soldier.state != EntityState::alive) continue;
			Entity *enemy = nearest_enemy(soldier, raid ? -1.0f : 7.0f);
			if (enemy && soldier.task_attack(*enemy)) dirty_entities.emplace(soldier.ref);
		}
	}
}

} // namespace aoe
