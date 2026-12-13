#pragma once

#include <cstdint>

#include <atomic>
#include <string>
#include <vector>
#include <optional>
#include <map>

#include <mutex>
#include <set>

#include "world/terrain.hpp"
#include "world/pc_rules.hpp"

#include <idpool.hpp>

#include "world/entity_info.hpp"
#include "world/particle.hpp"
#include "world/resources.hpp"

#include "world/game/game_settings.hpp"
#include "world/entity.hpp"

#include "engine/audio.hpp"

namespace aoe {

extern std::map<EntityType, SfxId> spawn_sfx;

class PlayerAchievements final {
public:
	// too lazy to check if smaller types will fit, this should be fine.
	uint32_t kills, losses, razings;
	size_t military_size;
	uint32_t military_score;

	uint64_t food, wood, stone, gold;
	int64_t tribute;
	size_t villager_count, unit_count;
	size_t explored_tiles, explored_max;
	int32_t economy_score;

	uint32_t conversions, converted;
	uint32_t temples, ruins, artifacts;
	uint32_t religion_score;

	unsigned technologies;
	bool most_technologies;
	bool bronze_first, iron_first;
	uint32_t technology_score;

	unsigned wonders;
	unsigned char age;

	bool alive;
	int64_t score;

	int64_t recompute() noexcept;
};

class PlayerView;

enum class Upgrade : unsigned {
	wall,tower,domestication,plow,irrigation,wood,gold,stone,wheel,nobility,engineering,architecture,
	med_wall,fortified_wall,sentry_tower,guard_tower,ballista_tower,
	artisanship,craftsmanship,coinage,siege_craft,
	writing,logistics,aristocracy,ballistics,alchemy,
	axeman,broad_sword,long_sword,legion,
	improved_bow,composite_bow,heavy_horse_archer,
	scythe_chariot,heavy_cavalry,cataphract,armored_elephant,
	phalanx,centurion,
	heavy_catapult,helepolis,
	fishing_ship,war_galley,trireme,juggernaught,heavy_transport,merchant_ship,
	tool_working,metal_working,metallurgy,
	inf_armor1,inf_armor2,inf_armor3,
	arch_armor1,arch_armor2,arch_armor3,
	cav_armor1,cav_armor2,cav_armor3,
	bronze_shield,iron_shield,tower_shield,
	astrology,mysticism,polytheism,afterlife,monotheism,fanaticism,medicine,jihad,
	count
};
static_assert(unsigned(Upgrade::count) <= 128);
static_assert(sizeof(pc::techs)/sizeof(pc::Tech)==unsigned(Upgrade::count));

struct TechMask {
	uint64_t lo = 0, hi = 0;
	constexpr bool has(Upgrade u) const noexcept {
		unsigned k = unsigned(u);
		return k < 64 ? ((lo >> k) & 1ULL) != 0 : ((hi >> (k - 64)) & 1ULL) != 0;
	}
	constexpr void set(Upgrade u) noexcept {
		unsigned k = unsigned(u);
		if (k < 64) lo |= 1ULL << k;
		else if (k < 128) hi |= 1ULL << (k - 64);
	}
	constexpr bool operator==(const TechMask &b) const noexcept { return lo == b.lo && hi == b.hi; }
	constexpr bool operator!=(const TechMask &b) const noexcept { return lo != b.lo || hi != b.hi; }
};

constexpr EntityType lab_for(Upgrade u) {
	using U = Upgrade; using E = EntityType;
	if (u <= U::tower || (u >= U::med_wall && u <= U::ballista_tower)) return E::granary;
	if (u <= U::wheel || (u >= U::artisanship && u <= U::siege_craft)) return E::market;
	if (u <= U::architecture || (u >= U::writing && u <= U::alchemy)) return E::government;
	if (u >= U::axeman && u <= U::legion) return E::barracks;
	if (u >= U::improved_bow && u <= U::heavy_horse_archer) return E::range;
	if (u >= U::scythe_chariot && u <= U::armored_elephant) return E::stable;
	if (u >= U::phalanx && u <= U::centurion) return E::academy;
	if (u >= U::heavy_catapult && u <= U::helepolis) return E::siege;
	if (u >= U::fishing_ship && u <= U::merchant_ship) return E::dock;
	if (u >= U::tool_working && u <= U::tower_shield) return E::storage_pit;
	return E::temple;
}

constexpr Upgrade prerequisite_upgrade(Upgrade u) {
	using U = Upgrade;
	switch (u) {
	case U::plow: return U::domestication;
	case U::irrigation: return U::plow;
	case U::med_wall: return U::wall;
	case U::fortified_wall: return U::med_wall;
	case U::sentry_tower: return U::tower;
	case U::guard_tower: return U::sentry_tower;
	case U::ballista_tower: return U::guard_tower;
	case U::artisanship: return U::wood;
	case U::craftsmanship: return U::artisanship;
	case U::coinage: return U::gold;
	case U::siege_craft: return U::stone;
	case U::long_sword: return U::broad_sword;
	case U::legion: return U::long_sword;
	case U::composite_bow: return U::improved_bow;
	case U::cataphract: return U::heavy_cavalry;
	case U::armored_elephant: return U::iron_shield;
	case U::centurion: return U::phalanx;
	case U::trireme: return U::war_galley;
	case U::juggernaught: return U::trireme;
	case U::metal_working: return U::tool_working;
	case U::metallurgy: return U::metal_working;
	case U::inf_armor2: return U::inf_armor1;
	case U::inf_armor3: return U::inf_armor2;
	case U::arch_armor2: return U::arch_armor1;
	case U::arch_armor3: return U::arch_armor2;
	case U::cav_armor2: return U::cav_armor1;
	case U::cav_armor3: return U::cav_armor2;
	case U::iron_shield: return U::bronze_shield;
	case U::tower_shield: return U::iron_shield;
	default: return U::count;
	}
}

struct Development {
	TechMask completed{};
	Upgrade project=Upgrade::count;
	IdPoolRef lab=invalid_ref;
	bool learned(Upgrade u) const { return completed.has(u); }
	bool permits(EntityType t) const {
		if (t == EntityType::tower) return learned(Upgrade::tower);
		if (t == EntityType::wall || t == EntityType::gate) return learned(Upgrade::wall);
		return true;
	}
	bool can_learn(Upgrade u) const {
		if (u>=Upgrade::count || learned(u) || age<pc::techs[unsigned(u)].age || seconds) return false;
		Upgrade pre = prerequisite_upgrade(u);
		if (pre != Upgrade::count && !learned(pre)) return false;
		if (u == Upgrade::ballista_tower && !learned(Upgrade::ballistics)) return false;
		if (u == Upgrade::heavy_horse_archer && !learned(Upgrade::composite_bow)) return false;
		if (u == Upgrade::heavy_catapult && !learned(Upgrade::siege_craft)) return false;
		if (u == Upgrade::helepolis && !learned(Upgrade::craftsmanship)) return false;
		if (u == Upgrade::juggernaught && !learned(Upgrade::engineering)) return false;
		if (u == Upgrade::centurion && !learned(Upgrade::aristocracy)) return false;
		if (u == Upgrade::legion && !learned(Upgrade::fanaticism)) return false;
		if (u == Upgrade::cataphract && !learned(Upgrade::metallurgy)) return false;
		if (u == Upgrade::scythe_chariot && !learned(Upgrade::nobility)) return false;
		return true;
	}
	Resources price(Upgrade u) const {
		const auto &t=pc::techs[unsigned(u)];
		return Resources(t.wood,t.food,t.gold,t.stone);
	}
	unsigned age = 1, gear = 0, seconds = 0;
	bool equipping = false;
	bool available(bool equipment) const {
		return !seconds && (equipment ? gear + 1 < age : age < 4);
	}
	Resources cost(bool equipment) const {
		if (equipment) return Resources(0, 0, 35 * (gear + 1), 20 * (gear + 1));
		if (!age || age >= 4) return {};
		const auto &next = pc::ages[age-1];
		return Resources(0, next.food, next.gold, 0);
	}
};

class Player final {
public:
	PlayerSetting init;
	Resources res;
	Development development;
	Resources yield_credit;
private:
	PlayerAchievements achievements;
	std::set<IdPoolRef> entities;
public:
	uint64_t explored_max;
	bool alive;
	PlayerType type;
	// TODO add std::optional<AI> ai;

	// ai stuff

	static constexpr unsigned gaia = 0;

	Player(const PlayerSetting&, size_t explored_max);

	PlayerView view() const noexcept;

	PlayerAchievements get_score() noexcept;

	bool has_entities() const noexcept {
		return !entities.empty();
	}

	void killed_unit();
	void killed_building();
	void lost_entity(IdPoolRef, bool update_score=true);
	void new_entity(Entity&);

	void tick(WorldView&);
private:
	void tick_autotask(WorldView&);
};

class PlayerView final {
public:
	PlayerSetting init;
	Resources res;
	uint32_t military;
	int64_t score;
	unsigned age;
	bool alive;

	PlayerView(const PlayerSetting &ps) : init(ps), res(ps.res), military(0), score(0), age(1), alive(true) {}
};

class GameView;
struct NetPlayerScore;
class LocalClient;

enum class GameMod {
	terrain = 1 << 0,
	entities = 1 << 1,
	players = 1 << 2,
	particles = 1 << 3,
};

/**
 * Client side game state. Some vars are duplicated from World,
 * but may be slightly altered as the client has little control over their internal state.
 */
class Game final {
	std::mutex m;
	Terrain t;
	std::vector<PlayerView> players;
	// no IdPool as we have no control over IdPoolRefs: the server does
	std::set<Entity> entities;
	std::set<IdPoolRef> entities_spawned;
	std::vector<EntityView> entities_killed;
	// no IdPool as we have no control over IdPoolRefs: the server does
	std::set<Particle> particles;
	std::set<IdPoolRef> particles_spawned;
	unsigned modflags, ticks;
	unsigned team_won;
	friend GameView;
	friend LocalClient;
public:
	std::atomic<bool> running;

	Game();

	void tick(unsigned n);

	void resize(const ScenarioSettings &scn);
	void terrain_create();
	void terrain_set(const std::vector<uint16_t> &tiles, const std::vector<uint8_t> &hmap, unsigned x, unsigned y, unsigned w, unsigned h);

	void set_players(const std::vector<PlayerSetting>&);
	void set_player_score(unsigned idx, const NetPlayerScore&);
	void set_player_resources(unsigned idx, const Resources &res);

	void player_died(unsigned);

	void entity_add(const EntityView &ev);
	void entity_spawn(const EntityView &ev);
	bool entity_kill(IdPoolRef);
	void entity_update(const EntityView &ev);

	void entities_set(std::set<Entity> &&ent);

	void particle_spawn(const Particle &p);

	void gameover(unsigned team) noexcept;
	unsigned winning_team() noexcept;

	std::optional<PlayerView> try_pv(unsigned);
	PlayerView pv(unsigned);
private:
	void imgtick(unsigned n);
};

class GameView final {
public:
	Terrain t;
	std::set<Entity> entities;
	std::set<IdPoolRef> entities_spawned;
	std::vector<EntityView> entities_killed;
	std::set<Particle> particles;
	std::set<IdPoolRef> particles_spawned;
	std::vector<PlayerView> players;
	std::vector<unsigned> players_died;

	GameView();

	bool try_read(Game&, bool reset=true);

	Entity *try_get(IdPoolRef) noexcept;
	Entity &get(IdPoolRef);
};

}
