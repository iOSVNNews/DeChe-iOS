#pragma once

#include <vector>
#include <string>

#include "../legacy/legacy.hpp"
#include "resources.hpp"

namespace aoe {

enum class EntityType {
	town_center,
	barracks,
	house,
	granary,
	storage_pit,
	market,
	farm,
	range,
	stable,
	temple,
	academy,
	siege,
	government,
	dock,
	tower,
	wall,
	wonder,
	gate,
	bird1,
	villager,
	worker_wood1,
	worker_wood2,
	worker_gold,
	worker_stone,
	worker_berries,
	builder,
	farmer,
	hunter,
	melee1,
	priest,
	archer,
	scout,
	cavalry,
	hoplite,
	catapult,
	horse_archer,
	camel,
	war_elephant,
	ballista,
	slinger,
	swordsman,
	chariot_archer,
	elephant_archer,
	chariot,
	fishing_boat,
	warship,
	transport_boat,
	fire_galley,
	trade_boat,
	gazelle,
	dead_gazelle,
	elephant,
	dead_elephant,
	lion,
	dead_lion,
	crocodile,
	dead_crocodile,
	fish,
	berries,
	gold,
	stone,
	desert_tree1,
	desert_tree2,
	desert_tree3,
	desert_tree4,
	grass_tree1,
	grass_tree2,
	grass_tree3,
	grass_tree4,
	dead_tree1,
	dead_tree2,
	artifact,
	ruins,
	bigdaddy,
	photon_man,
	emc2,
	pow,
	medusa,
	big_momma,
	stormbilly,
	// Append only: numeric values of every pre-existing save entity stay intact.
	hero_perseus,
	hero_alexander,
	hero_xerxes,
	hero_jason,
	hero_blind_priest,
	hero_invisible_demon,
	hero_hector,
	hero_12,
	hero_hannibal,
	hero_caesar,
	hero_cleopatra,
	hero_vercingetorix,
	hero_archimedes,
	catapult_trireme, // DAT 250: separate Dock line, not an upgrade of the existing ships
	juggernaught,     // DAT 277: upgraded or preplaced; never a separate training order
	campaign_legion,  // authored PC kind 282, not globally researched swordsmen
	discovery_site,
	syracuse_forum_flag,
	max,
};

static inline EntityType desert_tree(unsigned pos) {
	return (EntityType)((unsigned)EntityType::desert_tree1 + pos % 4);
}

static inline EntityType grass_tree(unsigned pos) {
	return (EntityType)((unsigned)EntityType::grass_tree1 + pos % 4);
}

static bool constexpr is_building(EntityType t) {
	return t >= EntityType::town_center && t <= EntityType::gate;
}

static bool constexpr is_resource(EntityType t) {
	return t >= EntityType::gazelle && t <= EntityType::dead_tree2;
}

static bool constexpr is_objective(EntityType t) {
	return t == EntityType::artifact || t == EntityType::ruins ||
	       t == EntityType::discovery_site || t == EntityType::syracuse_forum_flag;
}

static bool constexpr is_worker(EntityType t) {
	return t >= EntityType::villager && t <= EntityType::hunter;
}

static bool constexpr is_tree(EntityType t) {
	return t >= EntityType::desert_tree1 && t <= EntityType::dead_tree2;
}

constexpr bool is_live_animal(EntityType t) {
	return t==EntityType::gazelle || t==EntityType::elephant || t==EntityType::lion || t==EntityType::crocodile;
}

constexpr bool is_carcass(EntityType t) {
	return t==EntityType::dead_gazelle || t==EntityType::dead_elephant || t==EntityType::dead_lion || t==EntityType::dead_crocodile;
}

constexpr bool is_huntable(EntityType t) {
	return is_live_animal(t) || is_carcass(t);
}

constexpr bool is_campaign_hero(EntityType t) {
	return t >= EntityType::hero_perseus && t <= EntityType::hero_archimedes;
}

constexpr bool is_conversion_unit(EntityType t) {
	return t == EntityType::priest || t == EntityType::hero_blind_priest;
}

constexpr bool is_catapult_ship(EntityType t) {
	return t == EntityType::catapult_trireme || t == EntityType::juggernaught;
}

constexpr bool uses_war4_hull(EntityType t) {
	return is_catapult_ship(t) || t == EntityType::hero_cleopatra;
}

constexpr bool is_boat(EntityType t) {
	return (t >= EntityType::fishing_boat && t <= EntityType::trade_boat) || uses_war4_hull(t);
}

constexpr bool is_mounted(EntityType t) {
	return t==EntityType::scout || t==EntityType::cavalry || t==EntityType::camel ||
	       t==EntityType::horse_archer || t==EntityType::chariot || t==EntityType::chariot_archer ||
	       t==EntityType::hero_alexander || t==EntityType::hero_hector || t==EntityType::hero_caesar || t==EntityType::hero_vercingetorix;
}

constexpr bool is_ranged_unit(EntityType t) {
	return t==EntityType::archer || t==EntityType::horse_archer || t==EntityType::chariot_archer ||
	       t==EntityType::elephant_archer || t==EntityType::slinger || t==EntityType::ballista ||
	       t==EntityType::warship || t==EntityType::tower || t==EntityType::hero_perseus || uses_war4_hull(t) ||
	       (t>=EntityType::bigdaddy && t<=EntityType::stormbilly);
}

constexpr bool is_cheat_unit(EntityType t) {
	return t>=EntityType::bigdaddy && t<=EntityType::stormbilly;
}

constexpr bool is_soldier(EntityType t) {
	return (t>=EntityType::melee1 && t<=EntityType::chariot) || t==EntityType::warship || t==EntityType::fire_galley || is_catapult_ship(t) || is_cheat_unit(t) ||
	       (is_campaign_hero(t) && t != EntityType::hero_archimedes) || t==EntityType::campaign_legion;
}

constexpr EntityType producer_for(EntityType t) {
	using E=EntityType;
	switch (t) {
	case E::villager: return E::town_center;
	case E::melee1: case E::slinger: case E::swordsman: return E::barracks;
	case E::archer: case E::horse_archer: case E::chariot_archer: case E::elephant_archer: return E::range;
	case E::scout: case E::chariot: case E::cavalry: case E::camel: case E::war_elephant: return E::stable;
	case E::priest: return E::temple;
	case E::hoplite: return E::academy;
	case E::catapult: case E::ballista: return E::siege;
	case E::fishing_boat: case E::warship: case E::transport_boat: case E::fire_galley: case E::trade_boat:
	case E::catapult_trireme: return E::dock;
	default: return E::max;
	}
}

// Rise of Rome tech 121, effect 200: regular infantry (class 6) and Slingers
// (class 39) consume half a slot. Keep exact halves for training and HUD.
constexpr unsigned population_halves_for(EntityType t, bool logistics) {
	using E = EntityType;
	return logistics && (t == E::melee1 || t == E::swordsman || t == E::campaign_legion || t == E::slinger) ? 1u : 2u;
}

constexpr unsigned unlock_age(EntityType type) {
	using E=EntityType;
	switch (type) {
	case E::market: case E::farm: case E::tower: case E::wall: case E::gate:
	case E::range: case E::stable: case E::scout: case E::slinger: case E::archer:
	case E::warship: case E::transport_boat: return 2;
	case E::temple: case E::academy: case E::siege: case E::government:
	case E::town_center: case E::swordsman: case E::chariot: case E::chariot_archer:
	case E::cavalry: case E::camel: case E::priest:
	case E::hoplite: case E::catapult: return 3;
	case E::wonder: case E::war_elephant: case E::elephant_archer: case E::ballista:
	case E::horse_archer: case E::fire_galley: case E::catapult_trireme: case E::juggernaught: case E::campaign_legion: return 4;
	default: return 1;
	}
}

constexpr EntityType prerequisite(EntityType type) {
	using E=EntityType;
	switch (type) {
	case E::market: return E::granary;
	case E::farm: case E::government: case E::temple: return E::market;
	case E::range: case E::stable: return E::barracks;
	case E::academy: return E::stable;
	case E::siege: return E::range;
	case E::town_center: return E::government;
	default: return E::max;
	}
}

enum class EntityIconType {
	building,
	unit,
	resource,
};

struct EntityBldInfo final {
	EntityType type;
	io::DrsId slp_base, slp_player, slp_die;
	unsigned pop = 0; // population this building supports when finished
};

struct EntityImgInfo final {
	EntityType type;
	// ii = Image of Impact
	unsigned alive, dying, ii_dying, decaying;
	unsigned attack, ii_attack, attack_follow, moving;
	io::DrsId slp_die, slp_decay, slp_attack, slp_attack_follow, slp_moving, slp_alive;
};

struct EntityInfo final {
	EntityType type;
	float size;
	unsigned hp;
	unsigned atk, atk_bld;
	unsigned icon; // unsigned as it can have different types
	std::string name;
	Resources cost;
	unsigned time = 0; // seconds to build (buildings) or train (units)
	float speed=1.1f;
	unsigned range=0, reload_ms=0;

	// TODO add upgrade function that copies everything except hp
};

struct EntityStats final {
	EntityType type;
	unsigned hp, maxhp;
	unsigned attack, attack_bld;

	EntityStats(const EntityInfo &i) : type(i.type), hp(i.hp), maxhp(i.hp), attack(i.atk), attack_bld(i.atk_bld) {}
};

extern const std::vector<EntityInfo> entity_info;
extern const std::vector<EntityImgInfo> entity_img_info;
extern const std::vector<EntityBldInfo> entity_bld_info;

}
