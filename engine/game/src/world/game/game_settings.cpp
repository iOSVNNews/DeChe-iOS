#include "game_settings.hpp"

#include "../../engine/assets.hpp"

#include <random>

namespace aoe {

bool sp_randomize_teams = true;

PlayerSetting::PlayerSetting()
	: name(), color(0), civ(0), team(0), res(), active(false), type(PlayerType::human) {}

PlayerSetting::PlayerSetting(const std::string &name, int civ, unsigned team, Resources res)
	: name(name), color(0), civ(civ), team(team), res(res)
	, active(false), type(PlayerType::human) {}

const std::string &PlayerSetting::civilization() const {
	static const std::string none;
	return (unsigned)civ < old_lang.civ_names.size() ? old_lang.civ_names[civ] : none;
}

Resources PlayerSetting::cost(EntityType type) const {
	Resources result = entity_info.at((unsigned)type).cost;
	const auto &civ = civilization();
	if (type == EntityType::villager) {
		if (civ == "Shang") result.food = 35;
		else if (civ == "Palmyran") result.food = 75;
	}
	if (civ == "Roman" && is_building(type) && type != EntityType::farm && type != EntityType::wonder) {
		result.wood = result.wood * 85 / 100;
		result.stone = result.stone * 85 / 100;
	}
	if (civ == "Minoan" && type == EntityType::farm)
		result.wood = result.wood * 75 / 100;
	if (civ == "Choson" && type == EntityType::priest)
		result.gold = result.gold * 68 / 100;
	if (civ == "Choson" && type == EntityType::tower)
		result.stone = result.stone * 80 / 100;
	if (civ == "Yamato" && (type == EntityType::scout || type == EntityType::cavalry || type == EntityType::horse_archer)) {
		result.food = result.food * 75 / 100;
		result.gold = result.gold * 75 / 100;
	}
	if (civ == "Phoenician" && (type == EntityType::war_elephant || type == EntityType::elephant_archer)) {
		result.food = result.food * 75 / 100;
		result.gold = result.gold * 75 / 100;
	}
	if (civ == "Macedonian" && (type == EntityType::catapult || type == EntityType::ballista)) {
		result.wood /= 2;
		result.gold /= 2;
	}
	if (civ == "Minoan" && is_boat(type)) {
		result.wood = result.wood * 70 / 100;
		if (is_catapult_ship(type)) result.gold = result.gold * 70 / 100;
	}
	return result;
}

void sp_game_settings_randomize() {
	unsigned civs = old_lang.civ_names.size();

	if (civs < 1)
		return;

	std::random_device rd;
	std::mt19937 gen(rd());

	std::uniform_int_distribution<> rngCiv(0, civs - 1);
	std::uniform_int_distribution<> rngTeam(first_team_idx, sp_player_count - first_team_idx);

	for (unsigned i = first_player_idx, j = 1; i < sp_player_count; ++i, ++j) {
		PlayerSetting &ps = sp_players[i];

		ps.civ = rngCiv(gen);

		auto &names = old_lang.civs.at(old_lang.civ_names[ps.civ]);

		std::uniform_int_distribution<> rngName(0, names.size() - 1);
		ps.name = names[rngName(gen)];

		ps.team = sp_randomize_teams ? rngTeam(gen) : j;
	}
}

}
