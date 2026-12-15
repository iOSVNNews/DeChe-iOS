#include "entity_info.hpp"
#include "cheat_sprites.hpp"
#include "pc_campaign_heroes.hpp"
#include "pc_rules.hpp"

namespace aoe {

using namespace io;

const std::vector<EntityBldInfo> entity_bld_info {
	{EntityType::town_center, DrsId::bld_town_center, DrsId::bld_town_center_player, DrsId::bld_debris, 4},
	{EntityType::barracks, DrsId::bld_barracks, DrsId::bld_barracks, DrsId::bld_debris},
	{EntityType::house, DrsId::bld_house, DrsId::bld_house, DrsId::bld_debris, 4},
	{EntityType::granary, DrsId::bld_granary, DrsId::bld_granary, DrsId::bld_debris},
	{EntityType::storage_pit, DrsId::bld_storage_pit, DrsId::bld_storage_pit, DrsId::bld_debris},
	{EntityType::market, (DrsId)pc::buildings[0][0][5].base, (DrsId)pc::buildings[0][0][5].color, DrsId::bld_debris},
	{EntityType::farm, (DrsId)pc::buildings[0][0][6].base, (DrsId)pc::buildings[0][0][6].color, DrsId::bld_debris},
	{EntityType::range, (DrsId)pc::buildings[0][0][7].base, (DrsId)pc::buildings[0][0][7].color, DrsId::bld_debris},
	{EntityType::stable, (DrsId)pc::buildings[0][0][8].base, (DrsId)pc::buildings[0][0][8].color, DrsId::bld_debris},
	{EntityType::temple, (DrsId)pc::buildings[0][0][9].base, (DrsId)pc::buildings[0][0][9].color, DrsId::bld_debris},
	{EntityType::academy, (DrsId)pc::buildings[0][0][10].base, (DrsId)pc::buildings[0][0][10].color, DrsId::bld_debris},
	{EntityType::siege, (DrsId)pc::buildings[0][0][11].base, (DrsId)pc::buildings[0][0][11].color, DrsId::bld_debris},
	{EntityType::government, (DrsId)pc::buildings[0][0][12].base, (DrsId)pc::buildings[0][0][12].color, DrsId::bld_debris},
	{EntityType::dock, (DrsId)pc::buildings[0][0][13].base, (DrsId)pc::buildings[0][0][13].color, DrsId::bld_debris},
	{EntityType::tower, (DrsId)pc::buildings[0][0][14].base, (DrsId)pc::buildings[0][0][14].color, DrsId::bld_debris},
	{EntityType::wall, (DrsId)pc::buildings[0][0][15].base, (DrsId)pc::buildings[0][0][15].color, DrsId::bld_debris},
	{EntityType::wonder, (DrsId)pc::buildings[0][0][16].base, (DrsId)pc::buildings[0][0][16].color, DrsId::bld_debris},
	{EntityType::gate, (DrsId)pc::buildings[0][0][15].base, (DrsId)pc::buildings[0][0][15].color, DrsId::bld_debris},
};

static constexpr DrsId cheat_slp(EntityType type, CheatPose pose) {
	const auto sheet = cheat_sprite_sheet(type, pose);
	return (DrsId)(sheet.id ? sheet.id : cheat_sprite_sheet(type, CheatPose::dying).id);
}

const std::vector<EntityImgInfo> entity_img_info = [] {
	std::vector<EntityImgInfo> rows {
	// alive, dying, decaying, attack, attack_follow, moving
	// alive, dying, ii_dying, decaying, ii_decaying, attack, ii_attack, attack_follow, moving
	// dying, decaying, attack, attack_follow, moving, alive
	{EntityType::bird1, 12, 12, 0, 12, 12, 0, 12, 12, DrsId::gif_bird1, DrsId::gif_bird1, DrsId::gif_bird1, DrsId::gif_bird1, DrsId::gif_bird1, DrsId::gif_bird1},
	{EntityType::villager, 6, 10, 10-1, 6, 15, 15-1, 15, 15, DrsId::gif_villager_die1, DrsId::gif_villager_decay, DrsId::gif_villager_attack, DrsId::gif_villager_move, DrsId::gif_villager_move, DrsId::gif_villager_stand},
	{EntityType::worker_wood1, 6, 10, 10-1, 6, 11, 11-1, 15, 15, DrsId::gif_worker_wood_die, DrsId::gif_worker_wood_decay, DrsId::gif_worker_wood_attack1, DrsId::gif_worker_wood_move, DrsId::gif_worker_wood_move, DrsId::gif_worker_wood_stand},
	{EntityType::worker_wood2, 6, 10, 10-1, 6, 15, 15-1, 15, 15, DrsId::gif_worker_wood_die, DrsId::gif_worker_wood_decay, DrsId::gif_worker_wood_attack2, DrsId::gif_worker_wood_move, DrsId::gif_worker_wood_move, DrsId::gif_worker_wood_stand},
	{EntityType::worker_gold, 6, 10, 10-1, 6, 13, 13-1, 15, 15, DrsId::gif_worker_miner_die, DrsId::gif_worker_miner_decay, DrsId::gif_worker_miner_attack, DrsId::gif_worker_miner_move, DrsId::gif_worker_miner_move, DrsId::gif_worker_miner_stand},
	{EntityType::worker_stone, 6, 10, 10-1, 6, 13, 13-1, 15, 15, DrsId::gif_worker_miner_die, DrsId::gif_worker_miner_decay, DrsId::gif_worker_miner_attack, DrsId::gif_worker_miner_move, DrsId::gif_worker_miner_move, DrsId::gif_worker_miner_stand},
	{EntityType::worker_berries, 6, 10, 10-1, 6, 27, 19, 15, 15, DrsId::gif_villager_die1, DrsId::gif_villager_decay, DrsId::gif_worker_berries_attack, DrsId::gif_villager_move, DrsId::gif_villager_move, DrsId::gif_villager_stand},
	{EntityType::builder, 6, 10, 9, 6, 16, 15, 15, 15, (DrsId)315, (DrsId)374, (DrsId)628, (DrsId)657, (DrsId)657, (DrsId)419},
	{EntityType::farmer, 6, 10, 9, 6, 29, 28, 15, 15, (DrsId)326, (DrsId)388, (DrsId)630, (DrsId)670, (DrsId)670, (DrsId)430},
	{EntityType::hunter, 6, 10, 9, 6, 23, 18, 15, 15, (DrsId)332, (DrsId)393, (DrsId)624, (DrsId)676, (DrsId)676, (DrsId)435},
	{EntityType::melee1, 6, 10, 10-1, 6, 15, 15-1, 15, 15, DrsId::gif_melee1_die, DrsId::gif_melee1_decay, DrsId::gif_melee1_attack, DrsId::gif_melee1_move, DrsId::gif_melee1_move, DrsId::gif_melee1_stand},
	{EntityType::priest, 10, 10, 10-1, 6, 10, 10-1, 15, 15, DrsId::gif_priest_die, DrsId::gif_priest_decay, DrsId::gif_priest_attack, DrsId::gif_priest_move, DrsId::gif_priest_move, DrsId::gif_priest_stand},
	{EntityType::archer, 5, 10, 9, 6, 10, 9, 10, 10, (DrsId)308, (DrsId)367, (DrsId)203, (DrsId)652, (DrsId)652, (DrsId)413},
	{EntityType::scout, 9, 18, 17, 6, 9, 8, 10, 10, (DrsId)343, (DrsId)403, (DrsId)227, (DrsId)651, (DrsId)651, (DrsId)445},
	{EntityType::cavalry, 13, 13, 12, 6, 13, 12, 10, 10, (DrsId)320, (DrsId)379, (DrsId)211, (DrsId)663, (DrsId)663, (DrsId)424},
	{EntityType::hoplite, 5, 10, 9, 6, 15, 14, 10, 10, (DrsId)340, (DrsId)401, (DrsId)225, (DrsId)684, (DrsId)684, (DrsId)442},
	{EntityType::catapult, 1, 4, 3, 3, 8, 7, 4, 4, (DrsId)317, (DrsId)376, (DrsId)629, (DrsId)660, (DrsId)660, (DrsId)421},
	{EntityType::horse_archer, 8, 13, 12, 6, 10, 8, 10, 10, (DrsId)318, (DrsId)377, (DrsId)209, (DrsId)661, (DrsId)661, (DrsId)422},
	{EntityType::camel, 12, 15, 14, 5, 12, 10, 17, 17, (DrsId)769, (DrsId)774, (DrsId)761, (DrsId)790, (DrsId)790, (DrsId)777},
	{EntityType::war_elephant, 10, 15, 14, 6, 10, 8, 8, 8, (DrsId)325, (DrsId)387, (DrsId)216, (DrsId)669, (DrsId)669, (DrsId)429},
	{EntityType::ballista, 1, 4, 3, 3, 25, 18, 4, 4, (DrsId)313, (DrsId)372, (DrsId)207, (DrsId)656, (DrsId)656, (DrsId)417},
	{EntityType::slinger, 10, 15, 14, 15, 15, 14, 15, 15, (DrsId)773, (DrsId)374, (DrsId)766, (DrsId)796, (DrsId)796, (DrsId)783},
	{EntityType::swordsman, 8, 10, 9, 10, 15, 14, 10, 10, (DrsId)312, (DrsId)396, (DrsId)206, (DrsId)655, (DrsId)655, (DrsId)416},
	{EntityType::chariot_archer, 13, 14, 13, 10, 13, 12, 10, 10, (DrsId)310, (DrsId)369, (DrsId)202, (DrsId)650, (DrsId)650, (DrsId)412},
	{EntityType::elephant_archer, 10, 15, 14, 6, 10, 8, 8, 8, (DrsId)323, (DrsId)387, (DrsId)214, (DrsId)666, (DrsId)666, (DrsId)427},
	{EntityType::chariot, 13, 15, 14, 10, 14, 13, 10, 10, (DrsId)322, (DrsId)381, (DrsId)213, (DrsId)665, (DrsId)665, (DrsId)426},
	{EntityType::fishing_boat, 1, 5, 4, 1, 1, 0, 1, 1, (DrsId)262, (DrsId)262, (DrsId)473, (DrsId)473, (DrsId)473, (DrsId)473},
	{EntityType::warship, 1, 5, 4, 1, 1, 0, 1, 1, (DrsId)262, (DrsId)262, (DrsId)692, (DrsId)692, (DrsId)692, (DrsId)692},
	{EntityType::transport_boat, 1, 5, 4, 1, 1, 0, 1, 1, (DrsId)262, (DrsId)262, (DrsId)647, (DrsId)647, (DrsId)647, (DrsId)647},
	{EntityType::fire_galley, 9, 5, 4, 1, 20, 15, 9, 9, (DrsId)262, (DrsId)262, (DrsId)763, (DrsId)779, (DrsId)779, (DrsId)792},
	{EntityType::trade_boat, 1, 5, 4, 1, 1, 0, 1, 1, (DrsId)262, (DrsId)262, (DrsId)639, (DrsId)639, (DrsId)639, (DrsId)639},
	// Keep the existing logical timing; the renderer maps it onto the original DRS sheets.
	{EntityType::bigdaddy, 13, 15, 14, 10, 15, 14, 10, 10,
	 cheat_slp(EntityType::bigdaddy, CheatPose::dying), cheat_slp(EntityType::bigdaddy, CheatPose::dead), cheat_slp(EntityType::bigdaddy, CheatPose::attack),
	 cheat_slp(EntityType::bigdaddy, CheatPose::moving), cheat_slp(EntityType::bigdaddy, CheatPose::moving), cheat_slp(EntityType::bigdaddy, CheatPose::idle)},
	{EntityType::photon_man, 10, 6, 5, 10, 20, 15, 15, 15, (DrsId)806, (DrsId)808, (DrsId)805, (DrsId)804, (DrsId)804, (DrsId)807},
	{EntityType::emc2, 1, 4, 3, 3, 8, 7, 4, 4, (DrsId)316, (DrsId)376, (DrsId)208, (DrsId)659, (DrsId)659, (DrsId)420},
	{EntityType::pow, 9, 18, 17, 6, 9, 8, 10, 10,
	 cheat_slp(EntityType::pow, CheatPose::dying), cheat_slp(EntityType::pow, CheatPose::dead), cheat_slp(EntityType::pow, CheatPose::attack),
	 cheat_slp(EntityType::pow, CheatPose::moving), cheat_slp(EntityType::pow, CheatPose::moving), cheat_slp(EntityType::pow, CheatPose::idle)},
	{EntityType::medusa, 13, 13, 12, 6, 13, 12, 10, 10, (DrsId)319, (DrsId)379, (DrsId)210, (DrsId)662, (DrsId)662, (DrsId)423},
	{EntityType::big_momma, 13, 15, 14, 10, 15, 14, 10, 10,
	 cheat_slp(EntityType::big_momma, CheatPose::dying), cheat_slp(EntityType::big_momma, CheatPose::dead), cheat_slp(EntityType::big_momma, CheatPose::attack),
	 cheat_slp(EntityType::big_momma, CheatPose::moving), cheat_slp(EntityType::big_momma, CheatPose::moving), cheat_slp(EntityType::big_momma, CheatPose::idle)},
	{EntityType::stormbilly, 10, 6, 5, 10, 20, 15, 15, 15,
	 cheat_slp(EntityType::stormbilly, CheatPose::dying), cheat_slp(EntityType::stormbilly, CheatPose::dead), cheat_slp(EntityType::stormbilly, CheatPose::attack),
	 cheat_slp(EntityType::stormbilly, CheatPose::moving), cheat_slp(EntityType::stormbilly, CheatPose::moving), cheat_slp(EntityType::stormbilly, CheatPose::idle)},
	};
	for (const auto &h : campaign::pc_heroes)
		rows.push_back({h.type, h.idle.frames, h.die.frames, h.die.frames - 1, h.decay.frames,
			h.fire.frames, h.fire.frames - 1, h.walk.frames, h.walk.frames,
			(DrsId)h.die.slp, (DrsId)h.decay.slp, (DrsId)h.fire.slp,
			(DrsId)h.walk.slp, (DrsId)h.walk.slp, (DrsId)h.idle.slp});
	// DAT 801/802 use the same three graphic layers as Cleopatra's Barge.
	// 693 is the hull; the renderer also draws 695 and 584 from the same atlas.
	for (auto type : {EntityType::catapult_trireme, EntityType::juggernaught})
		rows.push_back({type, 9, 9, 8, 1, 9, 1, 9, 9, (DrsId)264, (DrsId)-1,
		                (DrsId)693, (DrsId)693, (DrsId)693, (DrsId)693});
	rows.push_back({EntityType::campaign_legion, 8, 10, 9, 6, 15, 14, 10, 10,
		(DrsId)333, (DrsId)394, (DrsId)219, (DrsId)677, (DrsId)677, (DrsId)436});
	return rows;
}();

static EntityInfo from_pc(EntityType type, const pc::Rule &rule, const char *name) {
	return {type, float(rule.size), rule.hp, rule.attack, type==EntityType::villager ? 1u : rule.attack, rule.icon, name,
	        Resources(rule.wood, rule.food, rule.gold, rule.stone), rule.seconds, rule.speed, rule.range, rule.reload_ms};
}

const std::vector<EntityInfo> entity_info = [] {
	std::vector<EntityInfo> rows {
	from_pc(EntityType::town_center, pc::town_center, "Town Center"),
	from_pc(EntityType::barracks, pc::barracks, "Barracks"),
	from_pc(EntityType::house, pc::house, "House"),
	from_pc(EntityType::granary, pc::granary, "Granary"),
	from_pc(EntityType::storage_pit, pc::storage_pit, "Storage Pit"),
	from_pc(EntityType::market, pc::market, "Chợ"),
	from_pc(EntityType::farm, pc::farm, "Ruộng"),
	from_pc(EntityType::range, pc::range, "Nhà cung"),
	from_pc(EntityType::stable, pc::stable, "Nhà ngựa"),
	from_pc(EntityType::temple, pc::temple, "Đền phù thủy"),
	from_pc(EntityType::academy, pc::academy, "Học viện"),
	from_pc(EntityType::siege, pc::siege, "Nhà pháo"),
	from_pc(EntityType::government, pc::government, "Nhà chính phủ"),
	from_pc(EntityType::dock, pc::dock, "Bến thuyền"),
	from_pc(EntityType::tower, pc::tower, "Chòi canh"),
	from_pc(EntityType::wall, pc::wall, "Tường"),
	from_pc(EntityType::wonder, pc::wonder, "Kỳ quan"),
	from_pc(EntityType::gate, pc::gate, "Cổng thành"),
	{EntityType::bird1, 5, 1, 0, 0, (unsigned)UnitIcon::villager, "Bird", Resources(0, 0, 0, 0)},
	from_pc(EntityType::villager, pc::villager, "Villager"),
	{EntityType::worker_wood1, 5, 25, 3, 1, (unsigned)UnitIcon::villager, "Lumberjack", Resources(0, 50, 0, 0)}, // attacking tree
	{EntityType::worker_wood2, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "Lumberjack", Resources(0, 50, 0, 0)}, // gather wood
	{EntityType::worker_gold, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "Gold Miner", Resources(0, 50, 0, 0)}, // gather gold
	{EntityType::worker_stone, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "Stone Miner", Resources(0, 50, 0, 0)}, // gather stone
	{EntityType::worker_berries, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "Forager", Resources(0, 50, 0, 0)}, // gather berries
	{EntityType::builder, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "builder", Resources(0,50,0,0)},
	{EntityType::farmer, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "farmer", Resources(0,50,0,0)},
	{EntityType::hunter, 5, 25, 4, 1, (unsigned)UnitIcon::villager, "Thợ săn", Resources(0,50,0,0), 20, 1.10f, 4, 1500},
	from_pc(EntityType::melee1, pc::melee1, "Clubman"),
	from_pc(EntityType::priest, pc::priest, "Phù thủy"),
	from_pc(EntityType::archer, pc::archer, "Cung trần"),
	from_pc(EntityType::scout, pc::scout, "Ngựa dò"),
	from_pc(EntityType::cavalry, pc::cavalry, "Ngựa chém"),
	from_pc(EntityType::hoplite, pc::hoplite, "Lính xiên"),
	from_pc(EntityType::catapult, pc::catapult, "Cẩu đá"),
	from_pc(EntityType::horse_archer, pc::horse_archer, "Cung ngựa"),
	from_pc(EntityType::camel, pc::camel, "Lạc đà"),
	from_pc(EntityType::war_elephant, pc::war_elephant, "Voi chiến"),
	from_pc(EntityType::ballista, pc::ballista, "Pháo bẹt"),
	from_pc(EntityType::slinger, pc::slinger, "Ném đá"),
	from_pc(EntityType::swordsman, pc::swordsman, "Kiếm sĩ"),
	from_pc(EntityType::chariot_archer, pc::chariot_archer, "Cung R"),
	from_pc(EntityType::elephant_archer, pc::elephant_archer, "Voi cung"),
	from_pc(EntityType::chariot, pc::chariot, "Ngựa R"),
	from_pc(EntityType::fishing_boat, pc::fishing_boat, "Thuyền cá"),
	from_pc(EntityType::warship, pc::warship, "Thuyền chiến"),
	from_pc(EntityType::transport_boat, pc::transport_boat, "Thuyền chở"),
	from_pc(EntityType::fire_galley, pc::fire_galley, "Thuyền lửa"),
	from_pc(EntityType::trade_boat, pc::trade_boat, "Thuyền buôn"),
	{EntityType::gazelle, 6, 8, 0, 0, (unsigned)UnitIcon::deer, "Hươu", Resources(), 0, 1.10f, 0, 1000},
	{EntityType::dead_gazelle, 6, 150, 0, 0, (unsigned)UnitIcon::food, "Thịt hươu", Resources()},
	{EntityType::elephant, 6, 45, 10, 4, (unsigned)UnitIcon::elephant, "Voi", Resources(), 0, 1.00f, 0, 1000},
	{EntityType::dead_elephant, 6, 300, 0, 0, (unsigned)UnitIcon::food, "Thịt voi", Resources()},
	{EntityType::lion, 6, 20, 2, 0, (unsigned)UnitIcon::lion, "Sư tử", Resources(), 0, 1.1f, 0, 1000},
	{EntityType::dead_lion, 6, 100, 0, 0, (unsigned)UnitIcon::food, "Thịt sư tử", Resources()},
	{EntityType::crocodile, 6, 20, 4, 0, (unsigned)UnitIcon::alligator, "Cá sấu", Resources(), 0, .5f, 0, 2000},
	{EntityType::dead_crocodile, 6, 100, 0, 0, (unsigned)UnitIcon::food, "Thịt cá sấu", Resources()},
	{EntityType::fish, 6, 250, 0, 0, (unsigned)UnitIcon::food, "Cá", Resources()},
	// hp for berries refers to amount of food
	{EntityType::berries, 8, 150, 0, 0, (unsigned)UnitIcon::food, "Berry Bush", Resources(0, 0, 0, 0)},
	{EntityType::gold, 12, 400, 0, 0, (unsigned)UnitIcon::gold, "Gold", Resources(0, 0, 0, 0)},
	{EntityType::stone, 12, 250, 0, 0, (unsigned)UnitIcon::stone, "Stone", Resources(0, 0, 0, 0)},
	{EntityType::desert_tree1, 5, 25, 0, 0, (unsigned)UnitIcon::wood, "Tree - Palm", Resources(0, 0, 0, 0)},
	{EntityType::desert_tree2, 5, 25, 0, 0, (unsigned)UnitIcon::wood, "Tree - Palm", Resources(0, 0, 0, 0)},
	{EntityType::desert_tree3, 5, 25, 0, 0, (unsigned)UnitIcon::wood, "Tree - Palm", Resources(0, 0, 0, 0)},
	{EntityType::desert_tree4, 5, 25, 0, 0, (unsigned)UnitIcon::wood, "Tree - Palm", Resources(0, 0, 0, 0)},
	{EntityType::grass_tree1, 5, 25, 0, 0, (unsigned)UnitIcon::wood, "Tree - Forest", Resources(0, 0, 0, 0)},
	{EntityType::grass_tree2, 5, 25, 0, 0, (unsigned)UnitIcon::wood, "Tree - Forest", Resources(0, 0, 0, 0)},
	{EntityType::grass_tree3, 5, 25, 0, 0, (unsigned)UnitIcon::wood, "Tree - Forest", Resources(0, 0, 0, 0)},
	{EntityType::grass_tree4, 5, 25, 0, 0, (unsigned)UnitIcon::wood, "Tree - Forest", Resources(0, 0, 0, 0)},
	// hp for tree refers to amount of wood
	{EntityType::dead_tree1, 5, 40, 0, 0, (unsigned)UnitIcon::wood, "Tree", Resources(0, 0, 0, 0)},
	{EntityType::dead_tree2, 5, 40, 0, 0, (unsigned)UnitIcon::wood, "Tree", Resources(0, 0, 0, 0)},
	{EntityType::artifact, 4, 1, 0, 0, (unsigned)UnitIcon::artefact1, "Di vật", Resources(0, 0, 0, 0), 0, 0.9f},
	{EntityType::ruins, 4, 1, 0, 0, (unsigned)UnitIcon::artefact2, "Phế tích", Resources(0, 0, 0, 0)},
	{EntityType::bigdaddy, 5, 500, 300, 300, 10, "Big Daddy (Xe tăng)", Resources(), 0, 4.0f, 6, 1000},
	{EntityType::photon_man, 5, 60, 20, 20, 6, "Photon Man (Laser)", Resources(), 0, 1.8f, 10, 300},
	{EntityType::emc2, 5, 100, 300, 300, 9, "E=MC2 (Pháo hạt nhân)", Resources(), 0, 1.8f, 15, 1000},
	{EntityType::pow, 5, 500, 50, 50, 31, "Baby POW (Cheat)", Resources(), 0, 2.5f, 12, 600},
	{EntityType::medusa, 5, 125, 20, 20, 11, "Medusa (Cheat)", Resources(), 0, 2.5f, 5, 1000},
	{EntityType::big_momma, 5, 600, 350, 350, 10, "Big Momma (Xe trắng)", Resources(), 0, 4.5f, 8, 900},
	{EntityType::stormbilly, 5, 250, 40, 40, 6, "Stormbilly (Robot)", Resources(), 0, 2.2f, 12, 400},
	};
	for (const auto &h : campaign::pc_heroes) {
		rows.push_back({h.type, 5, h.hp, h.attack, h.attack, h.icon, h.name,
			Resources(), 0, h.speed, h.range, h.reload_ms});
		// DAT 377, class 22: reference cost/time for repairs only. This
		// unique scenario ship still has no producer in the training tree.
		if (h.type == EntityType::hero_cleopatra) {
			rows.back().cost = Resources(135, 0, 75, 0);
			rows.back().time = 90;
		}
	}
	rows.push_back(from_pc(EntityType::catapult_trireme, pc::catapult_trireme, "Thuyền cẩu đá"));
	rows.push_back(from_pc(EntityType::juggernaught, pc::juggernaught, "Thuyền cẩu đá thần"));
	// Base and Rise of Rome empires.dat, native kind 282 (Legion).
	rows.push_back({EntityType::campaign_legion, 5, 160, 13, 13, 49, "Quân đoàn (Thần)", {}, 0, 1.2f, 0, 1500});
	rows.push_back({EntityType::discovery_site, 1, 1, 0, 0, 45, "Dấu ngựa trắng", {}, 0, 0.f});
	rows.push_back({EntityType::syracuse_forum_flag, 1, 1, 0, 0, 45, "Cờ diễn đàn", {}, 0, 0.f});
	return rows;
}();

}
