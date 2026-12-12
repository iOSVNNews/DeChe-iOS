#include "entity_info.hpp"
#include "pc_rules.hpp"

namespace aoe {

using namespace io;

const std::vector<EntityBldInfo> entity_bld_info {
	{EntityType::town_center, DrsId::bld_town_center, DrsId::bld_town_center_player, DrsId::bld_debris, 4},
	{EntityType::barracks, DrsId::bld_barracks, DrsId::bld_barracks, DrsId::bld_debris},
	{EntityType::house, DrsId::bld_house, DrsId::bld_house, DrsId::bld_debris, 4},
	{EntityType::granary, DrsId::bld_granary, DrsId::bld_granary, DrsId::bld_debris},
	{EntityType::storage_pit, DrsId::bld_storage_pit, DrsId::bld_storage_pit, DrsId::bld_debris},
};

const std::vector<EntityImgInfo> entity_img_info {
	// alive, dying, decaying, attack, attack_follow, moving
	// alive, dying, ii_dying, decaying, ii_decaying, attack, ii_attack, attack_follow, moving
	// dying, decaying, attack, attack_follow, moving, alive
	{EntityType::bird1, 12, 12, 0, 12, 12, 0, 12, 12, DrsId::gif_bird1, DrsId::gif_bird1, DrsId::gif_bird1, DrsId::gif_bird1, DrsId::gif_bird1, DrsId::gif_bird1},
	{EntityType::villager, 6, 10, 10-1, 6, 15, 15-1, 15, 15, DrsId::gif_villager_die1, DrsId::gif_villager_decay, DrsId::gif_villager_attack, DrsId::gif_villager_move, DrsId::gif_villager_move, DrsId::gif_villager_stand},
	{EntityType::worker_wood1, 6, 10, 10-1, 6, 11, 11-1, 15, 15, DrsId::gif_worker_wood_die, DrsId::gif_worker_wood_decay, DrsId::gif_worker_wood_attack1, DrsId::gif_worker_wood_move, DrsId::gif_worker_wood_move, DrsId::gif_worker_wood_stand},
	{EntityType::worker_wood2, 6, 10, 10-1, 6, 11, 11-1, 15, 15, DrsId::gif_worker_wood_die, DrsId::gif_worker_wood_decay, DrsId::gif_worker_wood_attack2, DrsId::gif_worker_wood_move, DrsId::gif_worker_wood_move, DrsId::gif_worker_wood_stand},
	{EntityType::worker_gold, 6, 10, 10-1, 6, 11, 11-1, 15, 15, DrsId::gif_worker_miner_die, DrsId::gif_worker_miner_decay, DrsId::gif_worker_miner_attack, DrsId::gif_worker_miner_move, DrsId::gif_worker_miner_move, DrsId::gif_worker_miner_stand},
	{EntityType::worker_stone, 6, 10, 10-1, 6, 11, 11-1, 15, 15, DrsId::gif_worker_miner_die, DrsId::gif_worker_miner_decay, DrsId::gif_worker_miner_attack, DrsId::gif_worker_miner_move, DrsId::gif_worker_miner_move, DrsId::gif_worker_miner_stand},
	{EntityType::worker_berries, 6, 10, 10-1, 6, 27, 19, 15, 15, DrsId::gif_villager_die1, DrsId::gif_villager_decay, DrsId::gif_worker_berries_attack, DrsId::gif_villager_move, DrsId::gif_villager_move, DrsId::gif_villager_stand},
	{EntityType::melee1, 6, 10, 10-1, 6, 15, 15-1, 15, 15, DrsId::gif_melee1_die, DrsId::gif_melee1_decay, DrsId::gif_melee1_attack, DrsId::gif_melee1_move, DrsId::gif_melee1_move, DrsId::gif_melee1_stand},
	{EntityType::priest, 10, 10, 10-1, 6, 10, 10-1, 15, 15, DrsId::gif_priest_die, DrsId::gif_priest_decay, DrsId::gif_priest_attack, DrsId::gif_priest_move, DrsId::gif_priest_move, DrsId::gif_priest_stand},
};

static EntityInfo from_pc(EntityType type, const pc::Rule &rule, const char *name, float size, unsigned attack = 0) {
	return {type, size, rule.hp, attack, attack ? 1u : 0u, rule.icon, name,
	        Resources(rule.wood, rule.food, 0, 0), rule.seconds};
}

const std::vector<EntityInfo> entity_info {
	from_pc(EntityType::town_center, pc::town_center, "Town Center", 3),
	from_pc(EntityType::barracks, pc::barracks, "Barracks", 3),
	from_pc(EntityType::house, pc::house, "House", 2),
	from_pc(EntityType::granary, pc::granary, "Granary", 3),
	from_pc(EntityType::storage_pit, pc::storage_pit, "Storage Pit", 3),
	{EntityType::bird1, 5, 1, 0, 0, (unsigned)UnitIcon::villager, "Bird", Resources(0, 0, 0, 0)},
	from_pc(EntityType::villager, pc::villager, "Villager", 5, 3),
	{EntityType::worker_wood1, 5, 25, 3, 1, (unsigned)UnitIcon::villager, "Lumberjack", Resources(0, 50, 0, 0)}, // attacking tree
	{EntityType::worker_wood2, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "Lumberjack", Resources(0, 50, 0, 0)}, // gather wood
	{EntityType::worker_gold, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "Gold Miner", Resources(0, 50, 0, 0)}, // gather gold
	{EntityType::worker_stone, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "Stone Miner", Resources(0, 50, 0, 0)}, // gather stone
	{EntityType::worker_berries, 5, 25, 1, 1, (unsigned)UnitIcon::villager, "Forager", Resources(0, 50, 0, 0)}, // gather berries
	from_pc(EntityType::melee1, pc::melee1, "Clubman", 5, 3),
	// a priest converts units and does not deal damage while converting
	{EntityType::priest, 5, 25, 0, 0, (unsigned)UnitIcon::priest, "Priest", Resources(0, 0, 125, 0), 50},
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
};

}
