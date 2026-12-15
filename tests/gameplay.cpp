#include "../engine/game/src/engine.hpp"
#include "../engine/game/src/localization.hpp"
#include "../engine/game/src/ui/mobile-cheats.hpp"
#include "../engine/game/src/ui/mobile-choices.hpp"
#include "../engine/game/src/world/pc_random_maps.hpp"
#include "../engine/game/src/world/techtree.hpp"
#include "bb_ios.h"
#include "bb_save_files.hpp"
#include "bb_diagnostics.hpp"

#define MINIZ_HEADER_FILE_ONLY
#include <miniz.c>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace aoe {

static void require(bool condition, const char *message) {
	if (!condition) { std::cerr << "Check failed: " << message << std::endl; throw std::runtime_error(message); }
}

#if defined(__linux__)
static void check_cheat_touch_route() {
	SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
	require(SDL_InitSubSystem(SDL_INIT_VIDEO) == 0, "Initialize SDL for the cheat touch test");
	SDL_Window *win = SDL_CreateWindow("cheat-test", 0, 0, 667, 375, SDL_WINDOW_HIDDEN);
	require(win != nullptr, "Open the dummy touch viewport");
	ImGui::CreateContext();
	bb::reset_game_controls();
	bb::game_frame();
	bb::take_action(); // automatic camera centering on new games
	bb::frame(win);
	bb::begin_controls();
	const auto rect = ImGui::GetIO().DisplaySize;
	bb::hud_rects(0, 0, int(rect.x), int(rect.y), 0, 0, 0, 0);
	const int pow = bb::cheat_choice_0 + 11;
	const float h = 44 * bb::touch_logical_scale();
	bb::touch_target(pow, 120, 180, 200, h);
	auto touch = [&](Uint32 type, float px, float py) {
		SDL_Event e{};
		e.type = type;
		e.tfinger.fingerId = 2;
		e.tfinger.x = px/rect.x;
		e.tfinger.y = py/rect.y;
		require(bb::event(e, win), "Native cheat touch consumed by the HUD");
	};
	touch(SDL_FINGERDOWN, 220, 180+h/2);
	touch(SDL_FINGERUP, 220, 180+h/2);
	require(bb::take_action() == pow && bb::take_action() == 0, "Tap invokes the exact preset once");
	touch(SDL_FINGERDOWN, 220, 180+h/2);
	touch(SDL_FINGERUP, 220, 180+h+15);
	require(bb::take_action() == 0, "Release outside does not trigger a cheat preset");
	bb::reset_game_controls();
	ImGui::DestroyContext();
	SDL_DestroyWindow(win);
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
	SDL_ResetHint(SDL_HINT_VIDEODRIVER);
}
#endif

class TestServer final : public IServer {
public:
	unsigned winner = 999;
	bool is_running() const noexcept override { return true; }
	void close() override {}
	void broadcast(NetPkg &pkg, bool = true) override {
		if (pkg.hdr.type == (unsigned)NetPkgType::gameover) winner = pkg.get_gameover();
	}
};

class GameplayTest {
	static void setup(World &w, IServer &server, bool cpu = false) {
		w.s = &server;
		w.scn.players.emplace_back("Player", 0, 1, Resources());
		w.scn.players.emplace_back("Computer", 0, 2, Resources());
		w.scn.players[2].type = cpu ? PlayerType::cpu : PlayerType::human;
		w.scn.type = TerrainType::flat;
		w.scn.popcap = 100;
		w.create_terrain();
		w.create_players();
	}
	static Entity &find(World &w, EntityType type, unsigned pid) {
		for (auto &kv : w.entities)
			if (kv.second.type == type && kv.second.playerid == pid && kv.second.is_alive()) return kv.second;
		throw std::runtime_error("Entity not found");
	}
	static void check_unit_lines() {
		using E = EntityType;
		using U = Upgrade;
		// Rise of Rome data2/empires.dat: 0, 59, 60, 68, 118 are
		// unlock effects (not optional bonuses to an already-trainable line).
		World w; TestServer server;
		setup(w, server);
		auto &p = w.players[1];
		auto &dev = p.development;
		p.res = Resources(5000, 5000, 5000, 5000);
		w.add_building(E::dock, 1, 8, 8);
		w.add_building(E::range, 1, 12, 8);
		w.add_building(E::stable, 1, 16, 8);
		auto &dock = find(w, E::dock, 1);
		auto &range = find(w, E::range, 1);
		auto &stable = find(w, E::stable, 1);
		require(w.queue_unit(dock, E::trade_boat) && !w.queue_unit(dock, E::warship),
		        "Stone Age dock offers trade but not warships");
		dev.age = 3;
		const auto before = p.res;
		require(!w.queue_unit(stable, E::chariot) && !w.queue_unit(range, E::chariot_archer) &&
		        !w.queue_unit(range, E::horse_archer) && before.food == p.res.food &&
		        before.wood == p.res.wood && before.gold == p.res.gold,
		        "Rejected training never charges resources");
		require(!ui::training_requirement(E::chariot_archer, dev, "Egyptian").empty(),
		        "HUD explains the Wheel prerequisite");
		dev.completed.set(U::wheel);
		require(w.queue_unit(stable, E::chariot) && w.queue_unit(range, E::chariot_archer) &&
		        ui::training_requirement(E::chariot_archer, dev, "Egyptian").empty() &&
		        !ui::training_requirement(E::chariot_archer, dev, "Roman").empty(),
		        "Wheel enables both chariot lines only for eligible civilizations");
		dev.age = 4;
		require(w.queue_unit(range, E::horse_archer) && !w.queue_unit(dock, E::fire_galley),
		        "Iron Age enables Horse Archer, but Naval Ram also needs War Galley");
		dev.completed.set(U::war_galley);
		require(w.queue_unit(dock, E::fire_galley), "War Galley unlocks Naval Ram at the dock");
		dev.completed.set(U::composite_bow);
		require(!dev.can_learn(U::heavy_horse_archer) && dev.missing_upgrade(U::heavy_horse_archer) == U::arch_armor3,
		        "Heavy Horse Archer needs Chain Mail for archers, not Composite Bow");
		dev.completed.set(U::arch_armor3);
		require(dev.can_learn(U::heavy_horse_archer) && dev.can_learn(U::heavy_catapult),
		        "Heavy Horse Archer and ordinary Catapult research follow DAT 38 and 54");
		require(civ_allows_unit("Shang", E::academy) && civ_allows_unit("Shang", E::hoplite) &&
		        civ_allows_unit("Shang", E::ballista) && civ_allows_upgrade("Shang", U::cataphract) &&
		        !civ_allows_upgrade("Shang", U::phalanx), "Shang trains Hoplite but not Phalanx");
		require(civ_allows_unit("Sumerian", E::chariot_archer) && !civ_allows_unit("Sumerian", E::cavalry) &&
		        !civ_allows_unit("Sumerian", E::elephant_archer) && civ_allows_unit("Assyrian", E::cavalry) &&
		        !civ_allows_unit("Macedonian", E::camel) && civ_allows_unit("Macedonian", E::horse_archer),
		        "Civ-specific unit enables and disables match PC tech trees");

		const auto saved = old_lang.civ_names;
		old_lang.civ_names = {"Macedonian", "Choson", "Hittite", "Carthaginian", "Yamato"};
		p.init.civ = 0;
		require(p.init.cost(E::catapult).wood == 90 && p.init.cost(E::ballista).gold == 40 &&
		        entity_info.at(unsigned(E::ballista)).time == 50, "Macedonian workshop discount and Ballista train time");
		w.spawn_unit(E::hoplite, 1, 10, 12);
		require(find(w, E::hoplite, 1).pierce_armor() == 2 && find(w, E::hoplite, 1).stats.maxhp == 120,
		        "Macedonian academy bonus is pierce armor, not extra HP");
		p.init.civ = 1;
		require(p.init.cost(E::priest).gold == 85, "Choson priest discount");
		w.spawn_unit(E::swordsman, 1, 11, 12);
		auto &sword = find(w, E::swordsman, 1);
		require(sword.stats.hp == 60 && sword.melee_armor() == 1, "No early Choson sword HP bonus");
		sword.stats.hp -= 11;
		TechMask tech{};
		tech.set(U::broad_sword); tech.set(U::long_sword);
		sword.apply_upgrades(tech);
		require(sword.stats.maxhp == 160 && sword.stats.hp == 149 && sword.melee_armor() == 2,
		        "Choson long swordsmen gain 80 HP without healing damage");
		tech.set(U::legion);
		sword.apply_upgrades(tech); sword.apply_upgrades(tech);
		require(sword.stats.maxhp == 240 && sword.stats.hp == 229 && sword.stats.attack == 13,
		        "Choson legion gets its civ bonus exactly once");

		p.init.civ = 2;
		w.spawn_unit(E::catapult, 1, 12, 12);
		auto &cat = find(w, E::catapult, 1);
		tech = {}; tech.set(U::heavy_catapult); cat.apply_upgrades(tech);
		require(cat.stats.maxhp == 150 && cat.stats.attack == 60 && cat.attack_range() == 12,
		        "Hittite doubles the correct catapult tier HP");
		p.init.civ = 3;
		w.spawn_unit(E::transport_boat, 1, 13, 12);
		auto &boat = find(w, E::transport_boat, 1);
		tech = {}; tech.set(U::heavy_transport); boat.apply_upgrades(tech);
		require(boat.stats.maxhp == 200 && std::abs(boat.movement_speed() - 2.5f) < .001f,
		        "Carthaginian heavy transport has its own speed bonus");
		p.init.civ = 4;
		w.spawn_unit(E::warship, 1, 14, 12);
		auto &ship = find(w, E::warship, 1);
		require(ship.stats.maxhp == 208 && ship.reload_ms() == 1700, "Yamato War Galley HP and reload");
		dev.completed.set(U::trireme); ship.apply_upgrades(dev.completed);
		require(ship.stats.maxhp == 260 && ship.reload_ms() == 1800, "Yamato Trireme HP and reload");
		old_lang.civ_names = saved;

		Entity villager(invalid_ref, E::villager, 1u, 0.f, 0.f, 0.f);
		villager.civ_tag = "Palmyran";
		require(std::abs(villager.movement_speed() - 1.1f) < .001f, "Palmyran productivity is not a walking speed bonus");
		villager.civ_tag = "Assyrian";
		villager.apply_upgrades(dev.completed);
		require(std::abs(villager.movement_speed() - 2.f) < .001f, "Assyrian speed adds 0.2 to Wheel, not a multiplier");

		Entity ha(invalid_ref, E::horse_archer, 1u, 0.f, 0.f, 0.f);
		tech = {}; tech.set(U::arch_armor1); tech.set(U::cav_armor1); tech.set(U::bronze_shield);
		ha.apply_upgrades(tech);
		require(ha.melee_armor() == 2 && ha.pierce_armor() == 2, "Mounted archers never stack cavalry and infantry armor");
		tech.set(U::nobility); ha.apply_upgrades(tech);
		tech.set(U::heavy_horse_archer); ha.apply_upgrades(tech);
		Entity fresh(invalid_ref, E::horse_archer, 1u, 0.f, 0.f, 0.f);
		fresh.apply_upgrades(tech);
		require(ha.stats.maxhp == 103 && fresh.stats.maxhp == ha.stats.maxhp,
		        "Nobility scales target-tier HP independent of research order");
	}

	static void check_carcass_contact() {
		using E = EntityType;
		for (auto meat : {E::dead_gazelle, E::dead_elephant, E::dead_lion, E::dead_crocodile}) {
			World w; TestServer server;
			setup(w, server);
			w.add_building(E::town_center, 1, 10, 10);
			w.add_unit(E::villager, 1, 14, 10);
			// The diagonal projection used to show a large gap while already collecting.
			w.add_resource(meat, 15, 11, 0);
			auto &worker = find(w, E::villager, 1);
			auto &body = find(w, meat, 0);
			require(worker.task_attack(body) && worker.state == EntityState::attack_follow,
			        "Walk up to a carcass instead of harvesting across a diagonal");
			const int food = w.players[1].res.food;
			unsigned hp = body.stats.hp;
			for (int i = 0; i < 32 * DEFAULT_TICKS_PER_SECOND; ++i) {
				w.tick_entities();
				if (body.stats.hp != hp || worker.state == EntityState::attack)
					require(std::hypot(worker.x - body.x, worker.y - body.y) <= .751f,
					        "Only gather meat within physical contact, including after a return trip");
				hp = body.stats.hp;
			}
			require(w.players[1].res.food >= food + 10 && worker.cargo.food > 0,
			        "Gather, deliver and resume close to the same carcass");
		}
	}
	static void check_starting_ages() {
		using E = EntityType;
		for (unsigned mode : {0u, 1u}) {
			for (unsigned player = 1; player <= 4; ++player) {
				const unsigned ai = 5 - player;
				TestServer server;
				Server host(MatchMode::Offline);
				host.configure_match("", 1, 0, 1, mode);
				host.set_offline_start_ages(player, ai);
				World &w = host.w;
				w.scn.width = w.scn.height = 72;
				w.scn.seed = 127;
				setup(w, server, true);
				require(w.development(0).age == 1, "Neutral animals do not inherit the AI age");
				for (unsigned id : {1u, 2u}) {
					const unsigned expected = id == 1 ? player : ai;
					const auto dev = host.development(id);
					require(dev.age == expected && w.players[id].view().age == expected &&
					        w.players[id].get_score().age == expected, "Mixed starting ages reach simulation and HUD");
					require(dev.can_learn(Upgrade::tower) == (expected >= 2) &&
					        dev.can_learn(Upgrade::wheel) == (expected >= 3) &&
					        dev.can_learn(Upgrade::engineering) == (expected == 4) &&
					        dev.available(false) == (expected != 4), "Starting age gates research and the next age");
					require(!dev.gear && !dev.learned(Upgrade::tower) && !dev.can_learn(Upgrade::legion) &&
					        w.players[id].res.gold == w.scn.res.gold, "No free upgrades, gear or extra resources");
				}
				if (mode == 0) {
					// The first AI production order must respect its own age, not the human's.
					w.players[2].res = Resources(500, 500, 500, 500);
					w.add_building(E::town_center, 2, 25, 25);
					w.add_building(E::barracks, 2, 30, 25);
					w.add_building(E::house, 2, 20, 25);
					w.add_building(E::house, 2, 20, 20);
					for (int i = 0; i < 6; ++i) w.add_unit(E::villager, 2, 22.f+i, 29);
					w.strategy_ticks = DEFAULT_TICKS_PER_SECOND - 1;
					w.tick_strategy();
					const auto queue = w.production(find(w, E::barracks, 2).ref);
					require(queue.queued && queue.units.front() == (ai >= 3 ? E::swordsman : E::melee1),
					        "AI strategy uses its starting age");
				} else if (player == 2) {
					w.create_entities();
					const auto file = (std::filesystem::temp_directory_path() / "deche-start-ages.deche").string();
					require(w.save_game(file), "Save an offline match with unequal ages");
					Server resume(MatchMode::Offline);
					resume.set_offline_start_ages(4, 1);
					resume.w.s = &server;
					require(resume.w.load_game(file) && resume.development(1).age == player &&
					        resume.development(2).age == ai, "Continue uses saved ages, not current preferences");
					std::filesystem::remove(file);
				}
			}
		}
		for (auto mode : {MatchMode::Offline, MatchMode::Online}) {
			TestServer server;
			Server host(mode);
			host.configure_match("", 1, 0, 1, mode == MatchMode::Online ? 1 : 2);
			host.set_offline_start_ages(4, 3);
			host.w.scn.age = 4;
			host.w.scn.width = host.w.scn.height = 72;
			host.w.scn.seed = 127;
			setup(host.w, server, true);
			require(host.development(1).age == 1 && host.development(2).age == 1,
			        "Online rooms and campaigns ignore offline age preferences");
		}
		TestServer server;
		Server host(MatchMode::Offline);
		host.set_offline_start_ages(-1, 999);
		setup(host.w, server, true);
		require(host.development(1).age == 1 && host.development(2).age == 4, "Valid starting age bounds");
	}
public:
	static void check_campaign_rosters(const std::string &root) {
		// Independent inventory of the original 64 mission object blocks:
		// highest owner with an authored piece, excluding scenario markers.
		constexpr unsigned last_owner[] = {
			1,1,2,1,2,2,4,2,2,2,4,2,7,2,4,3,2,5,4,5,5,3,4,4,5,4,5,4,4,3,2,4,
			2,3,3,4,4,5,4,3,4,4,2,8,5,3,7,2,2,4,4,2,3,3,2,2,2,3,4,1,2,3,2,3,
		};
		static_assert(std::size(last_owner) == pc_map_count);
		for (unsigned map = 0; map < pc_map_count; ++map) {
			for (unsigned lobby_count : {3u, MAX_PLAYERS}) {
				TestServer host;
				World w;
				w.s = &host;
				w.game_root = root;
				w.map_mode = 2;
				w.map_index = map;
				w.scn.width = w.scn.height = pc_maps[map].size;
				for (unsigned i = 1; i < lobby_count; ++i)
					w.scn.players.emplace_back("Lobby", 0, i == 1 ? 3u : i, Resources());
				w.create_terrain();
				require(w.campaign_loaded && w.campaign_data.roster_complete, pc_maps[map].title);
				w.create_players();
				w.create_entities();
				require(w.campaign_loaded && w.players.size() == last_owner[map] + 1 &&
				        w.scn.players.size() == w.players.size() && w.player_fog.size() == w.players.size(),
				        pc_maps[map].title);
				for (unsigned pid = 1; pid < w.players.size(); ++pid) {
					require(w.players[pid].has_entities(), pc_maps[map].title);
					const bool ally = pid == 1 || w.campaign_data.players[0].diplomacy[pid - 1] == 0;
					require(w.players[pid].init.team == (ally ? 1u : pid) &&
					        w.scn.players[pid].team == w.players[pid].init.team, pc_maps[map].title);
				}
			}
		}
		{
			// A future mission can leave an interior gap. Never renumber its owners.
			TestServer host;
			World w;
			w.s = &host;
			w.map_mode = 2;
			w.campaign_loaded = w.campaign_data.roster_complete = true;
			w.campaign_data.objects = {{1, 83, 5, 5, 0}, {4, 83, 8, 8, 0}, {8, 112, 10, 10, 0}};
			w.scn.players.emplace_back("Player", 0, 1, Resources());
			w.scn.players.emplace_back("Lobby CPU", 0, 2, Resources());
			w.create_players();
			require(w.players.size() == 5 && w.players[4].type == PlayerType::cpu,
			        "Sparse campaign roster preserves original owner 4");
			w.campaign_data.roster_complete = false;
			w.scn.players.resize(3);
			w.create_players();
			require(w.players.size() == 3, "Incomplete campaign metadata does not rewrite lobby slots");
		}
		{
			TestServer host;
			World w(MatchMode::Online);
			w.s = &host;
			w.map_mode = 2;
			w.campaign_loaded = w.campaign_data.roster_complete = true;
			w.campaign_data.objects = {{1, 83, 5, 5, 0}, {8, 83, 8, 8, 0}};
			w.scn.players.emplace_back("Player", 0, 1, Resources());
			w.scn.players.emplace_back("Guest", 0, 2, Resources());
			w.create_players();
			require(w.players.size() == 3, "Campaign roster never overrides an online lobby");
		}
		{
			// Same TCP pathway as the mobile quick game: start with a two-seat
			// lobby, then receive Birth of Rome's seven authored players.
			Server host(MatchMode::Offline);
			constexpr unsigned mission = 12, port = 39874;
			host.configure_match(root, 1, mission, 1, 2);
			struct Guard {
				Server &host;
				std::thread worker;
				~Guard() {host.close(); if (worker.joinable()) worker.join();}
			} guard{host, std::thread([&] {host.mainloop(port, 1, true);})};
			host.wait_active(true);
			Client client("Campaign player");
			client.start("127.0.0.1", port);
			for (int i = 0; i < 200 && !client.is_joined(); ++i)
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			require(client.is_joined(), "Campaign client joins offline host");
			client.send_players_resize(3);
			ScenarioSettings config;
			config.width = config.height = pc_maps[mission].size;
			client.send_scn_vars(config);
			client.claim_player(1);
			client.send_ready(true);
			std::this_thread::sleep_for(std::chrono::milliseconds(80));
			client.send_start_game();
			GameView view;
			for (int i = 0; i < 200; ++i) {
				view.try_read(client.g);
				if (client.is_running() && view.players.size() == 8 && !view.entities.empty()) break;
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			require(client.is_running() && view.players.size() == 8 && !view.entities.empty(),
			        "Offline client receives full campaign roster and entities");
			{
				std::lock_guard<std::mutex> lk(host.w.m);
				require(host.w.players.size() == 8 && host.w.players[7].has_entities() &&
				        host.w.players[1].type == PlayerType::human && !host.match_failed(),
				        "Original faction at slot 7 survives, player keeps control of slot 1");
			}
			client.stop();
		}
		std::cout << "PASS: all 64 PC campaign rosters at minimum and maximum lobby seats; offline TCP roster sync\n";
	}
	static void check_map(const std::string &root, unsigned id, unsigned count) {
		TestServer server;
		World world;
		world.s = &server;
		world.game_root = root;
		world.map_index = id;
		world.scn.width = world.scn.height = pc_maps[id].size;
		world.scn.seed = 1;
		world.scn.villagers = 3;
		for (unsigned i = 1; i <= count; ++i)
			world.scn.players.emplace_back("Player", 0, i, Resources());
		world.create_terrain();
		require(world.pc_tiles.size() == pc_maps[id].size * pc_maps[id].size, pc_maps[id].title);
		world.create_players();
		world.create_entities();
		for (unsigned i = 1; i <= count; ++i) {
			for (auto type : {EntityType::town_center, EntityType::barracks}) {
				auto &b = find(world, type, i);
				for (int y = int(b.y)-1; y <= int(b.y)+1; ++y)
					for (int x = int(b.x)-1; x <= int(b.x)+1; ++x)
						require(is_dry_land(Terrain::tile_type(world.t.tile_at(x,y))), "Building on shoreline");
			}
			require(world.population(i) == 3, "Missing starting workers");
		}
		unsigned w=16, h=16, edge=world.t.w-1;
		auto last = world.fetch_terrain(edge,edge,w,h);
		require(w==1 && h==1 && last.tiles.at(0)==world.t.tile_at(edge,edge), "Last PC tile");
	}
	static void check_campaign(const std::string &root) {
		{
			TestServer cmpServer;
			World cmp;
			cmp.s = &cmpServer; cmp.game_root = root; cmp.map_index = 0; cmp.map_mode = 2;
			cmp.player_start_age = 4; cmp.ai_start_age = 3; // Must not override scenario progression.
			cmp.scn.width = cmp.scn.height = pc_maps[0].size;
			for (unsigned i = 1; i <= 8; ++i) cmp.scn.players.emplace_back("Player", 0, i, Resources());
			cmp.create_terrain();
			require(cmp.campaign_loaded, "Campaign scenario loads terrain and metadata");
			cmp.create_players();
			cmp.create_entities();
			require(cmp.entities.size() > 10, "Campaign scenario places mission units and buildings");
			require(!cmp.campaign_has_enemies, "Hunting campaign starts with no enemies");
			require(cmp.players[1].development.age == 1, "Hunting campaign starts in Stone Age");
			for (int i = 0; i < 60; ++i) cmp.tick();
			require(!cmp.gameover, "Hunting campaign must NOT auto-win on tick 1");
			for (int k = 0; k < 6; ++k) cmp.add_unit(EntityType::villager, 1, 18.f + k, 18.f);
			cmp.strategy_ticks = DEFAULT_TICKS_PER_SECOND - 1;
			cmp.tick();
			require(cmp.gameover && cmpServer.winner == 1, "Hunting campaign wins at 7 villagers");
		}
		{
			TestServer dServer;
			World d;
			d.s = &dServer; d.game_root = root; d.map_index = 3; d.map_mode = 2;
			d.scn.width = d.scn.height = pc_maps[3].size;
			for (unsigned i = 1; i <= 4; ++i) d.scn.players.emplace_back("Player", 0, i, Resources());
			d.create_terrain();
			d.create_players();
			d.create_entities();
			require(d.campaign_loaded && d.players[1].development.age == 1, "Dawn of a New Age starts in Stone Age");
			for (int i = 0; i < 40; ++i) d.tick();
			require(!d.gameover, "Dawn of a New Age must not instant-win");
			d.players[1].res.food = 500;
			d.strategy_ticks = DEFAULT_TICKS_PER_SECOND - 1;
			d.tick();
			require(!d.gameover, "Dawn of a New Age does not end when the upgrade becomes affordable");
			d.players[1].res.food = 0; // Cost paid.
			d.players[1].development.age = 2;
			d.strategy_ticks = DEFAULT_TICKS_PER_SECOND - 1;
			d.tick();
			require(d.gameover && dServer.winner == 1, "Dawn of a New Age wins upon reaching Tool Age");
		}
		// Real PC scenarios: use the original terrain, object ownership, teams and
		// starting resources, then advance only the conditions under test.
		using E = EntityType;
		auto pulse = [](World &w) {
			w.strategy_ticks = DEFAULT_TICKS_PER_SECOND - 1;
			w.tick();
		};
		auto load = [&](World &w, TestServer &server, unsigned map) {
			w.s = &server; w.game_root = root; w.map_index = map; w.map_mode = 2;
			w.scn.width = w.scn.height = pc_maps[map].size;
			for (unsigned p = 1; p <= 8; ++p) w.scn.players.emplace_back("Player", 0, p, Resources());
			w.create_terrain(); w.create_players(); w.create_entities();
			require(w.campaign_loaded, pc_maps[map].title);
			pulse(w);
			require(!w.gameover, pc_maps[map].title);
		};
		auto capture = [&](World &w, E type) {
			const auto &e = find(w, type, 0);
			w.add_unit(E::villager, 1, e.x, e.y);
			pulse(w);
			require(find(w, type, 1).is_alive(), "Capture the actual mission object");
		};
		auto place = [](World &w, E type, int left, int top, int right, int bottom) -> Entity & {
			for (int y = top; y <= bottom; ++y)
				for (int x = left; x <= right; ++x)
					if (w.can_place(type, x, y)) return w.entities.at(w.spawn_building(type, 1, x, y));
			throw std::runtime_error("Mission region has no valid building site");
		};
		{
			TestServer server; World w; load(w, server, 5);
			w.players[1].res.food = 800;
			pulse(w);
			require(!w.gameover, "Farming needs both the ruin and 800 food");
			w.players[1].res.food = 799;
			capture(w, E::ruins);
			require(!w.gameover && !w.objective_ticks, "Owning the only ruin is not a separate victory");
			w.players[1].res.food = 800;
			pulse(w);
			require(w.gameover && server.winner == 1, "Farming accepts both conditions");
		}
		{
			TestServer server; World w; load(w, server, 6);
			w.players[1].res = Resources(0, 0, 999, 1000);
			pulse(w);
			require(!w.gameover, "Trade still needs gold");
			w.players[1].res = Resources(0, 0, 1000, 999);
			pulse(w);
			require(!w.gameover, "Trade still needs stone");
			w.campaign_briefing = "Old briefing mentions a Wonder";
			const auto slot = (std::filesystem::temp_directory_path() / "deche-trade-campaign.deche").string();
			require(w.save_game(slot), "Save a campaign one stone short");
			World resumed; resumed.s = &server;
			require(resumed.load_game(slot), "Continue restores this mission without re-reading the PC files");
			std::filesystem::remove(slot);
			++resumed.players[1].res.stone;
			pulse(resumed);
			require(resumed.gameover && server.winner == 1, "Trade victory survives Continue independent of briefing text");
		}
		for (unsigned id : {5u, 6u}) {
			TestServer server; World w; load(w, server, id);
			if (id == 5) w.players[2].res.food = 2000;
			else w.players[3].res.gold = 1000;
			pulse(w);
			require(w.gameover && server.winner == (id == 5 ? 2u : 3u), "Rival can win the resource race");
		}
		{
			TestServer server; World w; load(w, server, 8);
			place(w, E::tower, 22,39,58,69).state = EntityState::alive;
			place(w, E::tower, 22,39,58,69).state = EntityState::alive;
			pulse(w);
			require(!w.gameover, "Starting Town Center is outside the River Outpost");
			auto &center = place(w, E::town_center, 21,39,59,65);
			pulse(w);
			require(!w.gameover, "An unfinished Town Center cannot complete the outpost");
			center.state = EntityState::alive;
			pulse(w);
			require(w.gameover && server.winner == 1, "River Outpost checks both building zones");
		}
		for (unsigned id : {10u, 23u, 58u}) {
			TestServer server; World w; load(w, server, id);
			w.players[1].development.age = 4;
			pulse(w);
			require(!w.gameover && !w.wonder_ticks, "Age, preplaced Wonders and skirmish timers are not the objective");
			if (id != 10) {
				auto &enemy = find(w, E::wonder, 2);
				enemy.die();
				w.t.add_building(enemy.type, enemy.x, enemy.y, false); // Free the destroyed footprint as in tick_entities.
				pulse(w);
				require(!w.gameover, "Destroying a Wonder alone does not rebuild it");
			}
			// A replacement on the exact old foundation is legal and belongs to a different player.
			auto &b = id == 23 ? place(w, E::wonder, 68,88,68,88) :
			          id == 58 ? place(w, E::wonder, 107,186,113,195) : place(w, E::wonder, 1,1,118,118);
			pulse(w);
			require(!w.gameover, "Wonder foundations cannot win");
			b.state = EntityState::alive;
			pulse(w);
			require(w.gameover && server.winner == 1, "Completed Wonder at the required site wins");
		}
		{
			TestServer server; World w; load(w, server, 23);
			find(w, E::wonder, 1).die(); pulse(w);
			require(w.gameover && server.winner == 2, "Losing the protected Wonder loses the mission");
		}
		for (unsigned id : {11u, 55u}) {
			TestServer server; World w; load(w, server, id);
			find(w, E::government, 2).die(); pulse(w);
			require(w.gameover && server.winner == 1, "Destroy the designated Government Center, not the entire faction");
		}
		{
			TestServer server; World w; load(w, server, 31);
			for (int i = 0; i < 5; ++i) place(w, E::farm, 1,1,118,118).state = EntityState::alive;
			pulse(w);
			require(!w.gameover, "Land Grab also requires removing the rival farms");
			for (auto &kv : w.entities)
				if (kv.second.type == E::farm && kv.second.playerid == 2) kv.second.die();
			pulse(w);
			require(w.gameover && server.winner == 1, "Land Grab checks both sides' farms");
		}
		{
			TestServer server; World w; load(w, server, 32);
			capture(w, E::ruins);
			place(w, E::tower, 1,1,118,118).state = EntityState::alive;
			pulse(w);
			require(!w.gameover, "One tower is insufficient at the Citadel");
			place(w, E::tower, 1,1,118,118).state = EntityState::alive;
			pulse(w);
			require(w.gameover && server.winner == 1, "Citadel needs the ruin and both towers");
		}
		{
			TestServer server; World w; load(w, server, 9);
			capture(w, E::artifact);
			auto &artifact = find(w, E::artifact, 1);
			require(!w.gameover && !w.objective_ticks, "Capturing the Naval Battle artifact abroad is not enough");
			artifact.x = 18.f; artifact.y = 48.f; artifact.state = EntityState::garrisoned;
			pulse(w);
			require(!w.gameover, "An embarked artifact does not count in the goal zone");
			artifact.state = EntityState::alive;
			pulse(w);
			require(w.gameover && server.winner == 1, "Naval Battle requires the artifact ashore in the home zone");
		}
		{
			TestServer server; World w; load(w, server, 57);
			std::vector<IdPoolRef> artifacts;
			for (const auto &kv : w.entities)
				if (kv.second.type == E::artifact) artifacts.push_back(kv.first);
			require(artifacts.size() == 2 && w.players[2].alive && w.players[3].alive,
			        "Mylae starts with its actual two artifacts and enemy factions");
			for (const auto ref : artifacts) {
				const auto &a = w.entities.at(ref);
				w.add_unit(E::villager, 1, a.x, a.y);
			}
			pulse(w);
			auto &a = w.entities.at(artifacts[0]);
			auto &b = w.entities.at(artifacts[1]);
			require(a.playerid == 1 && b.playerid == 1 && !w.gameover, "Capture both artifacts without winning abroad");
			a.x = 41.f; a.y = 36.f;
			pulse(w);
			require(!w.gameover, "One artifact in both rectangles cannot win Mylae");
			b.x = 42.f; b.y = 36.f;
			pulse(w);
			require(w.gameover && server.winner == 1, "Two distinct artifacts ashore win Mylae");
		}
		{
			TestServer server; World w; load(w, server, 57);
			w.players[2].alive = false;
			pulse(w);
			require(!w.gameover, "Eliminating just one Mylae opponent is insufficient");
			w.players[3].alive = false;
			pulse(w);
			require(w.gameover && server.winner == 1, "Eliminating both Mylae opponents wins without artifacts");
		}
		for (unsigned id : {44u, 62u}) {
			TestServer server; World w; load(w, server, id);
			// In The Caravan the escort starts beside the artifact and captures it on the first pulse.
			if (id == 62) capture(w, E::artifact);
			require(!w.gameover, "Capturing the artifact is not enough without its return");
			auto &artifact = find(w, E::artifact, 1);
			WorldView view(w);
			const int x = id == 44 ? 71 : 30, y = id == 44 ? 5 : 106;
			require(artifact.task_move(x, y) && view.route(artifact, nullptr), "Return zone reachable overland");
			for (int i = 0; i < 300 * DEFAULT_TICKS_PER_SECOND && artifact.state == EntityState::moving; ++i)
				artifact.tick(view);
			pulse(w);
			require(w.gameover && server.winner == 1, "Artifact reaches its designated return zone");
		}
		{
			TestServer server; World w; load(w, server, 63);
			w.players[2].alive = false; pulse(w);
			require(!w.gameover, "Battle of Kadesh still has a surviving opponent");
			w.players[3].alive = false; pulse(w);
			require(w.gameover && server.winner == 1, "Battle of Kadesh checks conquest, not Bronze Age");
		}
	}

	static void check_cpu_economy(MatchMode mode) {
		using E = EntityType;
		TestServer server;
		World w(mode);
		setup(w, server, true);
		w.add_building(E::town_center, 2, 10, 10);
		w.add_building(E::storage_pit, 2, 16, 10);
		for (int x = 10; x < 16; ++x) w.add_unit(E::villager, 2, x, 14);
		w.add_gold(11, 16);
		w.add_stone(13, 16);
		w.add_berries(15, 16);
		auto &cpu = w.players[2];
		auto &dev = cpu.development;
		auto think = [&]() {
			for (unsigned i = 0; i < DEFAULT_TICKS_PER_SECOND; ++i) w.tick_strategy();
		};
		auto assigned = [&](E job) {
			unsigned count = 0;
			for (auto &kv : w.entities)
				if (kv.second.playerid == 2 && kv.second.type == job) ++count;
			return count;
		};
		cpu.res = Resources(0, 0, 0, 0);
		think();
		require(assigned(E::worker_gold) == 1 && assigned(E::worker_stone) == 1,
		        "CPU secures both minerals for its first equipment");
		const unsigned foragers = assigned(E::worker_berries);
		cpu.res = dev.cost(true);
		think();
		require(assigned(E::worker_berries) == foragers + (mode == MatchMode::Offline ? 2u : 0u),
		        "Only offline CPU shifts surplus miners to food during its opening");

		// The optional equipment must not lock an otherwise legal age-up.
		dev.age = 2;
		w.add_building(E::market, 2, 22, 10);
		w.add_building(E::range, 2, 28, 10);
		cpu.res = dev.cost(false);
		think();
		if (mode == MatchMode::Online) {
			require(!dev.seconds, "Keep the online CPU research policy unchanged");
			return;
		}
		require(!dev.equipping && dev.seconds == pc::ages[1].seconds && !cpu.res.food,
		        "Offline CPU can pay for Bronze Age without minerals for gear");
		for (unsigned i = 0; i < pc::ages[1].seconds; ++i) think();
		require(dev.age == 3 && !dev.gear, "Age-up completes without free gear");
	}

	static void check_lion_combat() {
		using E = EntityType;
		for (auto type : {E::villager, E::melee1, E::archer, E::pow}) {
			World w; TestServer server;
			setup(w, server);
			w.add_unit(type, 1, 15, 15);
			w.add_resource(E::lion, 20, 15, 0);
			auto &unit = find(w, type, 1);
			auto &lion = find(w, E::lion, 0);
			// Same inferred order as a tap with one or more units selected.
			NetPkg tap;
			tap.entity_task(unit.ref, lion.ref);
			WorldEvent order(invalid_ref, WorldEventType::entity_task,
			                 std::get<EntityTask>(tap.get_entity_mod().data));
			w.entity_task(order);
			require(unit.target_ref == lion.ref &&
			        (unit.state == EntityState::attack || unit.state == EntityState::attack_follow),
			        "Tapping a live lion orders an attack, not a move");
			for (int i = 0; i < 18 * DEFAULT_TICKS_PER_SECOND && lion.type == E::lion; ++i)
				w.tick_entities();
			require(unit.is_alive() && lion.type == E::dead_lion && lion.target_ref == invalid_ref,
			        "A lion can be killed and stops fighting when it becomes a carcass");
			for (int i = 0; i < 6 * DEFAULT_TICKS_PER_SECOND; ++i) w.tick_entities();
			if (type == E::villager) {
				require(unit.type == E::hunter && unit.cargo.food > 0, "Villagers can still hunt and gather lion meat");
			} else {
				require(unit.state == EntityState::alive && unit.target_ref == invalid_ref &&
				        unit.cargo.food == 0 && lion.stats.hp == lion.stats.maxhp,
				        "Soldiers stop on the kill without harvesting or damaging the carcass");
			}
		}
		World w; TestServer server;
		setup(w, server);
		w.add_unit(E::scout, 1, 15, 15);
		w.add_resource(E::lion, 15.5f, 15, 0);
		auto &scout = find(w, E::scout, 1);
		auto &lion = find(w, E::lion, 0);
		require(lion.task_attack(scout), "Lion can attack an idle scout");
		for (int i = 0; i < 12 * DEFAULT_TICKS_PER_SECOND; ++i) w.tick_entities();
		require(scout.is_alive() && scout.stats.hp < scout.stats.maxhp && lion.type == E::dead_lion,
		        "An idle scout fights back against a lion");
	}

	static void run() {
		check_lion_combat();
		set_english(false);
		require(std::string(tr("CHƠI MỚI")) == "CHƠI MỚI", "Vietnamese remains the default");
		set_english(true);
		require(std::string(tr("CHƠI MỚI")) == "NEW GAME" &&
		        std::string(tr("Chọn dân")) == "Select villagers", "English covers the menu and gameplay");
		char slot_text[64];
		snprintf(slot_text, sizeof slot_text, tr("Ô #%d  ·  %ux%u  ·  %u người"), 3, 72u, 72u, 2u);
		require(std::string(slot_text) == "Slot #3  ·  72x72  ·  2 players", "English save formats preserve all parameters");
		require(std::string(tr("Birth of Rome")) == "Birth of Rome", "Original scenario names are preserved");
		set_ui_language(UiLanguage::Spanish);
		require(std::string(tr("CHƠI MỚI")) == "NUEVA PARTIDA", "Spanish applies immediately");
		set_ui_language(UiLanguage::French);
		require(std::string(tr("CHƠI MỚI")) == "NOUVELLE PARTIE", "French applies immediately");
		set_ui_language(UiLanguage::Portuguese);
		require(std::string(tr("CHƠI MỚI")) == "NOVA PARTIDA", "Portuguese applies immediately");
		require(std::string(tr("Cheat OK: Tiêu diệt Người chơi #")) == "Cheat OK: Defeated player #",
		        "Missing translations fall back to English");
		set_ui_language(UiLanguage::Indonesian);
		require(std::string(tr("CHƠI MỚI")) == "GIM BARU", "Indonesian applies immediately");
		for (const auto lang : {UiLanguage::Vietnamese, UiLanguage::English, UiLanguage::Spanish,
		                        UiLanguage::French, UiLanguage::Portuguese, UiLanguage::Indonesian})
			require(parse_ui_language(ui_language_code(lang)) == lang, "Language settings round-trip");
		require(parse_ui_language("unknown") == UiLanguage::Vietnamese, "Unknown saved language uses Vietnamese");
		set_english(false);
		{
			LocalClient local;
			const auto initial = sp_players[1].color;
			local.send_set_player_color(1, 5);
			local.w.load_sp_players();
			require(local.w.scn.players.at(1).color == 5, "Local match uses selected player color");
			local.send_set_player_color(1, 9);
			require(sp_players[1].color == 0, "Invalid local color resets to automatic");
			sp_players[1].color = initial;
		}
		old_lang.civ_names = {"Shang","Palmyran","Roman"};
		PlayerSetting variant;
		require(variant.cost(EntityType::villager).food == 35, "Shang villager cost");
		variant.civ = 1;
		require(variant.cost(EntityType::villager).food == 75, "Palmyran villager cost");
		variant.civ = 2;
		require(variant.cost(EntityType::barracks).wood == 106, "Roman construction cost");
		old_lang.civ_names.clear();
		check_unit_lines();
		check_starting_ages();
		Resources invalid(-5, 200000, 50, -1);
		invalid.clamp();
		require(invalid.wood == 0 && invalid.food == 99999 && invalid.gold == 50 && invalid.stone == 0, "Resource clamp");
		TestServer server;
		World w;
		setup(w, server);
		w.add_building(EntityType::town_center, 1, 10, 10);
		w.add_building(EntityType::town_center, 2, 35, 35);
		w.add_unit(EntityType::villager, 1, 13, 10);
		Entity &worker = find(w, EntityType::villager, 1);
		worker.stats.hp = 7;
		w.add_gold(13, 10);
		require(worker.task_attack(find(w, EntityType::gold, 0)), "Assign a villager to a gold mine");
		require(worker.stats.hp == 7, "Changing work must not heal a villager");
		Entity &center = find(w, EntityType::town_center, 1);
		WorldEvent train(invalid_ref, WorldEventType::entity_task, EntityTask(center.ref, EntityType::villager));
		int food = w.players[1].res.food;
		w.entity_task(train);
		require(w.players[1].res.food == food - 50, "Host training must pay food");
		require(!w.queue_unit(center, (EntityType)9999), "Reject invalid training type");
		for (unsigned i = 0; i < 20 * DEFAULT_TICKS_PER_SECOND + 2; ++i) w.tick_training();
		require(w.population(1) == 2, "Training queue must produce a villager");
		WorldEvent build(invalid_ref, WorldEventType::entity_task, EntityTask(worker.ref, EntityType::house, 16, 12));
		w.entity_task(build);
		require(w.players[1].res.wood == 170, "House must deduct wood");
		for (unsigned i = 0; i < 3000; ++i) w.tick_entities();
		require(!find(w, EntityType::house, 1).is_constructing(), "Builder must finish a house");
		unsigned cap = 0;
		w.population(1, &cap);
		require(cap == 8, "Finished house increases population capacity");
		w.players[1].res.food = 0;
		require(!w.queue_unit(center, EntityType::villager), "Cannot train with no food");


		// Logistics: 7 villagers and one Barracks infantry are 7.5/8.
		{
			using E = EntityType;
			World slots;
			TestServer slotsServer;
			setup(slots, slotsServer);
			slots.add_building(E::town_center, 1, 10, 10);
			slots.add_building(E::house, 1, 20, 10);
			slots.add_building(E::barracks, 1, 24, 12);
			slots.add_building(E::range, 1, 28, 12);
			for (unsigned i=0; i<7; ++i) slots.add_unit(E::villager, 1, 10+i, 17);
			slots.add_unit(E::melee1, 1, 24, 17);
			auto &owner = slots.players[1];
			owner.development.age = 3;
			owner.res = Resources(3000, 3000, 3000, 3000);
			unsigned room = 0;
			require(slots.population_halves(1, &room)==16 && room==8, "Full capacity before Logistics");
			owner.development.completed.set(Upgrade::logistics);
			require(slots.population_halves(1)==15, "Existing infantry frees half a slot");
			require(population_halves_for(E::archer,true)==2, "Logistics must not discount Archery Range units");
			require(population_halves_for(E::slinger,true)==1, "Rise of Rome DAT class 39 Slingers also cost half");
			auto &range = find(slots,E::range,1);
			require(slots.queue_unit(range,E::archer), "Queue a full-slot unit");
			for (unsigned i=0;i<50*DEFAULT_TICKS_PER_SECOND;++i) slots.tick_training();
			require(slots.population_halves(1)==15 && slots.production(range.ref).queued==1,
					"An Archer must wait when only half a slot is free");
			auto &barracks = find(slots,E::barracks,1);
			require(slots.queue_unit(barracks,E::melee1), "Queue a second Barracks infantry");
			for (unsigned i=0;i<50*DEFAULT_TICKS_PER_SECOND;++i) slots.tick_training();
			require(slots.population_halves(1)==16 && slots.production(barracks.ref).queued==0 &&
			        slots.production(range.ref).queued==1, "Only the half-slot unit can fill the gap");
			slots.add_building(E::house, 1, 20, 23);
			slots.tick_training();
			require(slots.population_halves(1)==18 && slots.production(range.ref).queued==0,
					"A finished house unblocks the ready Archer normally");
		}

		World paths;
		TestServer pathServer;
		setup(paths,pathServer);
		paths.add_unit(EntityType::villager,1,8,10);
		paths.add_building(EntityType::house,1,12,10);
		paths.add_gold(9,10);
		for (int y=6;y<=12;++y) paths.t.set({Terrain::tile_id(TileType::water,0)},{0},15,y,1,1);
		auto &walker=find(paths,EntityType::villager,1);
		walker.task_move(18,10);
		Game animation;
		GameView rendered;
		animation.entity_add(EntityView(walker));
		std::set<unsigned> frames;
		for (int i=0;i<40;++i) {
			animation.tick(1);
			animation.entity_update(EntityView(walker));
			require(rendered.try_read(animation), "Read walk animation");
			frames.insert(unsigned(rendered.get(walker.ref).subimage)%15);
		}
		require(frames.size()==15,"A position packet per tick must not freeze the walking animation");
		for (int i=0;i<750;++i) {
			paths.tick_entities();
			require(WorldView(paths).walkable(int(std::round(walker.x)),int(std::round(walker.y))),"Crossed an obstacle");
		}
		require(walker.x==18 && walker.y==10,"Find a detour around water and buildings");

		for (unsigned y=0;y<paths.t.h;++y)
			paths.t.set({Terrain::tile_id(TileType::water,0)},{0},15,y,1,1);
		paths.add_berries(13,10);
		paths.add_berries(28,10);
		auto *fruit=WorldView(paths).try_get_alive(walker.x,walker.y,EntityType::berries);
		require(fruit && fruit->x==28,"Avoid a closer but unreachable food source across water");

		World harvest;
		TestServer harvestServer;
		setup(harvest,harvestServer);
		harvest.add_building(EntityType::town_center,1,10,10);
		harvest.add_unit(EntityType::villager,1,11,10);
		auto &logger = find(harvest,EntityType::villager,1);
		logger.task_move(22,10);
		for (unsigned i=0; i<5*DEFAULT_TICKS_PER_SECOND; ++i) harvest.tick_entities();
		require(std::abs(logger.x-16.5f)<.01f, "Villager should walk 5.5 tiles in 5 game seconds");
		harvest.add_resource(EntityType::dead_tree1,17,10,0);
		auto &tree = find(harvest,EntityType::dead_tree1,0);
		require(logger.task_attack(tree), "Target felled tree");
		int original = harvest.players[1].res.wood;
		for (unsigned i=0; i<18*DEFAULT_TICKS_PER_SECOND; ++i) harvest.tick_entities();
		require(logger.cargo.wood==9 && harvest.players[1].res.wood==original, "Wood must wait for delivery");
		for (unsigned i=0; i<DEFAULT_TICKS_PER_SECOND; ++i) harvest.tick_entities();
		require(logger.delivering() && logger.cargo.wood==10, "Full load should walk to town");
		for (unsigned i=0; i<6*DEFAULT_TICKS_PER_SECOND; ++i) harvest.tick_entities();
		require(harvest.players[1].res.wood==original+10 && logger.target_ref==tree.ref, "Deliver wood once and return");
		// Compare drop sites at the source, after the complete round trip.
		for (int i=0;i<3*DEFAULT_TICKS_PER_SECOND && logger.state!=EntityState::attack;++i) harvest.tick_entities();
		require(logger.state==EntityState::attack && logger.x>15,"Return to work by the felled tree");
		harvest.add_building(EntityType::storage_pit,1,20,10);
		WorldView deliveries(harvest);
		require(deliveries.drop_site(logger)->type==EntityType::storage_pit, "Prefer nearer drop site");


		// Rise of Rome: every woodwork level improves rate and carry;
		// Siege Craft stacks with Stone Mining instead of replacing it.
		{
			using E = EntityType;
			World economy;
			TestServer ecoServer;
			setup(economy, ecoServer);
			economy.add_building(E::town_center, 1, 11, 10);
			economy.add_unit(E::worker_wood2, 1, 15, 10);
			economy.add_unit(E::worker_stone, 1, 15, 12);
			WorldView wv(economy);
			auto &woodcutter = find(economy,E::worker_wood2,1);
			auto &miner = find(economy,E::worker_stone,1);
			for (auto tech : {Upgrade::wood, Upgrade::artisanship, Upgrade::craftsmanship})
				woodcutter.upgrades.set(tech);
			for (auto tech : {Upgrade::stone, Upgrade::siege_craft})
				miner.upgrades.set(tech);
			woodcutter.gather_tick(E::dead_tree1);
			miner.gather_tick(E::stone);
			require(woodcutter.work_credit == pc::cut_wood + 60u &&
			        miner.work_credit == pc::mine_stone + 60u, "Gather rates stack by PC effect");
			woodcutter.load_cargo(wv,Resources(15,0,0,0),false);
			miner.load_cargo(wv,Resources(0,0,0,15),false);
			require(!woodcutter.delivering() && !miner.delivering(), "Both improved carry thresholds exceed 15");
			woodcutter.load_cargo(wv,Resources(1,0,0,0),false);
			miner.load_cargo(wv,Resources(0,0,0,1),false);
			require(woodcutter.delivering() && miner.delivering(), "Both sets of PC upgrades yield 16 carry");
		}

		// Test the construction orders a player sends from all five pages.
		using ET=EntityType;
		World village;
		TestServer villageServer;
		setup(village,villageServer);
		village.add_building(ET::town_center,1,10,10);
		village.add_building(ET::granary,1,14,10);
		village.add_unit(ET::villager,1,14,12);
		auto &farmer=find(village,ET::villager,1);
		auto &owner=village.players[1];
		owner.res=Resources(5000,5000,5000,5000);
		village.task_build(farmer,invalid_ref,ET::market,20,10);
		require(owner.res.wood==5000,"Age one must not unlock the market");
		owner.development.age=2;
		village.task_build(farmer,invalid_ref,ET::farm,14,15);
		require(owner.res.wood==5000,"A farm needs a market");
		village.task_build(farmer,invalid_ref,ET::market,20,10);
		for (int i=0;i<60*DEFAULT_TICKS_PER_SECOND;++i) village.tick_entities();
		require(find(village,ET::market,1).state==EntityState::alive,"Build the market");
		village.task_build(farmer,invalid_ref,ET::farm,14,15);
		for (int i=0;i<75*DEFAULT_TICKS_PER_SECOND;++i) village.tick_entities();
		require(owner.res.wood==4775 && owner.res.food>=5010 && farmer.type==ET::farmer,
		        "After construction, harvest food and return it to the granary");
		auto &farm=find(village,ET::farm,1);
		require(farm.food_left>0 && farm.food_left<pc::farm_food,"Farm supply must be finite");
		require(!village.can_place(ET::dock,30,30),"Docks need water");
		village.t.set({Terrain::tile_id(TileType::water,0)},{0},31,30,1,1);
		require(village.can_place(ET::dock,30,30),"Build a dock on the coast");
		for (unsigned i=0;i<(unsigned)ET::max;++i) {
			require(entity_info.at(i).type==ET(i),"Entity table ordering");
			if (is_building(ET(i))) require(entity_bld_info.at(i).type==ET(i),"Building table ordering");
			if ((ET(i)>=ET::bird1 && ET(i)<=ET::trade_boat) || is_cheat_unit(ET(i))) {
				Entity unit(invalid_ref,ET(i),1u,0.f,0.f);
				require(unit.img_info().type==ET(i),"Animation table ordering");
			}
		}
		village.add_building(ET::stable,1,24,15);
		auto &stable=find(village,ET::stable,1);
		require(!village.queue_unit(stable,ET::archer),"Cannot train archers at a stable");
		require(village.queue_unit(stable,ET::scout) && !village.queue_unit(stable,ET::cavalry),"Age two stable roster");
		owner.development.age=3;
		require(village.queue_unit(stable,ET::cavalry) && owner.res.gold==4920,"Cavalry costs gold");
		require(village.production(stable.ref).units.back()==ET::cavalry,"Mixed queue portraits");
		auto researchAt=[&](ET site,Upgrade u) {
			EntityTask task(EntityTaskType::upgrade,find(village,site,1).ref,invalid_ref);
			task.info_value=unsigned(u);
			WorldEvent order(invalid_ref,WorldEventType::entity_task,task);
			village.entity_task(order);
		};
		int startFood=owner.res.food;
		researchAt(ET::market,Upgrade::tower);
		require(!owner.development.seconds,"Tower requires the granary");
		researchAt(ET::granary,Upgrade::tower);
		researchAt(ET::granary,Upgrade::tower);
		require(owner.res.food==startFood-50 && owner.development.seconds==10,"Charge research once");
		for (int i=0;i<10*DEFAULT_TICKS_PER_SECOND;++i) village.tick_strategy();
		require(owner.development.permits(ET::tower) && !owner.development.permits(ET::wall),"Separate tower and wall unlocks");
		researchAt(ET::market,Upgrade::plow);
		require(!owner.development.seconds,"Plow requires domestication");
		village.add_building(ET::tower,1,24,24);
		village.add_unit(ET::melee1,2,28,24);
		village.tick_entities();
		require(find(village,ET::melee1,2).stats.hp==pc::melee1.hp-pc::tower.attack,"Tower protects the base");

		World tech;
		TestServer techServer;
		setup(tech, techServer);
		tech.add_building(EntityType::town_center, 1, 12, 12);
		tech.add_unit(EntityType::melee1, 1, 14, 12);
		auto &stock = tech.players[1].res;
		stock.food=600;
		auto &soldier = find(tech, EntityType::melee1, 1);
		auto &town = find(tech, EntityType::town_center, 1);
		require(!tech.research(1, true), "Equipment requires age two");
		WorldEvent advance(invalid_ref, WorldEventType::entity_task, EntityTask(EntityTaskType::advance, town.ref, invalid_ref));
		tech.entity_task(advance);
		require(!tech.development(1).seconds, "Advancing to age two requires two qualifying buildings");
		tech.add_building(EntityType::barracks, 1, 18, 12);
		tech.add_building(EntityType::granary, 1, 22, 12);
		tech.entity_task(advance);
		tech.entity_task(advance);
		require(stock.food == 100 && stock.wood == 200 && tech.development(1).seconds==120, "Repeated orders pay only once");
		auto complete = [&]() {
			unsigned seconds = tech.development(1).seconds;
			require(seconds > 0, "Research must take time");
			for (unsigned i = 0; i < seconds * DEFAULT_TICKS_PER_SECOND; ++i) tech.tick_strategy();
		};
		complete();
		require(tech.development(1).age == 2 && !tech.research(1, true), "Equipment requires minerals");
		WorldView view(tech);
		for (int i = 0; i < 4; ++i) view.collect(1, Resources(0,1,0,0));
		require(stock.food == 104, "No free gathering bonus from age alone");
		stock = Resources(1000,1800,1000,1000);
		soldier.stats.hp = 17;
		require(tech.research(1,true), "Start gear");
		complete();
		require(soldier.stats.attack == 4 && soldier.stats.hp == 22 && soldier.stats.maxhp == 45, "Upgrade existing wounded unit without full heal");
		tech.spawn_unit(EntityType::melee1,1,16,14);
		for (auto &kv : tech.entities) if (kv.second.type == EntityType::melee1)
			require(kv.second.stats.attack == 4, "New recruits get gear too");
		require(!tech.research(1,true), "Gear level is capped by age");
		require(!tech.research(1,false), "Advancing to age three requires two age-two buildings");
		tech.add_building(EntityType::market, 1, 26, 12);
		tech.add_building(EntityType::range, 1, 30, 12);
		require(tech.research(1,false) && tech.development(1).seconds==140, "PC Bronze age duration");
		complete();
		require(!tech.research(1,false), "Advancing to age four requires two age-three buildings");
		tech.add_building(EntityType::temple, 1, 26, 18);
		tech.add_building(EntityType::siege, 1, 30, 18);
		require(tech.research(1,false) && tech.development(1).seconds==160, "PC Iron age duration");
		complete();
		require(stock.food==0 && stock.gold==165,"PC Bronze and Iron age costs");
		require(tech.development(1).age == 4 && !tech.research(1,false), "Age limit");

		// Hunting deer & elephants, camel counter, priest heal & conversion, and transport boarding/unloading.
		World hunt;
		TestServer huntServer;
		setup(hunt, huntServer);
		hunt.add_building(ET::town_center, 1, 10, 10);
		hunt.add_unit(ET::villager, 1, 12, 10);
		hunt.add_resource(ET::gazelle, 15, 10, 0);
		auto &hunter = find(hunt, ET::villager, 1);
		auto &deer = find(hunt, ET::gazelle, 0);
		require(hunter.task_attack(deer) && hunter.type == ET::hunter, "Villager becomes a hunter");
		for (int i = 0; i < 5 * DEFAULT_TICKS_PER_SECOND; ++i) hunt.tick_entities();
		require(find(hunt, ET::dead_gazelle, 0).is_alive(), "Hunter kills live gazelle into carcass");
		int before_hunt = hunt.players[1].res.food;
		for (int i = 0; i < 25 * DEFAULT_TICKS_PER_SECOND; ++i) hunt.tick_entities();
		require(hunt.players[1].res.food >= before_hunt + 10, "Hunter delivers meat from carcass");

		check_carcass_contact();
		World edge; TestServer edgeServer;
		setup(edge,edgeServer);
		edge.add_building(ET::town_center,1,10,10);
		edge.add_unit(ET::villager,1,14,10);
		edge.add_resource(ET::dead_gazelle,15.257f,10,0);
		edge.add_resource(ET::dead_gazelle,35,10,0);
		edge.update_fog();
		auto &edgeWorker = find(edge,ET::villager,1);
		edgeWorker.civ_tag = "Sumerian";
		edgeWorker.stats.maxhp=40; edgeWorker.stats.hp=37;
		auto *prey=WorldView(edge).nearest_prey(14,10,1,32);
		require(prey && prey->x<16 && edgeWorker.task_attack(*prey), "Choose visible nearby prey");
		require(edgeWorker.state==EntityState::attack_follow, "Approach a carcass between cells before working");
		require(edgeWorker.stats.maxhp==40 && edgeWorker.stats.hp==37, "Worker job change preserves current and max HP");
		for (int i=0;i<32*DEFAULT_TICKS_PER_SECOND;++i) edge.tick_entities();
		require(edge.players[1].res.food>=10, "Collect meat between cells and deliver it");
		hunt.add_resource(ET::elephant, 22, 10, 0);
		auto &jumbo = find(hunt, ET::elephant, 0);
		hunter.stats.hp = 25;
		require(hunter.task_attack(jumbo), "Hunter targets live elephant");
		for (int i = 0; i < 16 * DEFAULT_TICKS_PER_SECOND && hunter.stats.hp == 25; ++i) hunt.tick_entities();
		require(jumbo.target_ref == hunter.ref && hunter.stats.hp < 25, "Wounded elephant fights back");

		// Transport boat boarding & coastal unloading.
		World navy;
		TestServer navyServer;
		setup(navy, navyServer);
		for (unsigned x = 15; x < navy.t.w; ++x)
			for (unsigned y = 0; y < navy.t.h; ++y)
				navy.t.set({Terrain::tile_id(TileType::water, 0)}, {0}, x, y, 1, 1);
		for (unsigned x = 22; x < 30; ++x)
			for (unsigned y = 10; y < 18; ++y)
				navy.t.set({Terrain::tile_id(TileType::grass, 0)}, {0}, x, y, 1, 1);
		navy.add_building(ET::town_center, 1, 6, 10);
		navy.add_building(ET::dock, 1, 14, 8);
		navy.add_unit(ET::melee1, 1, 12, 16);
		navy.add_unit(ET::transport_boat, 1, 15, 16);
		auto &passenger = find(navy, ET::melee1, 1);
		auto &ship = find(navy, ET::transport_boat, 1);
		require(passenger.task_attack(ship), "Soldier targets transport ship to board");
		for (int i = 0; i < 10 * DEFAULT_TICKS_PER_SECOND && !passenger.is_garrisoned(); ++i) navy.tick_entities();
		require(passenger.is_garrisoned() && ship.passengers.size() == 1, "Soldier boards transport ship");
		WorldEvent sail(invalid_ref, WorldEventType::entity_task, EntityTask(ship.ref, 25u, 14u));
		navy.entity_task(sail);
		for (int i = 0; i < 15 * DEFAULT_TICKS_PER_SECOND && passenger.is_garrisoned(); ++i) navy.tick_entities();
		require(!passenger.is_garrisoned() && passenger.x >= 20.f, "Transport ship unloads passenger onto distant island");

		const auto relic_id = navy.add_objective(ET::artifact, 1, 23.f, 14.f);
		const auto ruin_id = navy.add_objective(ET::ruins, 1, 23.f, 13.f);
		const auto enemy_id = navy.add_objective(ET::artifact, 2, 23.f, 15.f);
		auto &relic = navy.entities.at(relic_id);
		require(!navy.entities.at(ruin_id).can_board(ship) && !navy.entities.at(enemy_id).can_board(ship),
		        "Only an owned movable artifact can board; ruins and enemy artifacts cannot");
		WorldView sea(navy);
		require(!relic.hit(sea, passenger) && relic.is_alive(), "Artifacts cannot be destroyed by attacks");
		auto order_board = [&] {
			WorldEvent board(invalid_ref, WorldEventType::entity_task, EntityTask(EntityTaskType::infer, relic_id, ship.ref));
			navy.entity_task(board);
			for (int i = 0; i < 18 * DEFAULT_TICKS_PER_SECOND && !relic.is_garrisoned(); ++i) navy.tick_entities();
			require(relic.is_garrisoned() && relic.boarded_in == ship.ref &&
			        std::count(ship.passengers.begin(), ship.passengers.end(), relic_id) == 1,
			        "Artifact boards using the normal command and occupies one seat");
		};
		order_board();
		navy.add_unit(ET::villager, 2, relic.x, relic.y);
		navy.update_objectives();
		require(relic.playerid == 1, "Passengers cannot be recaptured at their former tile");
		const auto afloat = (std::filesystem::temp_directory_path() / "deche-artifact-afloat.deche").string();
		require(navy.save_game(afloat), "Save an embarked artifact");
		World reloaded; TestServer reloadServer; reloaded.s = &reloadServer;
		require(reloaded.load_game(afloat), "Load an embarked artifact using the existing save format");
		std::filesystem::remove(afloat);
		const auto &loaded_ship = find(reloaded, ET::transport_boat, 1);
		const auto &loaded_relic = find(reloaded, ET::artifact, 1);
		require(loaded_relic.is_garrisoned() && loaded_relic.boarded_in == loaded_ship.ref &&
		        std::count(loaded_ship.passengers.begin(), loaded_ship.passengers.end(), loaded_relic.ref) == 1,
		        "Save preserves both remapped ship and artifact references");
		WorldEvent return_home(invalid_ref, WorldEventType::entity_task, EntityTask(ship.ref, 14u, 16u));
		navy.entity_task(return_home);
		for (int i = 0; i < 24 * DEFAULT_TICKS_PER_SECOND && relic.is_garrisoned(); ++i) navy.tick_entities();
		require(!relic.is_garrisoned() && relic.boarded_in == invalid_ref && relic.x <= 14.f &&
		        sea.walkable(int(relic.x), int(relic.y)) && ship.passengers.empty(),
		        "Unload the same owned artifact onto the destination shore");
		order_board();
		WorldEvent to_island(invalid_ref, WorldEventType::entity_task, EntityTask(ship.ref, 20u, 14u));
		navy.entity_task(to_island);
		for (int i = 0; i < 24 * DEFAULT_TICKS_PER_SECOND && ship.state == EntityState::moving; ++i) navy.tick_entities();
		require(relic.is_garrisoned() && ship.x >= 19.f, "Artifact sails into deep water before sinking");
		require(passenger.x >= 20.f, "Ordinary soldier is still unloaded on the island");
		ship.stats.hp = 0;
		navy.tick_entities();
		require(relic.is_alive() && !relic.is_garrisoned() && relic.playerid == 1 && relic.x == 22.f &&
		        sea.walkable(int(relic.x), int(relic.y)) && ship.passengers.empty(),
		        "Sinking preserves an artifact and returns it to the nearest shore");

		// A boat must finish a round trip, not just accept a target.
		navy.add_resource(ET::fish,20,7,0);
		navy.add_unit(ET::fishing_boat,1,17,7);
		auto food_before=navy.players[1].res.food;
		require(find(navy,ET::fishing_boat,1).task_attack(find(navy,ET::fish,0)), "Fish order");
		for (int i=0;i<90*DEFAULT_TICKS_PER_SECOND && navy.players[1].res.food==food_before;++i) navy.tick_entities();
		require(navy.players[1].res.food>food_before,"Fishing boat returns food to a coastal dock");
		navy.players[2].init.team=navy.players[1].init.team;
		navy.add_building(ET::dock,2,22,13);
		navy.add_unit(ET::trade_boat,1,17,8);
		auto gold_before=navy.players[1].res.gold;
		require(find(navy,ET::trade_boat,1).task_attack(find(navy,ET::dock,1)), "Trade order");
		for (int i=0;i<60*DEFAULT_TICKS_PER_SECOND && navy.players[1].res.gold==gold_before;++i) navy.tick_entities();
		require(navy.players[1].res.gold>=gold_before+24,"Trade boat earns gold between allied docks");

		// Camel bonus, priest heal & gradual conversion, and catapult splash.
		World combat;
		TestServer combatServer;
		setup(combat, combatServer);
		combat.add_unit(ET::camel, 1, 10, 10);
		combat.add_unit(ET::cavalry, 2, 10.5f, 10);
		auto &camel = find(combat, ET::camel, 1);
		auto &cav = find(combat, ET::cavalry, 2);
		require(camel.task_attack(cav), "Camel attacks cavalry");
		combat.tick_entities();
		require(cav.stats.hp == pc::cavalry.hp - (pc::camel.attack + 6), "Camel deals bonus damage vs cavalry");

		combat.add_unit(ET::priest, 1, 20, 10);
		combat.add_unit(ET::melee1, 1, 21, 10);
		auto &priest = find(combat, ET::priest, 1);
		auto &wounded = find(combat, ET::melee1, 1);
		wounded.stats.hp = 10;
		require(priest.task_attack(wounded), "Priest targets wounded friendly unit");
		combat.tick_entities();
		require(wounded.stats.hp > 10, "Priest heals friendly unit");

		combat.add_unit(ET::catapult, 1, 30, 10);
		combat.add_unit(ET::archer, 2, 35, 10);
		combat.add_unit(ET::archer, 2, 36, 10);
		auto &cata = find(combat, ET::catapult, 1);
		auto &a1 = find(combat, ET::archer, 2);
		require(cata.task_attack(a1), "Catapult fires at archer");
		combat.tick_entities();
		unsigned damaged_archers = 0;
		for (auto &kv : combat.entities)
			if (kv.second.playerid == 2 && kv.second.type == ET::archer && (!kv.second.is_alive() || kv.second.stats.hp < pc::archer.hp))
				++damaged_archers;
		require(damaged_archers == 2, "Catapult deals splash damage to nearby enemies");

		{
			TestServer ts;
			World w;
			setup(w,ts);
			w.add_unit(ET::villager,1,11,10);
			w.add_resource(ET::crocodile,14,10,0);
			auto &hunter=find(w,ET::villager,1);
			auto &animal=find(w,ET::crocodile,0);
			require(hunter.task_attack(animal) && hunter.type==ET::hunter,"Target crocodile");
			for (int i=0;i<9*DEFAULT_TICKS_PER_SECOND;++i) w.tick_entities();
			require(find(w,ET::dead_crocodile,0).is_alive(),"Crocodile yields food");
		}
		{
			std::set<std::pair<int,int>> starts;
			TestServer ts;
			for (unsigned seed=41;seed<47;++seed) {
				World w;
				w.s=&ts;
				w.map_mode=1; w.random_map=0;
				w.scn.seed=seed;
				w.scn.width=w.scn.height=120;
				w.scn.explored=true;
				for (unsigned pid=1;pid<=8;++pid) w.scn.players.emplace_back("P",0,(pid%3)+1,Resources());
				w.create_terrain();
				for (int y=20;y<120;y+=40) for (int x=20;x<120;x+=40)
					if (x!=60 || y!=60) require(w.pc_tiles[y*120+x]!=1 && w.pc_tiles[y*120+x]!=22, "Eight island centers before placement");
				w.create_players();
				w.create_entities();
				auto &base=find(w,ET::town_center,1);
				starts.emplace(int(base.x)/40,int(base.y)/40);
				require(w.player_fog[1][0]==1 && WorldView(w).is_allied(1,4) && !WorldView(w).is_allied(1,2), "Known terrain with fog and custom alliances");
				w.scn.fog_of_war=false;
				w.update_fog();
				require(w.player_fog[1][0]==2,"Full map without fog");
			}
			require(starts.size()==6,"New random seeds rotate starting sectors");
		}
		// Synthetic saves frozen under older serializers. The two v4 layouts
		// have identical magic/version, but different headers and entity IDs.
		const auto fixtures = std::filesystem::path(__FILE__).parent_path() / "fixtures";
		for (const char *name : {"v3.deche", "v80.deche", "v92.deche"}) {
			const auto file = (fixtures / name).string();
			auto meta = World::peek_save(file);
			require(meta.exists && meta.player_count == 2 && meta.width == 72 && meta.height == 72 &&
			        meta.map_mode == 1, "Continue lists the legacy offline slot");
			World w, online(MatchMode::Online);
			TestServer host;
			w.s = &host;
			require(!World::peek_save(file, MatchMode::Online).exists && !online.load_game(file),
			        "Offline legacy slots stay out of online rooms");
			require(w.load_game(file) && w.players.size()==3 && w.player_fog.size()==3 &&
			        w.t.w==72 && w.t.h==72, "Restore legacy terrain and players");
			for (auto type : {ET::fish, ET::berries, ET::gold})
				require(find(w,type,0).is_alive(), "Restore original resource types");
			if (std::string(name) == "v3.deche") {
				require(w.scn.seed==2 && w.entities.size()==9 && find(w,ET::stone,0).x==20 &&
				        find(w,ET::desert_tree1,0).x==24 && find(w,ET::artifact,0).x==26,
				        "v3 resources must not turn into animals or carcasses");
			} else {
				require(w.scn.seed==127 && w.entities.size()==10 && w.players[1].res.gold==777 &&
				        w.players[1].res.wood==321 && w.strategy_ticks==1793 && w.map_index==18 &&
				        w.random_map==1 && w.campaign_briefing=="Neutral serializer fixture",
				        "Both v4 layouts restore the same progress and resources");
				require(find(w,ET::lion,0).x==27 && find(w,ET::crocodile,0).x==28 &&
				        find(w,ET::big_momma,1).x==32 && find(w,ET::photon_man,1).x==33,
				        "Both v4 layouts preserve the original unit IDs");
			}
		}
		// Work only in a fresh sandbox; never touch existing Documents slots.
		{
			namespace fs = std::filesystem;
			using bb::ImportedSave;
			using bb::SaveResult;
			using bb::SaveTarget;
			const auto original = fs::current_path();
			const auto fixture_dir = fs::absolute(fixtures);
			auto tmp = (fs::temp_directory_path() / "deche-slots-XXXXXX").string();
			require(bb::documents().empty() && ::mkdtemp(tmp.data()), "Create private save test directory");
			struct Cleanup {
				fs::path original, tmp;
				~Cleanup() { fs::current_path(original); fs::remove_all(tmp); }
			} cleanup{original, tmp};
			fs::current_path(tmp);
			auto contents = [](const fs::path &file) {
				std::ifstream in(file, std::ios::binary);
				return std::string(std::istreambuf_iterator<char>(in), {});
			};
			auto write = [](const fs::path &file, const std::string &data) {
				std::ofstream out(file, std::ios::binary);
				out.write(data.data(), data.size());
				require(bool(out), "Prepare test file");
			};
			// Exercise the actual Continue reader. The bounded journal is separate
			// from raw stdout, and survives a fresh launch after a failed read.
			{
				namespace diag = bb::diag;
				const char *report = "DeChe-diagnostics.txt";
				const std::string private_text = "PrivatePlayer private-chat 192.0.2.23 " + tmp;
				write("log.txt", private_text);
				write(".deche-history-v1", private_text);
				write("private-slot.deche", private_text);
				diag::open(tmp, tmp);
				diag::begin(false, 12);
				TestServer server;
				World broken;
				broken.s = &server;
				broken.load_path = tmp + "/private-slot.deche";
				bool failed = false;
				try { broken.startup(nullptr); } catch (const std::runtime_error &) { failed = true; }
				require(failed && !fs::exists(report), "A failed Continue does not auto-export");
				diag::open(tmp, tmp);
				diag::begin(false, 3);
				World resumed;
				resumed.s = &server;
				resumed.load_path = (fixture_dir/"v92.deche").string();
				resumed.startup(nullptr);
				diag::record(diag::first_camera);
				diag::record(diag::first_camera);
				diag::begin(true, 0);
				diag::record(diag::save_failed, 9);
				require(diag::export_log(), "Export after a restart");
				const auto log = contents(report);
				size_t pos = 0;
				for (auto token : {"platform=", "Z build=", "mode=offline slot=12 event=load_requested",
				                   "event=read_start", "event=read_failed", "event=app_start",
				                   "mode=offline slot=3 event=load_requested", "event=read_ok",
				                   "event=first_hud", "event=first_camera", "mode=online slot=9 event=save_failed"}) {
					pos = log.find(token, pos);
					require(pos != std::string::npos, "Ordered offline/online milestones survive restart");
					pos += std::strlen(token);
				}
				require(log.find("first_camera") == log.rfind("first_camera") && contents("log.txt") == private_text,
				        "Deduplicate camera activity and do not touch stdout");
				for (std::string hidden : {tmp, std::string("PrivatePlayer"), std::string("private-chat"),
				                           std::string("192.0.2.23"), std::string(".deche"), std::string("DCH1"),
				                           std::string("Neutral serializer fixture")})
					require(log.find(hidden) == std::string::npos, "Only fixed fields are exported");
				for (size_t i = 0; i < diag::capacity + 10; ++i) diag::record(diag::save_ok, 1);
				require(contents(report) == log, "Export is a snapshot, not a live file");
				diag::open(tmp, tmp);
				require(diag::export_log(), "Export bounded recent history after restart");
				const auto recent_log = contents(report);
				require(std::count(recent_log.begin(), recent_log.end(), '\n') == diag::capacity + 1 &&
				        recent_log.find("read_failed") == std::string::npos &&
				        fs::file_size(".deche-history-v1") <= diag::capacity * 16,
				        "Only the newest bounded records are retained");
				diag::open(tmp, tmp + "/missing");
				require(!diag::export_log() && contents(report) == recent_log, "Export failure is recoverable");
				diag::open({}, {});
			}
			const auto old = contents(fixture_dir/"v80.deche"), recent = contents(fixture_dir/"v92.deche");
			write("old.deche", old);
			write("recent.DECHE", recent);
			auto v80 = ImportedSave::read("old.deche"), v92 = ImportedSave::read("recent.DECHE");
			require(v80.result == SaveResult::ready && v92.result == SaveResult::ready &&
			        ImportedSave::read((fixture_dir/"v3.deche").string()).result == SaveResult::ready,
			        "Import fully validates both offline v4 layouts and legacy v3");
			require(!bb::has_save_game() && ImportedSave{}.install(SaveTarget(1)) == SaveResult::invalid,
			        "Picking or cancelling does not install a save");
			for (auto data : {recent.substr(0, 512), recent.substr(0, recent.size()-1), recent + "extra"}) {
				write("broken.deche", data);
				auto broken = ImportedSave::read("broken.deche");
				require(broken.result == SaveResult::invalid && broken.install(SaveTarget(1)) == SaveResult::invalid,
				        "Valid header alone cannot import a damaged file");
			}
			write("large.deche", "");
			fs::resize_file("large.deche", ImportedSave::max_size+1);
			require(ImportedSave::read("large.deche").result == SaveResult::too_large &&
			        ImportedSave::read("other.zip").result == SaveResult::invalid && !bb::has_save_game(),
			        "Import rejects oversized and non-save files before writing a slot");
			TestServer server;
			World sample;
			setup(sample, server);
			auto validate = [&] {
				require(sample.save_game("sample.deche"), "Write synthetic import fixture");
				return ImportedSave::read("sample.deche").result;
			};
			require(validate() == SaveResult::ready, "Import a fresh offline match");
			sample.scn.age = -1;
			require(validate() == SaveResult::invalid, "Reject invalid starting age");
			sample.scn.age = 1;
			sample.players[1].development.age = 5;
			require(validate() == SaveResult::invalid, "Reject invalid player age");
			sample.players[1].development.age = 1;
			sample.t.players = 0;
			require(validate() == SaveResult::invalid, "Reject inconsistent terrain player count");
			sample.t.players = unsigned(sample.scn.players.size());
			sample.players.pop_back();
			require(validate() == SaveResult::invalid, "Reject inconsistent saved player count");
			World online(MatchMode::Online);
			setup(online, server);
			const auto network = bb::online_save_game_path(1);
			require(online.save_game(network) && ImportedSave::read(network).result == SaveResult::online,
			        "Online match files cannot be imported as offline");
			const auto net_bytes = contents(network);
			write("savegame_1.deche", net_bytes);
			require(v80.install(SaveTarget(1), true)==SaveResult::online &&
			        SaveTarget(1).remove(true)==SaveResult::online && contents("savegame_1.deche")==net_bytes,
			        "A misplaced online file is neither overwritten nor deleted");
			fs::remove("savegame_1.deche");
			const SaveTarget empty(1);
			for (int i=1; i<=bb::max_save_slots; ++i)
				require(v80.install(SaveTarget(i)) == SaveResult::imported && contents(bb::save_game_path(i)) == old,
				        "Install only into a selected empty slot");
			require(v92.install(empty)==SaveResult::changed && v92.install(SaveTarget(0),true)==SaveResult::changed &&
			        v92.install(SaveTarget(13),true)==SaveResult::changed, "No stale or invalid slot overwrite");
			SaveTarget last(12);
			require(v92.install(last)==SaveResult::confirm && contents(bb::save_game_path(12))==old,
			        "All twelve slots occupied: no silent overwrite");
			require(v92.install(last,true)==SaveResult::imported && contents(bb::save_game_path(12))==recent &&
			        contents(bb::save_game_path(11))==old && last.remove(true)==SaveResult::changed,
			        "Explicit overwrite is atomic and stale confirmations are ignored");
			auto same = ImportedSave::read(bb::save_game_path(12));
			require(same.install(SaveTarget(12),true)==SaveResult::same_file, "Never replace the chosen source");
			const SaveTarget fresh(12);
			require(fresh.remove(false)==SaveResult::confirm && bb::has_save_game(12) &&
			        fresh.remove(true)==SaveResult::deleted && !bb::has_save_game(12),
			        "Deleting a slot requires a separate confirmation");
			write("savegame-12.deche", old);
			require(v92.install(SaveTarget(12))==SaveResult::confirm && contents("savegame-12.deche")==old &&
			        contents(network)==net_bytes && contents("old.deche")==old && contents("recent.DECHE")==recent,
			        "Legacy occupied slots, source files and online saves remain intact");
		}
		// Fog of war, 10 PC random maps, and binary Save/Load round-trip.
		World fow;
		TestServer fowServer;
		setup(fow, fowServer);
		fow.scn.width = fow.scn.height = 72;
		fow.map_mode = 1;
		for (unsigned s = 0; s < unsigned(pc_random_map_count); ++s) {
			fow.random_map = s;
			fow.scn.seed = 100 + s;
			fow.create_terrain();
			fow.create_players();
			fow.create_entities();
			require(find(fow, ET::town_center, 1).is_alive() && fow.population(1) == 3, "PC random map base and villagers");
		}
		auto &tc1 = find(fow, ET::town_center, 1);
		require(fow.player_fog[1][size_t(tc1.y) * fow.t.w + size_t(tc1.x)] == 2, "Fog reveals player base");
		bool has_unexplored = false;
		for (uint8_t v : fow.player_fog[1]) if (v == 0) { has_unexplored = true; break; }
		require(has_unexplored, "Fog keeps distant map unexplored");

		std::string save_file = (std::filesystem::temp_directory_path() / "deche-test-save.deche").string();
		fow.players[1].res.gold = 777;
		fow.cheat_steroids = true;
		fow.nofog_mask = 1u << 1;
		require(fow.save_game(save_file), "Save game to disk");
		World network(MatchMode::Online);
		require(!network.load_game(save_file) && !World::peek_save(save_file, MatchMode::Online).exists,
		        "Online servers never import offline saves");
		require(!network.save_game(save_file), "Online cannot overwrite an existing offline save");
		for (int slot = 1; slot <= bb::max_save_slots; ++slot) {
			auto online_path = bb::online_save_game_path(slot);
			require(!online_path.empty() && online_path != bb::save_game_path(slot) &&
			        online_path != bb::save_game_path(slot, true), "Online and offline slots use distinct files");
		}
		World loaded;
		TestServer loadedServer;
		loaded.s = &loadedServer;
		require(loaded.load_game(save_file), "Load saved game from disk");
		require(loaded.cheat_steroids && loaded.nofog_mask == (1u << 1), "Retain offline options on resume");
		// A slot with an intact header but incomplete body must not silently
		// start a new map or overwrite the player's only copy.
		std::filesystem::resize_file(save_file, 512);
		require(World::peek_save(save_file).exists, "Damaged slot still has a valid header");
		World interrupted;
		interrupted.s = &loadedServer;
		interrupted.load_path = save_file;
		bool rejected = false;
		try { interrupted.startup(nullptr); }
		catch (const std::runtime_error &) { rejected = true; }
		require(rejected && !interrupted.running && std::filesystem::file_size(save_file)==512,
		        "Unfinished offline save is preserved and cannot fall back to a new match");
		std::filesystem::remove(save_file);
		require(loaded.players[1].res.gold == 777 && loaded.entities.size() == fow.entities.size() &&
		        loaded.t.w == fow.t.w && loaded.player_fog[1] == fow.player_fog[1],
		        "Loaded game preserves resources, entities, terrain and fog");
		loaded.tick();

		// Unit upgrades, civ tech locks, gate passability, trade boat, slinger bonus, and Writing.
		require(!civ_allows_upgrade("Palmyran", Upgrade::logistics) &&
		        !civ_allows_upgrade("Assyrian", Upgrade::engineering) &&
		        !civ_allows_upgrade("Macedonian", Upgrade::siege_craft) &&
		         civ_allows_upgrade("Roman", Upgrade::logistics),
		        "Honor the explicitly disabled Rise of Rome technologies");
		require(!civ_allows_unit("Persian", ET::wall) && !civ_allows_upgrade("Persian", Upgrade::wall), "Persian cannot build or research walls");
		require(civ_allows_unit("Egyptian", ET::chariot) && !civ_allows_unit("Greek", ET::chariot), "Egyptian allows Chariots while Greek does not");
		World upg;
		TestServer upgServer;
		setup(upg, upgServer);
		upg.scn.players[1].team = 1;
		upg.scn.players[2].team = 2;
		upg.create_terrain();
		upg.create_players();
		upg.add_building(ET::town_center, 1, 12, 12);
		upg.add_building(ET::barracks, 1, 16, 12);
		upg.add_building(ET::storage_pit, 1, 16, 16);
		upg.add_building(ET::gate, 1, 20, 12);
		upg.add_unit(ET::melee1, 1, 18, 12);
		upg.add_unit(ET::melee1, 2, 22, 12);
		upg.add_unit(ET::slinger, 1, 18, 16);
		upg.add_unit(ET::archer, 2, 20, 16);
		auto &u1 = find(upg, ET::melee1, 1);
		auto &e2 = find(upg, ET::melee1, 2);
		TechMask tm; tm.set(Upgrade::axeman); tm.set(Upgrade::inf_armor1); tm.set(Upgrade::tool_working);
		u1.apply_upgrades(tm);
		require(u1.stats.maxhp == 50 && u1.stats.attack == 7 && u1.melee_armor() == 2, "Axeman + Tool Working + Infantry Armor");
		WorldView uwv(upg);
		require(e2.hit(uwv, find(upg, ET::slinger, 1)), "Slinger hits enemy");
		auto &arc2 = find(upg, ET::archer, 2);
		unsigned arc_before = arc2.stats.hp;
		arc2.hit(uwv, find(upg, ET::slinger, 1));
		require(arc2.stats.hp == arc_before - (pc::slinger.attack + 2), "Slinger deals +2 bonus vs archer");
		require(uwv.walkable(20, 12, false, 1) && !uwv.walkable(20, 12, false, 2), "Gate passes friendly units and blocks enemies");

		// Wave 3B: collision separation, stances, wonder/artifact victories, diplomacy/tribute, and v3 save/load.
		World w3;
		TestServer w3Server;
		setup(w3, w3Server);
		w3.scn.players[1].team = 1;
		w3.scn.players[2].team = 2;
		w3.create_terrain();
		w3.create_players();
		w3.add_unit(ET::villager, 1, 15.0f, 15.0f);
		w3.add_unit(ET::villager, 1, 15.0f, 15.05f);
		w3.separate_units();
		std::vector<Entity *> v3;
		for (auto &kv : w3.entities) if (kv.second.playerid == 1 && kv.second.type == ET::villager) v3.push_back(&kv.second);
		require(v3.size() == 2 && std::hypot(v3[0]->x - v3[1]->x, v3[0]->y - v3[1]->y) > 0.10f, "Separate stacked units");

		w3.add_unit(ET::melee1, 1, 25.0f, 25.0f);
		w3.add_unit(ET::archer, 2, 29.0f, 25.0f);
		auto &sg = find(w3, ET::melee1, 1);
		sg.stance = UnitStance::stand_ground;
		sg.anchor_x = 25.0f; sg.anchor_y = 25.0f;
		sg.task_attack(find(w3, ET::archer, 2));
		w3.tick_entities();
		require(sg.x == 25.0f && sg.y == 25.0f, "Stand ground melee unit does not chase");

		w3.add_building(ET::wonder, 1, 10, 10);
		w3.update_objectives();
		require(w3.wonder_team == 1 && w3.wonder_ticks == 200 && !w3.gameover, "Completed Wonder starts 200s countdown");
		w3.wonder_ticks = 1;
		w3.update_objectives();
		require(w3.gameover && w3Server.winner == 1, "Wonder countdown ends in victory");

		World objw;
		TestServer objServer;
		setup(objw, objServer);
		objw.scn.players[1].team = 1;
		objw.scn.players[2].team = 2;
		objw.create_terrain();
		objw.create_players();
		objw.add_objective(ET::artifact, 0, 18.0f, 18.0f);
		objw.add_unit(ET::melee1, 1, 18.5f, 18.0f);
		objw.update_objectives();
		require(objw.objective_team == 1 && objw.objective_ticks == 200, "Captured artifact starts 200s countdown");
		objw.campaign_briefing = "Destroy all enemies";
		std::string s3 = (std::filesystem::temp_directory_path() / "deche-test-v3.deche").string();
		require(objw.save_game(s3), "Save v3 state");
		World objLoad; TestServer objLoadServer; objLoad.s = &objLoadServer;
		require(objLoad.load_game(s3) && objLoad.objective_team == 1 && objLoad.objective_ticks == 200 &&
		        objLoad.campaign_briefing == "Destroy all enemies", "Load v3 preserves countdown and briefing");
		std::filesystem::remove(s3);
		objw.objective_ticks = 1;
		objw.update_objectives();
		require(objw.gameover && objServer.winner == 1, "Artifact countdown ends in victory");

		// Captured objectives are not attackable. An otherwise defeated player
		// cannot hold a skirmish open with a partial set of relics forever.
		auto checkRelics = [&](MatchMode mode, unsigned map, bool building, bool monopoly) {
			TestServer host;
			World match(mode);
			setup(match, host);
			match.map_mode = map;
			match.add_unit(ET::villager, 1, 5, 5);
			if (building) match.add_building(ET::house, 2, 30, 30);
			auto relic = match.add_objective(ET::artifact, 2, 12, 12);
			if (!monopoly) match.add_objective(ET::ruins, 0, 20, 20);
			match.update_objectives();
			match.tick_players();
			if (mode == MatchMode::Offline && map != 2 && !building && !monopoly) {
				require(match.gameover && host.winner == 1 && match.entities.at(relic).playerid == Player::gaia,
				        "A lone partial relic holding cannot prevent conquest");
			} else {
				require(!match.gameover && match.entities.at(relic).playerid == 2,
				        "Preserve live players, artifact countdowns, campaigns and online ownership");
				if (monopoly) require(match.objective_ticks == 200, "Keep the all-relic victory timer");
			}
		};
		checkRelics(MatchMode::Offline, 0, false, false);
		checkRelics(MatchMode::Offline, 1, false, false);
		checkRelics(MatchMode::Offline, 1, true, false);
		checkRelics(MatchMode::Offline, 1, false, true);
		checkRelics(MatchMode::Offline, 2, false, false);
		checkRelics(MatchMode::Online, 1, false, false);

		Server srv;
		srv.w.s = &srv;
		setup(srv.w, srv);
		srv.w.players[1].res = Resources(200, 200, 0, 0);
		srv.w.players[2].res = Resources(0, 0, 0, 0);
		srv.toggle_ally(1, 2);
		require(srv.w.players[1].init.team == srv.w.players[2].init.team, "Diplomacy toggle allies two players");
		require(srv.tribute(1, 2, 0, 100), "Tribute succeeds");
		require(srv.w.players[1].res.food == 100 && srv.w.players[2].res.food == 75, "Tribute deducts 25% fee before Coinage");
		srv.cycle_speed();
		require(srv.match_speed() > 1.0, "Cycle speed increases speed from 1.0x");

		World large;
		TestServer largeServer;
		setup(large,largeServer,true);
		large.scn.width = large.scn.height = 128;
		for (unsigned i=3; i<=4; ++i) {
			large.scn.players.emplace_back("CPU",0,i,Resources());
			large.scn.players.back().type = PlayerType::cpu;
		}
		large.create_terrain();
		large.create_players();
		large.create_entities();
		for (unsigned i=1; i<=4; ++i)
			require(find(large, EntityType::town_center, i).is_alive(), "Four separate starting bases");
		unsigned cw=16, ch=16;
		auto corner = large.fetch_terrain(120,120,cw,ch);
		require(cw==8 && ch==8 && corner.tiles.size()==64, "Partial terrain chunk at far corner");

		World fight;
		TestServer fightServer;
		setup(fight, fightServer);
		fight.add_unit(EntityType::melee1, 1, 10, 10);
		fight.add_unit(EntityType::villager, 2, 10.2f, 10);
		for (unsigned i = 0; i < 1000 && !fight.gameover; ++i) fight.tick();
		require(fight.gameover && fightServer.winner == 1, "Idle soldiers must engage enemies and produce a victory");

		World allies;
		TestServer allyServer;
		setup(allies, allyServer);
		allies.players[2].init.team = 1;
		allies.add_unit(EntityType::melee1, 1, 10, 10);
		allies.add_unit(EntityType::melee1, 2, 11, 10);
		require(!allies.nearest_enemy(find(allies, EntityType::melee1, 1), 10), "Do not autoattack allies");

		check_cpu_economy(MatchMode::Offline);
		check_cpu_economy(MatchMode::Online);

		World ai;
		TestServer aiServer;
		setup(ai, aiServer, true);
		ai.create_entities();
		for (unsigned i = 0; i < 22 * 60 * DEFAULT_TICKS_PER_SECOND && !ai.gameover; ++i) {
			ai.tick();
			if (i % DEFAULT_TICKS_PER_SECOND == 0 && ai.development(2).gear) {
				bool active = false;
				for (auto &kv : ai.entities) {
					const Entity &e = kv.second;
					if (e.playerid==2 && e.type==EntityType::melee1 && e.target_ref!=invalid_ref) active=true;
				}
				if (active) break;
			}
			if (i == 119 * DEFAULT_TICKS_PER_SECOND) {
				for (auto &kv : ai.entities) if (kv.second.playerid == 2 && kv.second.type == EntityType::melee1)
					require(kv.second.target_ref == invalid_ref,"No premature raid");
			}
		}
		auto progress = ai.development(2);
		std::cout << "AI age " << progress.age << " gear " << progress.gear << " population " << ai.population(2) << std::endl;
		if (progress.age < 2 || progress.gear < 1) {
			auto &r=ai.players[2].res;
			std::cerr<<"AI wood/food/gold/stone "<<r.wood<<" "<<r.food<<" "<<r.gold<<" "<<r.stone<<" buildings "<<ai.age_buildings(2,1)<<" remaining "<<progress.seconds<<std::endl;
			for (auto &kv:ai.entities) {
				auto &e=kv.second;
				if (e.playerid!=2) continue;
				auto *dest=ai.entities.try_get(e.target_ref);
				std::cerr<<"unit "<<int(e.type)<<" at "<<e.x<<","<<e.y<<" state "<<int(e.state)<<" target "<<(dest?int(dest->type):-1)<<" returning "<<e.delivering()<<std::endl;
			}
		}
		require(progress.age >= 2 && progress.gear >= 1, "AI must gather minerals, advance and equip units");
		bool raided = false, house = false;
		for (auto &kv : ai.entities) {
			const Entity &e = kv.second;
			if (e.playerid != 2) continue;
			if (e.type == EntityType::house) house = true;
			if (e.type == EntityType::melee1 && e.target_ref != invalid_ref) raided = true;
		}
		require(house, "AI must build housing");
		require(raided || ai.gameover, "AI must train soldiers and attack");

		// 1. Villager collision & movement test
		{
			World crowd;
			TestServer cSrv;
			setup(crowd, cSrv);
			for (int k = 0; k < 4; ++k) crowd.add_unit(EntityType::villager, 1, 10.0f + k * 0.1f, 10.0f);
			for (auto &kv : crowd.entities)
				if (kv.second.playerid == 1 && is_worker(kv.second.type)) kv.second.task_move(18, 10);
			for (unsigned i = 0; i < 360; ++i) crowd.tick();
			for (const auto &kv : crowd.entities) {
				if (kv.second.playerid != 1 || !is_worker(kv.second.type)) continue;
				require(kv.second.x > 16.0f, "Villagers must not stall on collision");
			}
		}

		for (const auto &viewport : std::vector<std::pair<int,int>>{{568,320},{667,375},{844,390},{932,430},{1024,768},{1366,1024}})
			for (float zoom : {.4f, .82f, 1.3f}) {
				const float scale = (600.0f / zoom) / viewport.second;
				const float w = viewport.first*scale, h = viewport.second*scale, u = h/600;
				const float touch = std::max(58*u,44*scale), gap = 9*u;
				const float width = w-2*(w>1.95f*h?66*u:12*u);
				const float height = h-3*touch-3*gap-52*u;
				auto layout = ui::cheat_grid(width, height, u, touch, gap);
				require(touch/scale >= 43.99f && layout.width >= touch &&
				        layout.rows*touch+(layout.rows-1)*gap <= height+.001f,
				        "Cheat panel fits viewport without reducing 44-point targets");
			}

		// Neither a one-player room nor the host's scenario flag makes an online game solo.
		{
			Server solo(MatchMode::Offline), room;
			TestServer local, remote;
			setup(solo.w, local, true);
			setup(room.w, remote, true);
			const int food = solo.w.players[1].res.food;
			require(!solo.cheats_enabled(), "New offline matches default to no cheats");
			solo.apply_cheat(1, "pepperoni pizza");
			require(solo.w.players[1].res.food == food, "Disabled offline cheat leaves resources intact");
			solo.w.scn.cheating = true;
			require(solo.cheats_enabled(), "An explicit offline opt-in enables the button and commands");
			solo.apply_cheat(1, "pepperoni pizza");
			require(!solo.online() && solo.w.players[1].res.food == food + 1000, "Solo host keeps offline cheats");
			ScenarioSettings requested;
			requested.cheating = true;
			room.w.load_scn(requested);
			require(room.online() && !room.w.scn.cheating, "Server overrides online lobby cheat setting");
			room.w.scn.cheating = true; // Even a stale flag cannot override the session mode.
			const int before = room.w.players[1].res.food;
			room.apply_cheat(1, "pepperoni pizza");
			room.apply_cheat(1, "home run");
			require(room.w.players[1].res.food == before && !room.w.gameover,
			        "A host alone online cannot use resource or victory cheats");
		}
		// 2. Cheats & cheat units test
		{
			World ch;
			TestServer chSrv;
			setup(ch, chSrv);
			ch.scn.cheating = true;
			ch.add_unit(EntityType::villager, 1, 10, 10);
			ch.add_unit(EntityType::villager, 2, 20, 20);
			const auto start=ch.players[1].res;
			ch.apply_cheat(1, "pepperoni pizza");
			ch.apply_cheat(1, "woodstock");
			ch.apply_cheat(1, "coinage");
			ch.apply_cheat(1, "quarry");
			require(ch.players[1].res.food == start.food + 1000 && ch.players[1].res.wood == start.wood + 1000 &&
			        ch.players[1].res.gold == start.gold + 1000 && ch.players[1].res.stone == start.stone + 1000, "Resource cheats");
			const auto unupgraded = ui::unit_card_look(ET::melee1, ch.development(1).completed);
			require(unupgraded.icon == 2, "Clubman uses its original base portrait before research");
			ch.apply_cheat(1, "full tech");
			const auto tech = ch.development(1).completed;
			const auto axe = ui::unit_card_look(ET::melee1, tech);
			require(axe.icon == 3 && std::string(axe.name) == tr("Lính rìu"),
			        "Full tech refreshes the actual barracks Axeman portrait and label");
			require(ui::unit_card_look(ET::slinger, tech).icon == 56 &&
			        ui::unit_card_look(ET::swordsman, tech).icon == 49 &&
			        ui::unit_card_look(ET::archer, tech).icon == 8 &&
			        ui::unit_card_look(ET::cavalry, tech).icon == 54 &&
			        ui::unit_card_look(ET::war_elephant, tech).icon == 58,
			        "Advanced portraits follow highest unlocked variant; Slinger remains unchanged");
			require(ch.development(1).age == 4 && ch.development(1).learned(Upgrade::legion) &&
			        ch.development(1).learned(Upgrade::helepolis), "Full tech cheat");
			for (const char *cu : {"bigdaddy", "big momma", "photon man", "e=mc2 trooper", "pow", "medusa", "stormbilly"})
				ch.apply_cheat(1, cu);
			ch.tick();
			unsigned cheats_alive = 0;
			for (const auto &kv : ch.entities)
				if (kv.second.playerid == 1 && is_cheat_unit(kv.second.type) && kv.second.is_alive()) ++cheats_alive;
			require(cheats_alive == 7, "All 7 cheat units must spawn alive");
			ch.add_unit(EntityType::ballista, 1, 14, 14);
			ch.apply_cheat(1, "icbm");
			require(find(ch, EntityType::ballista, 1).attack_range() >= 100, "ICBM cheat boosts Ballista range");
			ch.add_unit(EntityType::priest, 1, 15, 14);
			ch.apply_cheat(1, "convert this!");
			ch.apply_cheat(1, "hoyohoyo");
			ch.apply_cheat(1, "king arthur");
			ch.apply_cheat(1, "grantlinkspence");
			ch.apply_cheat(1, "steroids");
			auto hr=ch.spawn_building(ET::house,1,12,10);
			auto &house=ch.entities.at(hr);
			auto &builder=find(ch,ET::villager,1);
			WorldView chView(ch);
			require(builder.task_attack(house) && house.hit(chView,builder) && !house.is_constructing() &&
			        house.stats.hp==house.stats.maxhp, "Instant house has full health");
			ch.apply_cheat(1, "home run");
			require(ch.gameover && chSrv.winner == 1, "Home run cheat victory");
		}

		// Microsoft Age of Empires 1.0 KB Q175343: these are set values,
		// not stat stacking, and Jack Be Nimble only changes projectile art.
		{
			World cheats;
			TestServer replies;
			setup(cheats, replies);
			cheats.add_unit(ET::ballista, 1, 10, 10);
			cheats.add_unit(ET::catapult, 1, 10, 18);
			cheats.add_unit(ET::priest, 1, 10, 26);
			cheats.add_unit(ET::hoplite, 2, 18, 18);
			cheats.add_unit(ET::hoplite, 2, 21, 21);
			cheats.add_unit(ET::hoplite, 2, 24, 18);
			auto &ballista = find(cheats, ET::ballista, 1);
			auto &catapult = find(cheats, ET::catapult, 1);
			auto &priest = find(cheats, ET::priest, 1);
			TechMask upgrades;
			upgrades.set(Upgrade::engineering);
			upgrades.set(Upgrade::helepolis);
			upgrades.set(Upgrade::heavy_catapult);
			upgrades.set(Upgrade::polytheism);
			ballista.apply_upgrades(upgrades);
			catapult.apply_upgrades(upgrades);
			priest.apply_upgrades(upgrades);
			const auto ballista_attack = ballista.stats.attack, catapult_attack = catapult.stats.attack;
			const auto catapult_hp = catapult.stats.maxhp;
			const auto ballista_normal_range = ballista.attack_range(), catapult_normal_range = catapult.attack_range();
			cheats.apply_cheat(1, "icbm");
			cheats.apply_cheat(1, "big bertha");
			cheats.apply_cheat(1, "hoyohoyo");
			require(ballista.attack_range() == ballista_normal_range && catapult.attack_range() == catapult_normal_range &&
			        priest.stats.maxhp != 600, "New matches reject the classic effects until explicit opt-in");

			cheats.scn.cheating = true;
			cheats.apply_cheat(1, " JACK BE NIMBLE ");
			require(catapult.attack_range() == catapult_normal_range && catapult.stats.attack == catapult_attack &&
			        catapult.stats.maxhp == catapult_hp, "Jack Be Nimble never boosts gameplay stats");
			for (unsigned repeat = 0; repeat < 2; ++repeat) {
				cheats.apply_cheat(1, " ICBM ");
				cheats.apply_cheat(1, "BIG BERTHA");
				cheats.apply_cheat(1, "hoyohoyo");
			}
			require(ballista.attack_range() == 100 && ballista.stats.attack == ballista_attack,
			        "ICBM sets exact range and does not increase Ballista/Helepolis damage");
			upgrades.set(Upgrade::mysticism);
			upgrades.set(Upgrade::alchemy);
			priest.apply_upgrades(upgrades);
			catapult.apply_upgrades(upgrades);
			require(catapult.attack_range() == 16 && catapult.stats.attack == 65 &&
			        catapult.stats.maxhp == 200, "Big Bertha uses the original PC stats without stacking");
			require(priest.stats.hp == 600 && priest.stats.maxhp == 600, "Hoyohoyo sets HP exactly");
			WorldView view(cheats);
			const float x = priest.x;
			require(priest.task_move(14.f, 26.f) && priest.tick(view) &&
			        std::fabs(priest.x - x - 6.f / DEFAULT_TICKS_PER_SECOND) < .002f,
			        "Hoyohoyo sets actual movement to 6 even with Polytheism");
			Entity *impact = view.try_get_alive(18.f, 18.f, ET::hoplite);
			Entity *inside = view.try_get_alive(21.f, 21.f, ET::hoplite);
			Entity *outside = view.try_get_alive(24.f, 18.f, ET::hoplite);
			require(impact && inside && outside, "Big Bertha blast test targets present");
			const auto inside_hp = inside->stats.hp, outside_hp = outside->stats.hp;
			require(catapult.task_attack(*impact), "Big Bertha can target the central unit");
			cheats.tick();
			require(inside->stats.hp < inside_hp && outside->stats.hp == outside_hp,
			        "Actual Big Bertha attack applies splash within radius 5 only");

			const auto path = (std::filesystem::temp_directory_path() / "deche-cheat-parity.deche").string();
			require(cheats.save_game(path), "Save classic offline cheat stats");
			World reloaded;
			TestServer reload_replies;
			reloaded.s = &reload_replies;
			require(reloaded.load_game(path), "Read classic offline cheat stats without changing format");
			std::filesystem::remove(path);
			require(find(reloaded, ET::ballista, 1).attack_range() == 100 &&
			        find(reloaded, ET::catapult, 1).attack_range() == 16 &&
			        find(reloaded, ET::priest, 1).stats.maxhp == 600,
			        "Classic cheat stats remain after save reload");

			cheats.apply_cheat(1, "kill arbitrary text ending with 2");
			require(outside->is_alive(), "Malformed KILL cannot eliminate a player");
			cheats.apply_cheat(1, "KILL2");
			require(!outside->is_alive(), "Classic KILL2 selects player slot 2");
		}

		// The angle 0 maps to the second of five directional groups.
		for (auto state : {EntityState::moving, EntityState::attack_follow}) {
			auto check_stride = [&](EntityType type, unsigned stride) {
				Entity e(invalid_ref, type, 0.f, 0.f, 0u);
				e.state = state;
				for (int i=0; i<50; ++i) {
					e.imgtick(1);
					require(e.subimage >= stride && e.subimage < 2*stride, "Walking wildlife stays in its directional frame group");
				}
			};
			check_stride(EntityType::gazelle, 10);   // SLP 478
			check_stride(EntityType::lion, 12);      // SLP 680
			check_stride(EntityType::elephant, 8);   // SLP 667
			check_stride(EntityType::crocodile, 10); // SLP 673
		}

		// 2b. Hunting carcass gathering + nearby animal priority + steroids 75/75 + Sumerian HP + predators
		{
			auto old_civs = old_lang.civ_names;
			old_lang.civ_names = {"Sumerian", "Egyptian"};
			World hw;
			TestServer hSrv;
			hw.s = &hSrv;
			hw.scn.width = hw.scn.height = 48;
			hw.scn.cheating = true;
			hw.scn.players.emplace_back("Player1", 0, 1, Resources(500, 500, 0, 0));
			hw.scn.players.emplace_back("CPU", 1, 2, Resources(500, 500, 0, 0));
			hw.scn.players[1].type = PlayerType::human;
			hw.create_terrain();
			hw.create_players();
			hw.add_building(EntityType::town_center, 1, 8, 10);
			hw.add_building(EntityType::town_center, 2, 40, 40);
			hw.add_unit(EntityType::villager, 1, 10.f, 10.f);
			Entity &sv = find(hw, EntityType::villager, 1);
			require(sv.stats.maxhp == 40 && sv.stats.hp == 40, "Sumerian villager starts with 40 HP");
			hw.add_resource(EntityType::gazelle, 12.4f, 10.4f, 0);
			hw.add_resource(EntityType::dead_elephant, 26.f, 26.f, 0);
			Entity &near_deer = find(hw, EntityType::gazelle, 0);
			require(sv.task_attack(near_deer), "Hunter targets nearby gazelle");
			require(sv.stats.maxhp == 40 && sv.stats.hp == 40, "Sumerian villager keeps 40 max HP when switching to hunter");
			int start_food = hw.players[1].res.food;
			// Time the hunt and full load separately from the longer walk back to town.
			for (unsigned i = 0; i < 600 && !sv.delivering(); ++i) hw.tick();
			require(near_deer.type == EntityType::dead_gazelle && sv.delivering() && sv.cargo.food == 10 &&
			        std::hypot(sv.x - near_deer.x, sv.y - near_deer.y) <= .751f,
			        "Hunter kills gazelle and gathers meat from carcass");
			for (unsigned i = 0; i < 4 * DEFAULT_TICKS_PER_SECOND && sv.delivering(); ++i) hw.tick();
			require(hw.players[1].res.food == start_food + 10 && sv.cargo.food == 0 && !sv.delivering(),
			        "Hunter delivers the entire load to the town center");
			// Verify hunter autotask picks close gazelle rather than far dead elephant
			Entity &far_dead = find(hw, EntityType::dead_elephant, 0);
			hw.add_resource(EntityType::gazelle, 12.f, 12.f, 0);
			sv.task_cancel();
			sv.autotask = true;
			sv.cargo = {};
			sv.drop = invalid_ref;
			sv.x = 10.f; sv.y = 10.f;
			hw.add_resource(EntityType::lion, 30.f, 30.f, 0);
			hw.add_resource(EntityType::crocodile, 32.f, 30.f, 0);
			WorldView hunting(hw);
			hw.players[1].tick(hunting);
			require(sv.target_ref != invalid_ref && sv.target_ref != far_dead.ref, "Hunter prefers nearby prey over distant carcass");

			// Steroids cheat builds house to full 75/75 HP
			hw.apply_cheat(1, "steroids");
			sv.task_cancel();
			WorldEvent bh(invalid_ref, WorldEventType::entity_task, EntityTask(sv.ref, EntityType::house, 14, 8));
			hw.entity_task(bh);
			Entity &h = find(hw, EntityType::house, 1);
			// Allow time to walk to the site, but require the first build action to finish it.
			for (unsigned i = 0; i < 10 * DEFAULT_TICKS_PER_SECOND && !h.build_ticks; ++i) hw.tick();
			require(!h.is_constructing() && h.stats.hp == 75 && h.stats.maxhp == 75, "Steroids builds house to full 75/75 HP");
			old_lang.civ_names = old_civs;
		}

		// 2c. Trade boat shuttling between own/allied docks generates gold
		{
			World tw;
			TestServer tSrv;
			setup(tw, tSrv);
			for (int y = 6; y <= 20; ++y)
				for (int x = 6; x <= 26; ++x)
					if (y >= 11) tw.t.set({Terrain::tile_id(TileType::water, 0)}, {0}, x, y, 1, 1);
			tw.t.refresh_shores();
			tw.add_building(EntityType::town_center, 1, 8, 8);
			tw.add_building(EntityType::town_center, 2, 36, 36);
			tw.add_building(EntityType::dock, 1, 10, 10);
			tw.add_building(EntityType::dock, 1, 22, 10);
			Entity *d1 = nullptr, *d2 = nullptr;
			for (auto &kv : tw.entities) {
				if (kv.second.type == EntityType::dock && kv.second.playerid == 1) {
					if (!d1) d1 = &kv.second;
					else d2 = &kv.second;
				}
			}
			require(d1 && d2, "Both trade docks exist");
			tw.add_unit(EntityType::trade_boat, 1, 11.f, 13.f);
			Entity &tb = find(tw, EntityType::trade_boat, 1);
			int gold0 = tw.players[1].res.gold;
			require(tb.task_attack(*d2), "Trade boat accepts own dock target");
			for (unsigned i = 0; i < 600; ++i) tw.tick();
			require(tw.players[1].res.gold > gold0, "Trade boat delivers gold shuttling between docks");
		}

		// Validate actual spawn tiles, not just the random group's anchor.
		for (unsigned script : {0u, 5u, 9u}) {
			// Eight-player Rivers seed 5 previously dropped every elephant
			// group and left the first player's whole starting herd out of sight.
			const unsigned count = script == 9 ? 8 : 2;
			TestServer server;
			World w;
			w.s = &server;
			w.map_mode = 1;
			w.random_map = script;
			w.scn.width = w.scn.height = 72;
			w.scn.seed = script == 9 ? 5 : 1;
			w.scn.villagers = 3;
			for (unsigned pid = 1; pid <= count; ++pid) w.scn.players.emplace_back("P", 0, pid, Resources());
			w.create_terrain();
			w.create_players();
			w.create_entities();
			std::vector<unsigned> occupants(w.t.w*w.t.h);
			for (const auto &kv : w.entities) {
				const auto &e = kv.second;
				if (e.type != EntityType::bird1) ++occupants.at(unsigned(std::round(e.y))*w.t.w + unsigned(std::round(e.x)));
			}
			auto tile = [&](int x, int y) { return Terrain::tile_type(w.t.tile_at(x,y)); };
			auto coast = [&](int x, int y) { return is_water(tile(x,y)) || tile(x,y) == TileType::water_desert; };
			unsigned starters[MAX_PLAYERS]{}, elephants = 0;
			for (const auto &kv : w.entities) {
				const auto &e = kv.second;
				if (!is_live_animal(e.type) && e.type != EntityType::fish) continue;
				int x = int(e.x), y = int(e.y);
				require(e.playerid == Player::gaia && occupants.at(y*w.t.w+x) == 1 && !w.t.is_obstructed(x,y),
				        "Wildlife stays neutral and does not stack with other entities");
				if (e.type == EntityType::fish) {
					require(is_water(tile(x,y)), "Fish spawn in water");
					continue;
				}
				require(is_dry_land(tile(x,y)), "All animals in the group spawn on dry land");
				if (e.type == EntityType::elephant) ++elephants;
				if (e.type == EntityType::crocodile)
					require(coast(x-1,y) || coast(x+1,y) || coast(x,y-1) || coast(x,y+1), "Crocodiles spawn by water");
				for (unsigned pid = 1; pid <= count; ++pid) {
					const auto &b = find(w, EntityType::town_center, pid);
					if (std::hypot(e.x-b.x, e.y-b.y) >= 10.f) continue;
					require(e.type == EntityType::gazelle, "No other wildlife in starting clearings");
					require(w.player_fog.at(pid).at(y*w.t.w+x) == 2, "All starting gazelles are in sight");
					++starters[pid];
				}
			}
			for (unsigned pid = 1; pid <= count; ++pid)
				require(starters[pid] == 3, "Each player gets one starting herd");
			if (script == 9) require(elephants >= 2, "Rivers has room for an elephant pair");
		}

		// 2d. PC Random Map 8-player spawns + randomized corners + complete wildlife
		{
			auto run_rm = [&](unsigned seed, int rmap, bool &has_lion, bool &has_croc, bool &has_ele, bool &has_gaz, bool &has_bird) -> std::pair<float, float> {
				World rw;
				TestServer rSrv;
				rw.s = &rSrv;
				rw.map_mode = 1;
				rw.random_map = unsigned(rmap);
				rw.scn.width = rw.scn.height = 120;
				rw.scn.seed = seed;
				rw.scn.fixed_start = false;
				for (unsigned i = 1; i <= 8; ++i) rw.scn.players.emplace_back("P", 0, i, Resources(200, 200, 0, 0));
				rw.create_terrain();
				rw.create_players();
				require(rw.non_gaia_players() == 8, "Random map reports all 8 players");
				rw.create_entities();
				for (unsigned pid = 1; pid <= 8; ++pid)
					require(find(rw, EntityType::town_center, pid).is_alive(), "Each of 8 players gets a Town Center");
				for (const auto &kv : rw.entities) {
					if (kv.second.type == EntityType::lion) has_lion = true;
					if (kv.second.type == EntityType::crocodile) has_croc = true;
					if (kv.second.type == EntityType::elephant) has_ele = true;
					if (kv.second.type == EntityType::gazelle) has_gaz = true;
					if (kv.second.type == EntityType::bird1) has_bird = true;
				}
				Entity &tc1 = find(rw, EntityType::town_center, 1);
				return {tc1.x, tc1.y};
			};
			bool lion = false, croc = false, ele = false, gaz = false, bird = false;
			auto pA = run_rm(101, 0, lion, croc, ele, gaz, bird); // Small Islands
			auto pB = run_rm(999, 0, lion, croc, ele, gaz, bird);
			require(pA.first != pB.first || pA.second != pB.second, "Randomized seeds change Player 1 starting island");
			run_rm(555, 5, lion, croc, ele, gaz, bird); // Highland / land
			require(lion && croc && ele && gaz && bird, "Map spawns lions, crocodiles, elephants, gazelles & birds");
		}

		// 3. Full Online TCP 2-Client lobby + gameplay + hud/fog sync test
		{
			Server srv;
			struct ServerGuard {
				Server &srv;
				std::thread st;
				~ServerGuard() {
					srv.close();
					if (st.joinable()) st.join();
				}
			} sg{srv, std::thread([&]() { srv.mainloop(39768, 1, true); })};
			srv.wait_active(true);
			Client c1("Host"), c2("Guest");
			c1.start("127.0.0.1", 39768);
			for (int w = 0; w < 200 && !c1.is_joined(); ++w)
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			require(c1.is_joined(), "Host TCP client completes handshake");
			c2.start("127.0.0.1", 39768);
			for (int w = 0; w < 200 && !c2.is_joined(); ++w)
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			require(c2.is_joined(), "Guest TCP client completes handshake");
			ScenarioSettings ss;
			ss.width = ss.height = 48;
			ss.cheating = true;
			ss.fog_of_war = true;
			ss.full_light = false;
			ss.res = Resources(200, 200, 100, 100);
			c1.send_scn_vars(ss);
			c1.send_players_resize(3);
			std::this_thread::sleep_for(std::chrono::milliseconds(80));
			c1.send_set_player_color(1, 5);
			c1.send_set_player_color(2, 7);
			c1.claim_player(1);
			c2.claim_player(2);
			c1.send_ready(true);
			c2.send_ready(true);
			std::this_thread::sleep_for(std::chrono::milliseconds(80));
			c1.send_start_game();
			for (int w = 0; w < 200 && (!c1.is_running() || !c2.is_running()); ++w)
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			require(c1.is_running() && c2.is_running(), "Multiplayer match starts for both peers");
			GameView gv2;
			for (int w = 0; w < 100; ++w) {
				gv2.try_read(c2.g);
				if (!gv2.entities.empty() && !gv2.fog.empty() && gv2.hud.ages[1] == 1) break;
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			require(!gv2.entities.empty(), "Remote client receives entities");
			require(!gv2.fog.empty(),
				(std::string("Remote client receives fog_sync (fog=") + std::to_string(gv2.fog.size()) +
				", ent=" + std::to_string(gv2.entities.size()) +
				", running=" + std::to_string(c2.is_running()) +
				", conn=" + std::to_string(c2.connected()) + ")").c_str());
			require(gv2.hud.ages[1] == 1, "Remote client receives hud_sync");
			NetMatchCmd cheat;
			cheat.cmd = MatchCmdType::cheat;
			cheat.text = "pepperoni pizza";
			c2.send_match_cmd(cheat);
			// The next command on the same stream proves the server processed the cheat first.
			NetMatchCmd gift;
			gift.cmd = MatchCmdType::tribute;
			gift.a = 1; gift.b = 0; gift.c = 20;
			c2.send_match_cmd(gift);
			std::optional<PlayerView> pv2;
			for (int w = 0; w < 50; ++w) {
				pv2 = c2.g.try_pv(2);
				if (pv2.has_value() && pv2->res.food == 180) break;
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			require(pv2.has_value() && pv2->res.food == 180, "Remote cheat ignored, ordinary tribute still works");

			std::string tcp_save = (std::filesystem::temp_directory_path() / "deche-test-tcp-reload.deche").string();
			require(srv.save_game(tcp_save), "Save running multiplayer match");
			World offline;
			require(!offline.load_game(tcp_save) && !World::peek_save(tcp_save).exists,
			        "Solo cannot load or list an online match");
			require(!offline.save_game(tcp_save), "Solo cannot overwrite an existing online save");
			auto meta = World::peek_save(tcp_save, MatchMode::Online);
			require(meta.exists && meta.width == 48 && meta.player_count == 2, "Save slot metadata peeks cleanly");
			c2.stop();
			c1.stop();

			Server reload_srv;
			reload_srv.configure_match("", 1, 0, 1, 0, 3, tcp_save);
			struct ReloadGuard {
				Server &srv;
				std::thread st;
				std::string path;
				~ReloadGuard() {
					srv.close();
					if (st.joinable()) st.join();
					std::filesystem::remove(path);
				}
			} rg{reload_srv, std::thread([&]() { reload_srv.mainloop(39769, 1, true); }), tcp_save};
			reload_srv.wait_active(true);
			Client rc("Player");
			rc.start("127.0.0.1", 39769);
			for (int w = 0; w < 200 && !rc.is_joined(); ++w)
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			require(rc.is_joined(), "Reload client completes handshake");
			rc.send_players_resize(2);
			rc.claim_player(1);
			rc.send_ready(true);
			std::this_thread::sleep_for(std::chrono::milliseconds(80));
			rc.send_start_game();
			for (int w = 0; w < 200 && !rc.is_running(); ++w)
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			require(rc.is_running(), "Reloaded match starts");
			GameView rgv;
			for (int w = 0; w < 100; ++w) {
				rgv.try_read(rc.g);
				if (!rgv.entities.empty() && !rgv.fog.empty() && rgv.players.size() == 3) break;
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			require(!rgv.entities.empty() && !rgv.fog.empty() && rgv.players.size() == 3,
				"Reloaded match syncs all players, entities and fog");
			auto rpv = rc.g.try_pv(1);
			require(rpv.has_value() && rpv->res.food >= 215 && rpv->res.food <= 220,
			        "Reload client owns Player 1 and keeps the server-side tribute");
			{
				std::lock_guard<std::mutex> lk(reload_srv.w.m);
				require(!reload_srv.w.scn.cheating && reload_srv.w.players[2].type == PlayerType::cpu,
				        "Resumed room keeps cheats off and releases the disconnected peer's seat to AI");
			}
			// Continue initially looks healthy even when the very first pan aborts the simulation.
			rc.cam_move(17, 23, 640, 360);
			bool moved = false;
			for (int i = 0; i < 100 && !reload_srv.match_failed(); ++i) {
				{
					std::lock_guard<std::mutex> lk(reload_srv.w.m_events);
					const auto &views = reload_srv.w.views;
					if (views.size() == 1) {
						const auto &cam = views.begin()->second;
						moved = cam.x == 17 && cam.y == 23 && cam.w == 640 && cam.h == 360;
					}
				}
				if (moved) break;
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			require(moved && !reload_srv.match_failed(), "First pan after Continue reaches the live peer's camera");
			auto ticks = [&] {
				std::lock_guard<std::mutex> lk(reload_srv.w.m);
				return reload_srv.w.strategy_ticks;
			};
			const auto after_pan = ticks();
			for (int i = 0; i < 100 && ticks() == after_pan; ++i)
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			require(ticks() > after_pan && reload_srv.is_running() && !reload_srv.match_failed(),
			        "Simulation advances after the first pan in a resumed match");
			rc.stop();
		}

		std::cout << "PASS: resources, host training, construction, population, combat, allies, AI, collision, cheats & TCP multiplayer sync\n";
	}
};
} // namespace aoe

int main(int argc, char **argv) {
	try {
		if (argc > 1 && std::string(argv[1]) == "--render-smoke") {
			bb::init();
			aoe::Engine engine;
			return engine.mainloop();
		}
		const unsigned char crc_sample[] = "123456789";
		if (mz_crc32(MZ_CRC32_INIT, crc_sample, 9) != 0xcbf43926UL)
			throw std::runtime_error("ZIP CRC-32 must be correct on 64-bit platforms");
		#if defined(__linux__)
		aoe::check_cheat_touch_route();
		#endif
		aoe::GameplayTest::run();
		const char *zip = std::getenv("DECHE_TEST_DATA_ZIP");
		if (zip) {
			std::filesystem::path out = std::filesystem::temp_directory_path() / "deche-ci-game-data";
			std::string error;
			if (!bb::extract_game_zip(zip, out.string(), error)) throw std::runtime_error(error);
			for (int i=0; i<aoe::pc_map_count; ++i) {
				for (unsigned count : {2u, 8u}) aoe::GameplayTest::check_map(out.string(),i,count);
			}
			aoe::GameplayTest::check_campaign(out.string());
			aoe::GameplayTest::check_campaign_rosters(out.string());
			std::cout << "PASS: " << aoe::pc_map_count << " PC maps with 2 and 8 players" << std::endl;
			aoe::io::DRS graphics((out / "data/graphics.drs").string());
			auto villager = graphics.open_slp(aoe::io::DrsId::gif_villager_stand);
			if (villager.frames.empty()) throw std::runtime_error("Missing villager sprite");
			auto granary = graphics.open_slp(aoe::io::DrsId::bld_granary);
			if (granary.frames.empty()) throw std::runtime_error("Missing granary sprite");
			std::filesystem::remove_all(out);
			std::cout << "PASS: bundled ZIP CRC checks and original villager sprite decoding\n";
		}
		return 0;
	} catch (int code) {
		return code;
	} catch (const std::exception &e) {
		std::cerr << "FAIL: " << e.what() << '\n';
		return 1;
	}
}
