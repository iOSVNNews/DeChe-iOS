#pragma once

#include "entity_info.hpp"

namespace aoe::campaign {

// Authored hero IDs present in the 64 bundled PC campaign object rosters.
// Values come from the AoE/RoR empires.dat and the original language DLLs;
// SLP IDs and poses were checked against the packed graphics DRS headers.
struct HeroSprite { int slp; unsigned frames; };
struct PcHero {
	uint16_t id;
	EntityType type;
	const char *name;
	unsigned hp, attack, range, icon, sight, melee_armor, pierce_armor, reload_ms;
	float speed, splash;
	HeroSprite idle, walk, fire, die, decay;
};
using E = EntityType;
inline constexpr HeroSprite cav_idle{423,13}, cav_walk{662,10}, cav_fire{210,13}, cav_die{319,13}, cav_decay{378,6};
inline constexpr HeroSprite priest_idle{443,10}, priest_walk{685,15}, priest_die{341,10}, priest_decay{402,6};
inline constexpr HeroSprite invisible{-1,1};
inline constexpr PcHero pc_heroes[] = {
	{58,  E::hero_perseus, "Hero Perseus", 100,10,9,8,11,3,0,1500,1.2f,0, {439,5},{681,10},{223,10},{337,10},{398,6}},
	{62,  E::hero_alexander, "Hero Alexander", 400,22,0,13,5,1,0,1500,2.f,0, cav_idle,cav_walk,cav_fire,cav_die,cav_decay},
	{63,  E::hero_xerxes, "Hero Xerxes", 200,20,0,4,5,3,0,1500,1.3f,0, {416,8},{655,10},{206,15},{312,10},{371,6}},
	{227, E::hero_jason, "Hero Jason", 180,20,0,4,4,0,0,1500,1.2f,0, {444,8},{686,15},{226,15},{342,10},{370,6}},
	{228, E::hero_blind_priest, "Blind Lame Priest", 25,0,2,1,0,0,0,1500,0,0, priest_idle,priest_walk,priest_idle,priest_die,priest_decay},
	// No living SLP in either original DAT. Preserve the actor's invisibility rather than giving it unrelated art.
	{229, E::hero_invisible_demon, "Invisible Demon", 180,20,0,13,5,0,0,1500,2.f,0, invisible,invisible,invisible,priest_die,priest_decay},
	{233, E::hero_hector, "Hero Hector", 350,25,0,13,5,2,1,1500,2.f,0, cav_idle,cav_walk,cav_fire,cav_die,cav_decay},
	{239, E::hero_12, "Hero 12", 180,20,0,13,5,0,0,1500,2.f,0, cav_idle,cav_walk,cav_fire,cav_die,cav_decay},
	{375, E::hero_hannibal, "Hero Hannibal", 600,20,0,12,7,4,1,1500,1.2f,2.5f, {776,10},{789,8},{760,10},{768,15},{797,5}},
	{376, E::hero_caesar, "Hero Caesar", 350,15,0,54,10,5,2,1500,2.5f,0, cav_idle,cav_walk,cav_fire,cav_die,cav_decay},
	// Animated hull is a composite of 693/695/584. Nine animated frames per direction.
	{377, E::hero_cleopatra, "Cleopatra's Barge", 500,60,10,52,13,0,0,3000,2.f,1.5f, {693,9},{693,9},{693,9},{264,9},invisible},
	{381, E::hero_vercingetorix, "Hero Vercingetorix", 350,25,0,13,5,2,1,1500,2.f,0, cav_idle,cav_walk,cav_fire,cav_die,cav_decay},
	{382, E::hero_archimedes, "Hero Archimedes", 25,0,0,1,4,0,0,1500,1.f,0, priest_idle,priest_walk,priest_idle,priest_die,priest_decay},
};
inline constexpr unsigned hero_count = sizeof(pc_heroes) / sizeof(pc_heroes[0]);
static_assert(hero_count == unsigned(E::hero_archimedes) + 1 - unsigned(E::hero_perseus));

constexpr const PcHero *hero(unsigned pc_id) {
	for (const auto &entry : pc_heroes) if (entry.id == pc_id) return &entry;
	return nullptr;
}

constexpr const PcHero *hero(EntityType type) {
	return is_campaign_hero(type) ? &pc_heroes[unsigned(type) - unsigned(E::hero_perseus)] : nullptr;
}

} // namespace aoe::campaign
