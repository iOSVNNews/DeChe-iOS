#pragma once

#include "../server.hpp"
#include "campaign_identity.hpp"

#include <array>
#include <cmath>

namespace aoe::campaign {

// Map IDs are the stable pc_maps indices also persisted by .deche saves.
// These goals come from the bundled scenarios' player-victory records, not
// their localized prose. Regions use the placed object's centre in world tiles.
struct Region {
	int left, top, right, bottom;
	bool contains(const Entity &e) const {
		return e.x >= left && e.y >= top && e.x <= right && e.y <= bottom;
	}
};

struct State {
	const IdPool<Entity> &entities;
	const std::vector<Player> &players;
	const std::map<uint32_t, IdPoolRef> *identity = nullptr;

	const Kills *kills = nullptr;
	unsigned credited() const { return kills ? kills->winner() : 0; }
	bool has_original(uint32_t uid) const { return identity && identity->count(uid); }
	const Entity *original(uint32_t uid) const {
		if (!identity) return nullptr;
		auto it = identity->find(uid);
		return it != identity->end() && it->second != invalid_ref ? entities.try_get(it->second) : nullptr;
	}
	bool original_lives(uint32_t uid) const {
		const auto *e = original(uid);
		return e && e->is_alive();
	}
	bool original_in(uint32_t uid, Region region, unsigned owner = 1) const {
		const auto *e = original(uid);
		return e && e->is_alive() && !e->is_constructing() && !e->is_garrisoned() &&
		       e->playerid == owner && region.contains(*e);
	}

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

	// Placed buildings have zero construction ticks, even after conversion;
	// a new building that replaces one cannot hide the original's destruction.
	bool preplaced(EntityType type, float pc_x, float pc_y) const {
		for (const auto &kv : entities) {
			const auto &e = kv.second;
			const bool at_site = (e.x == std::round(pc_x) && e.y == std::round(pc_y)) ||
			                     (e.x == std::floor(pc_x) && e.y == std::floor(pc_y));
			if (e.type == type && at_site && e.is_alive() && !e.is_constructing() && !e.build_ticks) return true;
		}
		return false;
	}

	// Possession-only PC goals do not require leaving a transport.
	unsigned owns(EntityType type, unsigned owner = 1) const {
		unsigned total = 0;
		for (const auto &kv : entities) {
			const auto &e = kv.second;
			if (e.type == type && e.playerid == owner && e.is_alive()) ++total;
		}
		return total;
	}

	bool lives(EntityType type) const {
		for (const auto &kv : entities)
			if (kv.second.type == type && kv.second.is_alive()) return true;
		return false;
	}

	// Each flag needs a distinct completed tower. Adjacent regions touch, so
	// independent counts could accept one tower for more than one flag.
	template <size_t N>
	bool covers_sentry_sites(const std::array<Region, N> &zones) const {
		std::array<const Entity *, N> assigned{};
		for (const auto &kv : entities) {
			const auto &e = kv.second;
			if (e.type != EntityType::tower || e.playerid != 1 || !e.is_alive() || e.is_constructing() ||
			    !e.has(Upgrade::sentry_tower) || e.has(Upgrade::guard_tower) || e.has(Upgrade::ballista_tower))
				continue;
			std::array<bool, N> visited{};
			auto match = [&](auto &again, const Entity &candidate) -> bool {
				for (size_t n = 0; n < N; ++n) {
					if (visited[n] || !zones[n].contains(candidate)) continue;
					visited[n] = true;
					if (!assigned[n] || again(again, *assigned[n])) {
						assigned[n] = &candidate;
						return true;
					}
				}
				return false;
			};
			match(match, e);
		}
		for (const auto *site : assigned) if (!site) return false;
		return true;
	}

	// Microsoft AoE manual, "Customizing the global victory conditions":
	// conquest excludes noncombat ships, artifacts, ruins, and walls.
	bool conquest_survivor(unsigned owner) const {
		using E = EntityType;
		for (const auto &kv : entities) {
			const auto &e = kv.second;
			if (e.playerid != owner || !e.is_alive() || is_resource(e.type) || is_objective(e.type)) continue;
			if (e.type == E::wall || e.type == E::gate || e.type == E::bird1 ||
			    e.type == E::trade_boat || e.type == E::fishing_boat || e.type == E::transport_boat) continue;
			return true;
		}
		return false;
	}

	bool active(unsigned pid) const { return pid < players.size() && players[pid].alive; }
};

inline constexpr unsigned mission_lost = MAX_PLAYERS;
inline constexpr bool standard_mission(unsigned map) { return map == 15 || map == 16; }

struct Rule {
	unsigned map;
	const char *vi, *en;
	// Zero = in progress; mission_lost = defeat with no specific winner;
	// otherwise the winning player, not team.
	unsigned (*winner)(const State &);
	// This unit did not exist in older iPhone saves. Enable the goal only
	// after a real scenario initializer has seen the authored actor.
	EntityType actor = EntityType::max;
	unsigned actor_owner = 1;
	EntityType other = EntityType::max;
	bool needs_identity = false;
	bool needs_kills = false;

	bool can_start(const State &s) const {
		const unsigned target_count = actor == EntityType::discovery_site ? 5u : 1u;
		return (!needs_kills || (s.kills && s.kills->map == map)) &&
		       (!needs_identity || (s.identity && !s.identity->empty())) &&
		       (actor == EntityType::max || s.owns(actor, actor_owner) >= target_count) &&
		       (other == EntityType::max || s.lives(other));
	}
	bool applies_to(const std::string &briefing, bool has_identity = false, bool has_kills = false) const {
		// The already-persisted briefing identifies a campaign initialized
		// with this rule. Leave old saves on their old behavior instead of
		// interpreting a missing, not-yet-implemented hero as a casualty.
		// Standard missions additionally use this marker to protect the
		// previous single 200-second clock when an old save is resumed.
		return (!needs_kills || has_kills) && (!needs_identity || has_identity) &&
		       ((actor == EntityType::max && !standard_mission(map)) || briefing == vi || briefing == en);
	}
};

inline const Rule *rule(unsigned map) {
	using E = EntityType;
	static constexpr Rule rules[] = {
		{2, "Tìm đủ 5 dấu ngựa trắng trước người Libya.", "Find all five white horse sites before the Libyans.", [](const State &s) {
			std::array<unsigned, MAX_PLAYERS> found{};
			for (const auto &kv : s.entities) {
				const auto &e = kv.second;
				if (e.type != E::discovery_site) continue;
				// The fixed actor's animation index is unused. Store an integer
				// bitset in it so the stock save and local game-view packets
				// carry exactly the same flags without claiming the site itself.
				const unsigned mask = unsigned(e.subimage);
				for (unsigned pid = first_player_idx; pid < s.players.size(); ++pid)
					found[pid] += (mask >> pid) & 1u;
			}
			for (unsigned pid = first_player_idx; pid < s.players.size(); ++pid)
				if (found[pid] == 5 && s.active(pid)) return pid;
			return 0u;
		}, E::discovery_site, Player::gaia},
		{4, "Đánh bại bộ lạc đối phương.", "Defeat the rival tribe.", [](const State &s) {
			return !s.active(2) ? 1u : 0u;
		}},
		{5, "Giữ phế tích và tích đủ 800 thực.", "Hold the ruin and stockpile 800 food.", [](const State &s) {
			if (s.players[1].res.food >= 800 && s.count(E::ruins)) return 1u;
			return s.active(2) && s.players[2].res.food >= 2000 ? 2u : 0u;
		}},
		{6, "Tích đủ 1.000 đá và 1.000 vàng.", "Stockpile 1,000 stone and 1,000 gold.", [](const State &s) {
			const auto &res = s.players[1].res;
			if (res.stone >= 1000 && res.gold >= 1000) return 1u;
			return s.active(3) && s.players[3].res.gold >= 1000 ? 3u : 0u;
		}},
		{7, "Cải đạo đúng máy bắn tên của địch rồi đưa về vùng nhà chính.",
		    "Convert the marked enemy Ballista and return it to the Town Center area.", [](const State &s) {
			return s.original_in(1093, {45,29,71,71}) ? 1u : 0u;
		}, E::max, 1, E::max, true},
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
		{12, "Hoàn thành một tháp canh cấp Sentry cạnh mỗi cờ.", "Complete a separate Sentry Tower beside each flag.", [](const State &s) {
			static constexpr std::array<Region, 12> flags{{
				{154,132,163,142}, {75,198,86,210}, {51,183,62,196}, {80,160,92,174},
				{50,167,60,179}, {43,161,53,173}, {43,151,54,163}, {46,141,55,151},
				{32,125,42,137}, {22,127,32,138}, {14,126,25,141}, {4,127,14,142}
			}};
			return s.covers_sentry_sites(flags) ? 1u : 0u;
		}},
		{13, "Đánh bại Macedonia và giữ hai nhà chính ban đầu.", "Defeat Macedonia without losing either starting Town Center.", [](const State &s) {
			if (!s.preplaced(E::town_center, 82.5f,125.5f) || !s.preplaced(E::town_center, 132.5f,97.5f)) return 2u;
			return !s.active(2) ? 1u : 0u;
		}},
		{14, "Đưa 10 Quân đoàn La Mã vào diễn đàn giữa hai cờ vàng, không giết Archimedes.", "Bring ten Roman Legions into the forum marked by two yellow flags. Keep Archimedes alive.", [](const State &s) {
			// The two opponent destruction records both target this single
			// authored actor. Loss is clear; the PC's opponent tie priority
			// is not. Protect his life regardless of current ownership.
			if (!s.lives(E::hero_archimedes)) return mission_lost;
			static constexpr Region forum{74,31,93,48};
			unsigned legions = 0;
			for (const auto &kv : s.entities) {
				const auto &e = kv.second;
				if (e.playerid != 1 || !e.is_alive() || e.is_garrisoned() || e.is_constructing() || !forum.contains(e)) continue;
				legions += e.type == E::campaign_legion || (e.type == E::swordsman && e.has(Upgrade::legion));
			}
			return legions >= 10 ? 1u : 0u;
		}, E::campaign_legion, 1, E::hero_archimedes},
		{15, "Đánh bại cả hai đạo quân Carthage hoặc bảo vệ kỳ quan suốt 2.000 năm.",
		     "Defeat both Carthaginian forces or defend a Wonder for 2,000 years.", [](const State &s) {
			if (!s.conquest_survivor(1)) return mission_lost;
			return !s.conquest_survivor(2) && !s.conquest_survivor(3) ? 1u : 0u;
		}},
		{16, "Đánh bại Carthage hoặc bảo vệ kỳ quan suốt 2.000 năm.",
		     "Defeat Carthage or defend a Wonder for 2,000 years.", [](const State &s) {
			if (!s.conquest_survivor(1)) return mission_lost;
			return !s.conquest_survivor(2) ? 1u : 0u;
		}},
		{17, "Phá kỳ quan của Pontus.", "Destroy the Wonder of Pontus.", [](const State &s) {
			return !s.preplaced(E::wonder, 184.5f,101.5f) ? 1u : 0u;
		}},
		{18, "Phá tám bến thuyền của hải tặc và giữ Caesar sống.", "Destroy the eight pirate docks and keep Caesar alive.", [](const State &s) {
			if (!s.owns(E::hero_caesar)) return 2u;
			constexpr std::array<std::pair<float,float>, 8> docks{{
				{28.5f,194.5f}, {55.5f,182.5f}, {95.5f,187.5f}, {16.5f,39.5f},
				{15.5f,9.5f}, {84.5f,104.5f}, {133.5f,115.5f}, {118.5f,74.5f}
			}};
			for (const auto &dock : docks) if (s.preplaced(E::dock, dock.first, dock.second)) return 0u;
			return 1u;
		}, E::hero_caesar},
		{19, "Chiếm cả ba phế tích và giữ Caesar sống.", "Hold all three British ruins and keep Caesar alive.", [](const State &s) {
			if (!s.owns(E::hero_caesar)) return 2u;
			return s.owns(E::ruins) >= 3 ? 1u : 0u;
		}, E::hero_caesar},
		{20, "Hạ Vercingetorix và giữ Caesar sống.", "Defeat Vercingetorix and keep Caesar alive.", [](const State &s) {
			if (!s.owns(E::hero_caesar)) return 2u;
			return !s.lives(E::hero_vercingetorix) ? 1u : 0u;
		}, E::hero_caesar, 1, E::hero_vercingetorix},
		{21, "Đánh bại Pompey và giữ Caesar sống.", "Defeat Pompey without losing Caesar.", [](const State &s) {
			if (!s.owns(E::hero_caesar)) return 2u;
			return !s.active(3) ? 1u : 0u;
		}, E::hero_caesar},
		{22, "Đánh chìm thuyền Cleopatra và phá hai nhà chính địch.", "Sink Cleopatra's barge and destroy both enemy Town Centers.", [](const State &s) {
			// The south fortress is at y=142.5 in PC data, clamped to 142 on this 144-tile board.
			return !s.owns(E::hero_cleopatra, 3) && !s.preplaced(E::town_center, 36.5f,142.f) &&
			       !s.preplaced(E::town_center, 60.5f,75.5f) ? 1u : 0u;
		}, E::hero_cleopatra, 3},
		{23, "Giữ kỳ quan, phá kỳ quan địch và xây lại tại đó.", "Protect your Wonder, destroy and replace the enemy Wonder.", [](const State &s) {
			if (!s.count(E::wonder, 1, 183,114,183,114)) return 2u;
			return !s.standing(E::wonder, 68, 88, 2) && s.count(E::wonder, 1, 53,75,80,97) ? 1u : 0u;
		}},
		{24, "Phá ba chuồng ngựa của địch và đưa ba xe cống vật về chân kỳ quan.",
		     "Destroy the three marked enemy Stables and deliver the three wagons to the Wonder.", [](const State &s) {
			if (s.original_lives(8217) || s.original_lives(8219) || s.original_lives(8294)) return 0u;
			return s.original_in(5539, {132,109,143,123}) && s.original_in(4686, {132,109,143,123}) &&
			       s.original_in(4673, {132,112,142,123}) ? 1u : 0u;
		}, E::max, 1, E::max, true},
		{25, "Đánh bại Palmyran và giữ cả ba nhà chính ban đầu.", "Defeat Palmyra without losing any of the three starting Town Centers.", [](const State &s) {
			if (!s.preplaced(E::town_center, 147.5f,96.5f) || !s.preplaced(E::town_center, 89.5f,135.5f) ||
			    !s.preplaced(E::town_center, 14.5f,105.5f)) return 2u;
			return !s.active(2) ? 1u : 0u;
		}},
		{26, "Đánh bại quân Hung Nô màu đỏ.", "Defeat the red Huns.", [](const State &s) {
			return !s.active(2) ? 1u : 0u;
		}},
		{27, "Đưa Hannibal và hai voi bọc giáp ban đầu qua cặp cờ.",
		     "Take Hannibal and both original Armored Elephants past the two flags.", [](const State &s) {
			// The late PC record omitted the first object reference, and the
			// earlier copy points to a missing UID. The briefing explicitly
			// names the unique authored Hannibal for this first region.
			return s.original_in(22138, {0,183,20,199}) && s.original_in(6081, {0,183,19,199}) &&
			       s.original_in(6082, {0,182,17,199}) ? 1u : 0u;
		}, E::max, 1, E::max, true},
		{28, "Phá nhà chính phủ của Pergamum.", "Destroy the Pergamum Government Center.", [](const State &s) {
			return !s.preplaced(E::government, 107.5f,104.5f) ? 1u : 0u;
		}},
		{29, "Diệt quân đấu sĩ trước khi dân Ý bị tiêu diệt.", "Defeat the gladiators before the Italians fall.", [](const State &s) {
			if (!s.active(3)) return 2u;
			return !s.active(2) ? 1u : 0u;
		}},
		{30, "Đánh bại người Ba Tư.", "Defeat the Persians.", [](const State &s) {
			return !s.conquest_survivor(2) ? 1u : 0u;
		}},
		{31, "Có 5 ruộng và phá hết ruộng của đối thủ.", "Have five farms and remove the rival farms.", [](const State &s) {
			return s.count(E::farm) >= 5 && !s.count(E::farm, 2) ? 1u : 0u;
		}},
		{32, "Giữ phế tích và xây 2 chòi.", "Hold the ruin and complete two towers.", [](const State &s) {
			return s.count(E::ruins) && s.count(E::tower) >= 2 ? 1u : 0u;
		}},
		{33, "Xây nhà chính phủ trong vùng cờ Ionia hoặc chiếm ba phế tích.", "Build a Government Center inside the Ionian flags or capture all three ruins.", [](const State &s) {
			return s.count(E::government, 1, 123,56,143,72) || s.owns(E::ruins) >= 3 ? 1u : 0u;
		}},
		{34, "Hạ Hector và chiếm báu vật của Priam.", "Defeat Hector and capture the Treasure of Priam.", [](const State &s) {
			return !s.lives(E::hero_hector) && s.owns(E::artifact) ? 1u : 0u;
		}, E::hero_hector, 2},
		{35, "Chiếm di vật và phá ngôi đền của Minoan.", "Capture the artifact and destroy the Minoan temple.", [](const State &s) {
			return s.owns(E::artifact) && !s.preplaced(E::temple, 124.5f,1.5f) ? 1u : 0u;
		}},
		{36, "Thu hồi đủ bốn di vật của Sparta.", "Capture all four Spartan artifacts.", [](const State &s) {
			return s.owns(E::artifact) >= 4 ? 1u : 0u;
		}},
		{xenophon_map, "Thu hồi di vật và đưa nó đến sát nhà chính phủ gốc ở phía bắc.",
		 "Recover the artifact and bring it alongside your original Government Center in the north.", [](const State &s) {
			const auto *wagon = s.original(xenophon_wagon);
			const auto *center = s.original(xenophon_center);
			// Original briefing names your Government Center, not any
			// nearby replacement and not an enemy-controlled one.
			return wagon && center && wagon->playerid == 1 && center->playerid == 1 &&
			       wagon->is_alive() && !wagon->is_garrisoned() && center->is_alive() &&
			       !center->is_constructing() && footprint_contact(wagon->x, wagon->y, *center) ? 1u : 0u;
		}, E::max, 1, E::max, true},
		{38, "Phá kỳ quan của Lydia và Phoenicia hoặc đánh bại mọi đối thủ.",
		     "Destroy the Lydian and Phoenician Wonders or defeat all enemies.", [](const State &s) {
			if (s.credited()) return 1u;
			return !s.conquest_survivor(2) && !s.conquest_survivor(3) && !s.conquest_survivor(4) ? 1u : 0u;
		}, E::max, 1, E::max, false, true},
		{39, "Cải đạo hoặc đánh bại người Elam và Akkad.", "Convert or defeat the Elamites and Akkadians.", [](const State &s) {
			return !s.conquest_survivor(2) && !s.conquest_survivor(3) ? 1u : 0u;
		}},
		{40, "Chiếm hai di vật và đưa chúng về khu vực phía đông.", "Recover both artifacts and return them to the eastern region.", [](const State &s) {
			return s.count(E::artifact, 1, 93,0,119,88) >= 2 && s.count(E::artifact, 1, 93,0,119,87) ? 1u : 0u;
		}},
		{41, "Đánh bại người Hittite.", "Defeat the Hittites.", [](const State &s) {
			return !s.active(4) ? 1u : 0u;
		}},
		{42, "Đánh bại người Elamite.", "Defeat the Elamites.", [](const State &s) {
			return !s.active(2) ? 1u : 0u;
		}},
		{43, "Chiếm di vật.", "Capture the artifact.", [](const State &s) {
			return s.owns(E::artifact) ? 1u : 0u;
		}},
		{44, "Đưa di vật đến đền.", "Bring the artifact to the temple.", [](const State &s) {
			return s.count(E::artifact, 1, 71,5,78,11) ? 1u : 0u;
		}},
		{45, "Đánh bại quân Chaldea và Assyria.", "Defeat the Chaldeans and Assyrians.", [](const State &s) {
			return !s.conquest_survivor(2) && !s.conquest_survivor(3) ? 1u : 0u;
		}},
		{46, "Phá kỳ quan của Nineveh.", "Destroy the Wonder of Nineveh.", [](const State &s) {
			return s.credited();
		}, E::max, 1, E::max, false, true},
		{47, "Hạ thủ lĩnh Izumo.", "Defeat the Izumo leader.", [](const State &s) {
			return s.credited();
		}, E::hero_xerxes, 2, E::max, true, true},
		{48, "Thu hồi đủ sáu di vật đã bị đánh cắp.", "Recover all six stolen artifacts.", [](const State &s) {
			return s.owns(E::artifact) >= 6 ? 1u : 0u;
		}},
		{49, "Chiếm di vật.", "Capture the artifact.", [](const State &s) {
			return s.owns(E::artifact) ? 1u : 0u;
		}},
		{50, "Phá đền Izumo và xây một đền mới trong vùng linh thiêng.", "Destroy the Izumo Temple and complete one on the sacred site.", [](const State &s) {
			return !s.preplaced(E::temple, 91.5f,4.5f) && s.count(E::temple, 1, 87,2,93,8) ? 1u : 0u;
		}},
		{51, "Đưa di vật về đảo của mình.", "Return the artifact to your island.", [](const State &s) {
			return s.count(E::artifact, 1, 0,32,7,46) ? 1u : 0u;
		}},
		{52, "Phá nhà chính phủ Kyushu.", "Destroy the Kyushu Government Center.", [](const State &s) {
			return !s.preplaced(E::government, 22.5f,87.5f) ? 1u : 0u;
		}},
		{53, "Đánh bại Scilla và giữ nhà chính phủ Paekche.", "Defeat Scilla and protect the Paekche Government Center.", [](const State &s) {
			if (!s.preplaced(E::government, 51.5f,3.5f)) return 2u;
			return !s.active(2) ? 1u : 0u;
		}},
		{54, "Đánh bại quân Đường.", "Defeat the Tang.", [](const State &s) {
			return !s.conquest_survivor(2) ? 1u : 0u;
		}},
		{55, "Phá nhà chính phủ của đối phương.", "Destroy the enemy Government Center.", [](const State &s) {
			return !s.standing(E::government, 136, 9) ? 1u : 0u;
		}},
		{56, "Hạ 6 lính rìu và 3 lính ném đá La Mã.", "Defeat six Roman Axemen and three Slingers.", [](const State &s) {
			return s.credited();
		}, E::max, 1, E::max, false, true},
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
		{60, "Chiếm phế tích đang do quân nổi dậy giữ.", "Capture the ruin held by the rebels.", [](const State &s) {
			return s.owns(E::ruins) ? 1u : 0u;
		}},
		{61, "Dùng quân cải đạo để lập căn cứ và đánh bại hai phe Mitanni.", "Use converts to establish your base and defeat both Mitanni forces.", [](const State &s) {
			return !s.conquest_survivor(2) && !s.conquest_survivor(3) ? 1u : 0u;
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
