#pragma once

#include "../server.hpp"

namespace aoe::campaign {

// Map IDs are the stable pc_maps indices also persisted by .deche saves.
// These goals come from the bundled scenarios' player-victory records, not
// their localized prose. Regions use the placed object's centre in world tiles.
struct State {
	const IdPool<Entity> &entities;
	const std::vector<Player> &players;

	unsigned count(EntityType type, unsigned owner = 1, int left = 0, int top = 0,
	               int right = Terrain::max_size, int bottom = Terrain::max_size) const {
		unsigned total = 0;
		for (const auto &kv : entities) {
			const auto &e = kv.second;
			if (e.type == type && e.playerid == owner && e.is_alive() && !e.is_constructing() &&
			    !e.is_garrisoned() && e.x >= left && e.y >= top && e.x <= right && e.y <= bottom)
				++total;
		}
		return total;
	}

	// Government Centers can change ownership without being destroyed.
	// Wonders cannot be converted; distinguish the enemy's original from a
	// replacement placed by the player on exactly the same footprint.
	bool standing(EntityType type, int x, int y, unsigned owner = 0) const {
		for (const auto &kv : entities) {
			const auto &e = kv.second;
			if (e.type == type && e.is_alive() && e.x == x && e.y == y &&
			    (!owner || e.playerid == owner)) return true;
		}
		return false;
	}

	bool active(unsigned pid) const { return pid < players.size() && players[pid].alive; }
};

struct Rule {
	unsigned map;
	const char *vi, *en;
	// Zero = still in progress. Otherwise the winning player, not team.
	unsigned (*winner)(const State &);
};

inline const Rule *rule(unsigned map) {
	using E = EntityType;
	static constexpr Rule rules[] = {
		{5, "Giữ phế tích và tích đủ 800 thực.", "Hold the ruin and stockpile 800 food.", [](const State &s) {
			if (s.players[1].res.food >= 800 && s.count(E::ruins)) return 1u;
			return s.active(2) && s.players[2].res.food >= 2000 ? 2u : 0u;
		}},
		{6, "Tích đủ 1.000 đá và 1.000 vàng.", "Stockpile 1,000 stone and 1,000 gold.", [](const State &s) {
			const auto &res = s.players[1].res;
			if (res.stone >= 1000 && res.gold >= 1000) return 1u;
			return s.active(3) && s.players[3].res.gold >= 1000 ? 3u : 0u;
		}},
		{8, "Xây 1 nhà chính và 2 chòi tại tiền đồn.", "Complete a Town Center and two towers at the outpost.", [](const State &s) {
			return s.count(E::town_center, 1, 21,39,59,65) && s.count(E::tower, 1, 22,39,58,69) >= 2 ? 1u : 0u;
		}},
		{9, "Thu hồi di vật và đưa về vùng nhà chính.", "Recover the artifact and return it to the Town Center area.", [](const State &s) {
			// Naval Battle's original objective ends at (21, 71).
			return s.count(E::artifact, 1, 0,30,21,71) ? 1u : 0u;
		}},
		{10, "Hoàn thành một kỳ quan.", "Complete a Wonder.", [](const State &s) {
			return s.count(E::wonder) ? 1u : 0u;
		}},
		{11, "Phá nhà chính phủ tại Canaan.", "Destroy the Canaan Government Center.", [](const State &s) {
			return !s.standing(E::government, 88, 9) ? 1u : 0u;
		}},
		{23, "Giữ kỳ quan, phá kỳ quan địch và xây lại tại đó.", "Protect your Wonder, destroy and replace the enemy Wonder.", [](const State &s) {
			if (!s.count(E::wonder, 1, 183,114,183,114)) return 2u;
			return !s.standing(E::wonder, 68, 88, 2) && s.count(E::wonder, 1, 53,75,80,97) ? 1u : 0u;
		}},
		{31, "Có 5 ruộng và phá hết ruộng của đối thủ.", "Have five farms and remove the rival farms.", [](const State &s) {
			return s.count(E::farm) >= 5 && !s.count(E::farm, 2) ? 1u : 0u;
		}},
		{32, "Giữ phế tích và xây 2 chòi.", "Hold the ruin and complete two towers.", [](const State &s) {
			return s.count(E::ruins) && s.count(E::tower) >= 2 ? 1u : 0u;
		}},
		{44, "Đưa di vật đến đền.", "Bring the artifact to the temple.", [](const State &s) {
			return s.count(E::artifact, 1, 71,5,78,11) ? 1u : 0u;
		}},
		{55, "Phá nhà chính phủ của đối phương.", "Destroy the enemy Government Center.", [](const State &s) {
			return !s.standing(E::government, 136, 9) ? 1u : 0u;
		}},
		{57, "Đưa hai di vật về vùng cờ xanh hoặc đánh bại các đối thủ.", "Return both artifacts to the blue flags or defeat your opponents.", [](const State &s) {
			if (!s.active(2) && !s.active(3)) return 1u;
			// Two overlapping PC goal rectangles; a single object cannot satisfy both.
			const unsigned a = s.count(E::artifact, 1, 39,29,53,45);
			const unsigned b = s.count(E::artifact, 1, 40,27,52,45);
			const unsigned overlap = s.count(E::artifact, 1, 40,29,52,45);
			return a && b && a + b >= overlap + 2 ? 1u : 0u;
		}},
		{58, "Phá kỳ quan địch và xây kỳ quan trong vùng cờ.", "Destroy the enemy Wonder and build one inside the flags.", [](const State &s) {
			return !s.standing(E::wonder, 27, 7, 2) && s.count(E::wonder, 1, 107,186,113,195) ? 1u : 0u;
		}},
		{62, "Chiếm di vật và đưa về vùng xuất phát.", "Capture the artifact and bring it back to your homeland.", [](const State &s) {
			return s.count(E::artifact, 1, 1,96,49,119) ? 1u : 0u;
		}},
		{63, "Đánh bại các đối thủ.", "Defeat your opponents.", [](const State &s) {
			return !s.active(2) && !s.active(3) ? 1u : 0u;
		}}
	};
	for (const auto &r : rules) if (r.map == map) return &r;
	return nullptr;
}

} // namespace aoe::campaign
