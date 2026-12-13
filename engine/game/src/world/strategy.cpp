#include "../server.hpp"
#include "pc_maps.hpp"
#include "pc_random_maps.hpp"
#include "techtree.hpp"

#include <cmath>
#include <limits>

namespace aoe {

Entity *World::nearest_enemy(const Entity &unit, float radius) {
	Entity *nearest = nullptr;
	float best = radius < 0 ? std::numeric_limits<float>::max() : radius * radius;
	unsigned team = players.at(unit.playerid).init.team;
	for (auto &kv : entities) {
		Entity &other = kv.second;
		if (!other.is_alive() || other.is_garrisoned() || other.playerid == Player::gaia || other.playerid == unit.playerid ||
		    other.type == EntityType::bird1 || is_resource(other.type) || is_objective(other.type)) continue;
		if (team && team == players.at(other.playerid).init.team) continue;
		float dx = other.x - unit.x, dy = other.y - unit.y;
		float distance = dx * dx + dy * dy;
		if (distance >= best) continue;
		unsigned rng = unit.attack_range(&other);
		if (!unit.is_building() && !is_boat(unit.type) && distance > float(rng * rng) &&
		    !WorldView(*this).reachable(unit.x,unit.y,other)) continue;
		best=distance;
		nearest=&other;
	}
	return nearest;
}

bool World::ai_build(Entity &worker, EntityType type, int x, int y) {
	if (!players.at(worker.playerid).res.can_afford(players.at(worker.playerid).init.cost(type))) return false;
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

Development World::development(unsigned pid) {
	std::lock_guard<std::mutex> lock(m);
	return pid < players.size() ? players[pid].development : Development{};
}

unsigned World::age_buildings(unsigned pid, unsigned current_age) const {
	using E = EntityType;
	unsigned count = 0;
	auto qualifies = [&](E t) {
		if (current_age == 1) return t == E::barracks || t == E::granary || t == E::storage_pit || t == E::dock;
		if (current_age == 2) return t == E::market || t == E::range || t == E::stable || t == E::dock;
		if (current_age == 3) return t == E::temple || t == E::academy || t == E::siege || t == E::government;
		return false;
	};
	for (const auto &kv : entities) {
		const Entity &e = kv.second;
		if (e.playerid == pid && e.is_alive() && !e.is_constructing() && qualifies(e.type)) ++count;
	}
	return count;
}

bool World::can_advance(unsigned pid) const {
	if (pid >= players.size()) return false;
	const Development &dev = players[pid].development;
	if (!dev.available(false)) return false;
	return age_buildings(pid, dev.age) >= 2;
}

bool World::research(unsigned pid, bool gear) {
	Player &player = players.at(pid);
	Development &dev = player.development;
	Resources cost = dev.cost(gear);
	if (!dev.available(gear) || (!gear && !can_advance(pid)) || !player.res.can_afford(cost)) return false;
	player.res -= cost;
	resources_out.emplace(pid);
	dev.equipping = gear;
	dev.seconds = gear ? 15 : pc::ages[dev.age-1].seconds;
	return true;
}

void World::equip_unit(Entity &unit, unsigned levels) {
	if (!is_soldier(unit.type) || unit.type==EntityType::priest || is_boat(unit.type)) return;
	unit.stats.attack += levels;
	unit.stats.attack_bld += levels;
	unit.stats.maxhp += 5 * levels;
	unit.stats.hp += 5 * levels;
}

void World::tick_strategy() {
	// Strategy runs once per game second, independently of the rendering frame rate.
	if (++strategy_ticks % DEFAULT_TICKS_PER_SECOND) return;
	for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
		Player &player = players[pid];
		if (!player.alive) continue;
		std::vector<IdPoolRef> workers, soldiers;
		std::map<EntityType,Entity*> buildings;
		unsigned farms=0;
		Entity *center = nullptr, *barracks = nullptr;
		bool house_pending = false, barracks_pending = false, storage = false, storage_pending = false;
		unsigned queued = 0;
		for (const auto &q : train_queues) {
			Entity *b = entities.try_get(q.first);
			if (b && b->playerid == pid) queued += (unsigned)q.second.units.size();
		}
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid != pid || !e.is_alive()) continue;
			if (is_worker(e.type)) workers.push_back(e.ref);
			if (is_soldier(e.type) && e.type!=EntityType::priest) soldiers.push_back(e.ref);
			if (e.is_building()) {
				if (!buildings.count(e.type) || !e.is_constructing()) buildings[e.type]=&e;
				if (e.type==EntityType::farm) ++farms;
			}
			if (e.type == EntityType::town_center && !e.is_constructing()) center = &e;
			if (e.type == EntityType::barracks) {
				barracks_pending = e.is_constructing();
				if (!e.is_constructing()) barracks = &e;
			}
			if (e.type == EntityType::storage_pit) {
				if (e.is_constructing()) storage_pending = true;
				else storage = true;
			}
			if (e.type == EntityType::house && e.is_constructing()) house_pending = true;
		}
		Development &dev = player.development;
		if (dev.project!=Upgrade::count) {
			auto *lab=entities.try_get(dev.lab);
			if (!lab || !lab->is_alive() || lab->playerid!=pid) {
				dev.seconds=0;
				dev.lab=invalid_ref;
				dev.project=Upgrade::count;
			}
		}
		if (dev.seconds && --dev.seconds == 0) {
			if (dev.project!=Upgrade::count) {
				dev.completed.set(dev.project);
				for (auto &kv : entities) {
					auto &unit=kv.second;
					if (unit.playerid!=pid || !unit.is_alive()) continue;
					unit.apply_upgrades(dev.completed);
					dirty_entities.emplace(unit.ref);
				}
				dev.project=Upgrade::count;
				dev.lab=invalid_ref;
			} else if (dev.equipping) {
				++dev.gear;
				for (IdPoolRef ref : soldiers) {
					equip_unit(entities.at(ref), 1);
					dirty_entities.emplace(ref);
				}
			} else ++dev.age;
			dev.equipping = false;
		}
		bool cpu = player.type == PlayerType::cpu;
		if (cpu && center && !workers.empty()) {
			Entity *builder = nullptr;
			for (IdPoolRef ref : workers) {
				Entity &worker = entities.at(ref);
				if (worker.delivering()) continue;
				Entity *target = entities.try_get(worker.target_ref);
				if (target && (worker.can_build(*target) || worker.can_farm(*target))) continue;
				builder = &worker;
				break;
			}
			unsigned cap = 0, pop = population(pid, &cap);
			if (builder && !house_pending && cap < scn.popcap && pop + queued >= cap)
				ai_build(*builder, EntityType::house, (int)center->x, (int)center->y);
			else if (builder && !barracks && !barracks_pending)
				ai_build(*builder, EntityType::barracks, (int)center->x, (int)center->y);
			else if (builder && !storage && !storage_pending)
				ai_build(*builder, EntityType::storage_pit, (int)center->x, (int)center->y);
			else if (builder && storage && (dev.age>=2 || !buildings.count(EntityType::granary)) && player.res.wood>=120) {
				using E=EntityType;
				auto plan=[&](E type) {
					if (buildings.count(type) || dev.age<unlock_age(type) || !civ_allows_unit(player.init.civilization(), type)) return false;
					auto need=prerequisite(type);
					if (need!=E::max && (!buildings.count(need) || buildings[need]->is_constructing())) return false;
					return ai_build(*builder,type,int(center->x),int(center->y));
				};
				if (!plan(E::granary) && dev.age>=2 && !plan(E::market) && buildings.count(E::market) &&
				    !buildings[E::market]->is_constructing()) {
					if (farms<2+ai_level && (!farms || !buildings[E::farm]->is_constructing()))
						ai_build(*builder,E::farm,int(center->x),int(center->y));
					else if (!plan(E::range) && !plan(E::stable) && !plan(E::government)) {
						if (!plan(E::siege)) plan(E::temple);
					}
				}
			}
			// Keep jobs stable while a worker is walking. Never pull a builder
			// off an unfinished structure or interrupt a worker defending itself.
			std::sort(workers.begin(), workers.end());
			WorldView view(*this);
			const EntityType jobs[] = {EntityType::berries, EntityType::grass_tree1,
				EntityType::berries, EntityType::gold, EntityType::berries,
				EntityType::stone, EntityType::berries, EntityType::grass_tree1};
			unsigned slot = 0;
			for (IdPoolRef ref : workers) {
				EntityType job = jobs[slot++ % 8];
				Entity &worker = entities.at(ref);
				if (worker.delivering()) continue;
				Entity *target = entities.try_get(worker.target_ref);
				if (worker.is_attacking() && target && target->is_alive() && !is_resource(target->type)) continue;
				if ((job == EntityType::gold && player.res.gold >= (dev.age >= 3 ? 900 : 240)) ||
				    (job == EntityType::stone && player.res.stone >= 200)) job = EntityType::berries;
				if (worker.is_attacking() && target && target->is_alive() && target->is_type(job)) continue;
				Entity *site = view.try_get_alive(worker.x, worker.y, job);
				if (job==EntityType::berries && (!site || std::hypot(site->x-worker.x,site->y-worker.y)>14)) {
					for (auto ht : {EntityType::dead_gazelle, EntityType::dead_elephant, EntityType::gazelle}) {
						auto *prey=view.try_get_alive(worker.x,worker.y,ht);
						if (prey && std::hypot(prey->x-worker.x,prey->y-worker.y)<14) { site=prey; break; }
					}
				}
				if (!site && worker.state == EntityState::alive)
					site = view.try_get_alive(worker.x, worker.y, job == EntityType::berries ? EntityType::grass_tree1 : EntityType::berries);
				if (site && worker.target_ref!=site->ref && worker.task_attack(*site)) dirty_entities.emplace(ref);
			}
			if (workers.size() >= (ai_level == 0 ? 5u : 4u) && !dev.seconds) {
				if (dev.available(true)) { if (storage) research(pid, true); }
				else research(pid, false);
			}
			// Reserve food for the next age once the economy and guard are established.
			bool saving = dev.available(false) && workers.size() >= 6 && soldiers.size() >= 2 &&
				player.res.food < dev.cost(false).food + 50;
			if (!saving && workers.size() < 8 + ai_level * 2 && train_queues[center->ref].units.empty())
				queue_unit(*center, EntityType::villager);
			if (!saving && barracks && workers.size() >= 6 && (dev.age >= 2 || soldiers.size()<2) && train_queues[barracks->ref].units.empty())
				queue_unit(*barracks, EntityType::melee1);
			if (!saving && dev.age>=2 && player.res.food>150 && pop+queued<cap) {
				for (auto type : {EntityType::horse_archer, EntityType::archer, EntityType::war_elephant,
				    EntityType::camel, dev.age>=3 ? EntityType::cavalry : EntityType::scout, EntityType::ballista}) {
					if (dev.age < unlock_age(type)) continue;
					auto found=buildings.find(producer_for(type));
					if (found!=buildings.end() && !found->second->is_constructing() &&
					    train_queues[found->second->ref].units.empty() && queue_unit(*found->second,type)) break;
				}
			}
		}
		// Defend locally from the start. Only send a developed force across the map.
		unsigned travel = pc_tiles.empty() ? 0 :
			map_mode == 1 ? (100u - pc_random_maps[random_map % pc_random_map_count].land_pct) :
			pc_maps[map_index].water_percent;
		bool raid = cpu && dev.age >= 2 && soldiers.size() >= 4 - ai_level &&
			strategy_ticks >= ((ai_level == 0 ? 240 : ai_level == 1 ? 150 : 105) + travel) * DEFAULT_TICKS_PER_SECOND;
		for (IdPoolRef ref : soldiers) {
			Entity &soldier = entities.at(ref);
			if (soldier.state != EntityState::alive || soldier.is_garrisoned()) continue;
			Entity *enemy = nearest_enemy(soldier, raid ? -1.0f : 7.0f);
			if (enemy && soldier.task_attack(*enemy)) dirty_entities.emplace(soldier.ref);
		}
	}
}

} // namespace aoe
