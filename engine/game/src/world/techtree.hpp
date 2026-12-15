#pragma once

#include "entity_info.hpp"
#include "../game.hpp"

namespace aoe {

// DAT 9 is available to eight civilizations; Macedonia lacks Engineering
// for the final upgrade. The existing DAT 25 restrictions remain separate.
inline bool civ_has_catapult_trireme(const std::string &civ) {
	return civ == "Egyptian" || civ == "Greek" || civ == "Minoan" || civ == "Phoenician" ||
	       civ == "Persian" || civ == "Yamato" || civ == "Roman" || civ == "Macedonian";
}

// Unit unlocks: follow type-2 effects from reachable (non-disabled)
// technologies in Rise of Rome data2/empires.dat, including hidden ones.
inline bool civ_allows_unit(const std::string &civ, EntityType t) {
	using E = EntityType;
	if (t == E::catapult_trireme) return civ_has_catapult_trireme(civ);
	if (t == E::juggernaught) return civ_has_catapult_trireme(civ) && civ != "Macedonian";
	if (civ == "Egyptian") return t != E::horse_archer && t != E::cavalry && t != E::ballista && t != E::fire_galley;
	if (civ == "Greek") return t != E::chariot && t != E::chariot_archer && t != E::horse_archer && t != E::elephant_archer && t != E::war_elephant && t != E::camel && t != E::fire_galley;
	if (civ == "Babylonian") return t != E::war_elephant && t != E::elephant_archer && t != E::ballista;
	if (civ == "Assyrian") return t != E::war_elephant && t != E::elephant_archer && t != E::slinger;
	if (civ == "Minoan") return t != E::chariot && t != E::chariot_archer && t != E::horse_archer && t != E::elephant_archer && t != E::war_elephant && t != E::fire_galley;
	if (civ == "Hittite") return t != E::ballista && t != E::slinger;
	if (civ == "Phoenician") return t != E::horse_archer && t != E::ballista && t != E::fire_galley;
	if (civ == "Sumerian") return t != E::ballista && t != E::elephant_archer && t != E::cavalry;
	if (civ == "Persian") return t != E::chariot && t != E::chariot_archer && t != E::ballista && t != E::wall && t != E::gate && t != E::academy && t != E::hoplite && t != E::fire_galley;
	if (civ == "Shang") return t != E::war_elephant && t != E::elephant_archer;
	if (civ == "Yamato") return t != E::chariot && t != E::chariot_archer && t != E::war_elephant && t != E::elephant_archer && t != E::camel && t != E::ballista && t != E::fire_galley;
	if (civ == "Choson") return t != E::chariot && t != E::chariot_archer && t != E::war_elephant && t != E::elephant_archer && t != E::camel && t != E::fire_galley;
	if (civ == "Roman") return t != E::chariot_archer && t != E::horse_archer && t != E::elephant_archer && t != E::war_elephant && t != E::camel && t != E::fire_galley;
	if (civ == "Carthaginian") return t != E::chariot && t != E::chariot_archer;
	if (civ == "Palmyran") return t != E::elephant_archer;
	if (civ == "Macedonian") return t != E::chariot && t != E::chariot_archer && t != E::elephant_archer && t != E::priest && t != E::temple && t != E::camel && t != E::fire_galley;
	return true;
}

inline bool civ_allows_upgrade(const std::string &civ, Upgrade u) {
	using U = Upgrade;
	if (!is_upgrade(u)) return false;
	if (u == U::catapult_trireme) return civ_has_catapult_trireme(civ);
	if (u == U::massive_catapult)
		return civ != "Egyptian" && civ != "Phoenician" && civ != "Persian" &&
		       civ != "Shang" && civ != "Yamato" && civ != "Choson" &&
		       civ != "Carthaginian" && civ != "Macedonian";
	if (civ == "Egyptian") {
		switch (u) {
		case U::broad_sword: case U::long_sword: case U::legion: case U::heavy_horse_archer:
		case U::heavy_cavalry: case U::cataphract: case U::armored_elephant: case U::phalanx:
		case U::centurion: case U::heavy_catapult: case U::helepolis: case U::bronze_shield:
		case U::iron_shield: case U::tower_shield: case U::coinage: case U::siege_craft: return false;
		default: return true;
		}
	}
	if (civ == "Greek") {
		switch (u) {
		case U::improved_bow: case U::composite_bow: case U::broad_sword: case U::long_sword: case U::legion:
		case U::heavy_horse_archer: case U::scythe_chariot: case U::cataphract: case U::armored_elephant:
		case U::metallurgy: case U::monotheism: case U::jihad: case U::martyrdom: return false;
		default: return true;
		}
	}
	if (civ == "Babylonian") {
		switch (u) {
		case U::heavy_cavalry: case U::cataphract: case U::phalanx: case U::centurion:
		case U::helepolis: case U::heavy_horse_archer: case U::trireme: case U::heavy_transport:
		case U::juggernaught: case U::metallurgy: case U::iron_shield: case U::tower_shield:
		case U::inf_armor3: case U::arch_armor3: case U::cav_armor3: case U::armored_elephant: return false;
		default: return true;
		}
	}
	if (civ == "Assyrian") {
		switch (u) {
		case U::engineering: // Explicitly disabled in the Rise of Rome DAT.
		case U::alchemy: case U::architecture: case U::aristocracy: case U::nobility:
		case U::improved_bow: case U::composite_bow: case U::heavy_horse_archer: case U::scythe_chariot:
		case U::armored_elephant: case U::phalanx: case U::centurion:
		case U::heavy_transport: case U::juggernaught: case U::bronze_shield: case U::iron_shield:
		case U::tower_shield: case U::inf_armor3: case U::arch_armor3: case U::cav_armor3: return false;
		default: return true;
		}
	}
	if (civ == "Minoan") {
		switch (u) {
		case U::fortified_wall: case U::guard_tower: case U::ballista_tower:
		case U::heavy_cavalry: case U::cataphract: case U::scythe_chariot: case U::armored_elephant:
		case U::heavy_horse_archer: case U::legion: case U::mysticism: case U::astrology:
		case U::afterlife: case U::monotheism: case U::fanaticism: case U::jihad: case U::martyrdom: return false;
		default: return true;
		}
	}
	if (civ == "Hittite") {
		switch (u) {
		case U::improved_bow: case U::long_sword: case U::legion: case U::heavy_cavalry:
		case U::cataphract: case U::helepolis: case U::fishing_ship: case U::trireme:
		case U::heavy_transport: case U::juggernaught: case U::afterlife: case U::monotheism:
		case U::fanaticism: case U::mysticism: case U::polytheism: case U::medicine:
		case U::martyrdom: case U::jihad: case U::composite_bow: return false;
		default: return true;
		}
	}
	if (civ == "Phoenician") {
		switch (u) {
		case U::architecture: case U::siege_craft: case U::heavy_catapult: case U::helepolis:
		case U::heavy_cavalry: case U::cataphract: case U::heavy_horse_archer: case U::metallurgy:
		case U::inf_armor3: case U::arch_armor3: case U::cav_armor3: return false;
		default: return true;
		}
	}
	if (civ == "Sumerian") {
		switch (u) {
		case U::craftsmanship: case U::coinage: case U::improved_bow: case U::composite_bow:
		case U::legion: case U::cataphract: case U::armored_elephant: case U::helepolis:
		case U::heavy_transport: case U::juggernaught: case U::afterlife: case U::monotheism:
		case U::fanaticism: case U::astrology: case U::jihad: case U::metallurgy:
		case U::iron_shield: case U::tower_shield: case U::heavy_cavalry: return false;
		default: return true;
		}
	}
	if (civ == "Persian") {
		switch (u) {
		case U::wall: case U::med_wall: case U::fortified_wall: case U::plow: case U::irrigation:
		case U::artisanship: case U::craftsmanship: case U::coinage: case U::siege_craft:
		case U::ballista_tower: case U::helepolis: case U::wheel:
		case U::ballistics: case U::aristocracy: case U::scythe_chariot: case U::phalanx:
		case U::centurion: return false;
		default: return true;
		}
	}
	if (civ == "Shang") {
		switch (u) {
		case U::armored_elephant: case U::phalanx:
		case U::centurion: case U::engineering: case U::alchemy:
		case U::ballistics: case U::aristocracy: case U::siege_craft: case U::coinage:
		case U::long_sword: case U::legion: case U::trireme: case U::heavy_transport:
		case U::juggernaught: case U::ballista_tower: return false;
		default: return true;
		}
	}
	if (civ == "Yamato") {
		switch (u) {
		case U::heavy_catapult: case U::helepolis: case U::guard_tower: case U::fortified_wall:
		case U::ballista_tower: case U::long_sword: case U::legion: case U::scythe_chariot:
		case U::armored_elephant: case U::monotheism: case U::fanaticism: case U::astrology:
		case U::jihad: case U::mysticism: case U::medicine: case U::martyrdom:
		case U::tower_shield: case U::broad_sword: return false;
		default: return true;
		}
	}
	if (civ == "Choson") {
		switch (u) {
		case U::composite_bow: case U::engineering: case U::aristocracy: case U::alchemy:
		case U::nobility: case U::juggernaught: case U::heavy_transport: case U::heavy_catapult:
		case U::scythe_chariot: case U::armored_elephant:
		case U::heavy_horse_archer: case U::phalanx: case U::centurion: case U::inf_armor3:
		case U::arch_armor3: case U::cav_armor3: case U::iron_shield: case U::tower_shield: return false;
		default: return true;
		}
	}
	if (civ == "Roman") {
		switch (u) {
		case U::alchemy: case U::irrigation:
		case U::heavy_cavalry: case U::cataphract: case U::armored_elephant: case U::heavy_horse_archer:
		case U::guard_tower: case U::ballista_tower: case U::afterlife: case U::astrology:
		case U::composite_bow: return false;
		default: return true;
		}
	}
	if (civ == "Carthaginian") {
		switch (u) {
		case U::fortified_wall: case U::heavy_catapult: case U::heavy_horse_archer:
		case U::scythe_chariot: case U::juggernaught: case U::monotheism: case U::fanaticism:
		case U::astrology: case U::siege_craft: case U::metallurgy: case U::inf_armor3:
		case U::arch_armor3: case U::cav_armor3: case U::legion: case U::cataphract: case U::composite_bow: return false;
		default: return true;
		}
	}
	// Rise of Rome data2/empires.dat civilization effects 207/206.
	// Include both direct tech disables and requirements made unreachable
	// by those disables (such as Irrigation without Plow).
	if (civ == "Palmyran") {
		switch (u) {
		case U::plow: case U::irrigation: case U::engineering: case U::craftsmanship:
		case U::coinage: case U::logistics: case U::aristocracy:
		case U::long_sword: case U::legion: case U::cataphract: case U::centurion:
		case U::helepolis: case U::juggernaught: case U::heavy_transport:
		case U::metallurgy: case U::tower_shield: case U::mysticism: case U::polytheism:
		case U::monotheism: case U::medicine: case U::martyrdom: return false;
		default: return true;
		}
	}
	if (civ == "Macedonian") {
		switch (u) {
		case U::wheel: case U::nobility: case U::engineering: case U::fortified_wall:
		case U::craftsmanship: case U::siege_craft: case U::long_sword: case U::legion:
		case U::scythe_chariot: case U::heavy_catapult: case U::helepolis: case U::juggernaught:
		case U::astrology: case U::mysticism: case U::polytheism: case U::afterlife:
		case U::monotheism: case U::fanaticism: case U::medicine: case U::jihad: case U::martyrdom:
			return false;
		default: return true;
		}
	}
	return true;
}

} // namespace aoe
