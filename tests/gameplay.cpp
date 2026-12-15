#include "../engine/game/src/engine.hpp"
#include "../engine/game/src/localization.hpp"
#include "../engine/game/src/ui/mobile-cheats.hpp"
#include "../engine/game/src/ui/mobile-choices.hpp"
#include "../engine/game/src/world/pc_random_maps.hpp"
#include "../engine/game/src/world/campaign_goals.hpp"
#include "../engine/game/src/world/campaign_identity.hpp"
#include "../engine/game/src/world/pc_clock.hpp"
#include "../engine/game/src/world/pc_campaign_heroes.hpp"
#include "../engine/game/src/world/repair.hpp"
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
#include <sstream>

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
	bb::begin_controls();
	bb::touch_target(bb::repair, 120, 180, 200, h);
	touch(SDL_FINGERDOWN, 220, 180+h/2);
	touch(SDL_FINGERUP, 220, 180+h/2);
	require(bb::take_action() == bb::repair && bb::take_action() == 0, "Repair tap dispatches once");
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
	static void check_age_building_types() {
		using E = EntityType;
		struct Gate { E primary, secondary, wrong_age; };
		const Gate gates[] = {
			{E::dock, E::storage_pit, E::house},
			{E::market, E::range, E::dock},
			{E::temple, E::government, E::stable},
		};
		for (auto mode : {MatchMode::Offline, MatchMode::Online}) {
			for (unsigned age = 1; age <= 3; ++age) {
				World w(mode); TestServer server;
				setup(w, server);
				auto &p = w.players[1];
				p.development.age = age;
				p.res = Resources(5000, 5000, 5000, 5000);
				const auto gate = gates[age - 1];
				w.add_building(gate.primary, 1, 8, 8);
				w.add_building(gate.primary, 1, 14, 8);
				w.add_building(gate.wrong_age, 1, 20, 8);
				w.add_building(gate.secondary, 2, 26, 8);
				require(w.age_buildings(1, age) == 1 && !w.can_advance(1) && !w.research(1, false),
				        "Duplicate, wrong-age and another player's buildings cannot start an age upgrade");
				w.add_building(E::town_center, 1, 32, 8);
				const auto pending = w.spawn_building(gate.secondary, 1, 38, 8);
				require(w.age_buildings(1, age) == 1 && !w.research(1, false) && p.res.food == 5000,
				        "Foundation cannot count and a rejected order does not charge food");
				w.entities.at(pending).state = EntityState::alive;
				auto &center = find(w, E::town_center, 1);
				center.die();
				require(w.age_buildings(1, age) == 2 && !w.research(1, false),
				        "Two distinct types still need a completed live Town Center");
				w.add_building(E::town_center, 1, 44, 8);
				require(w.can_advance(1) && w.research(1, false) &&
				        p.res.food == 5000 - p.development.cost(false).food,
				        "Two valid distinct types and Town Center advance exactly once");
			}
		}
	}
	static void check_parallel_research() {
		using E = EntityType;
		using U = Upgrade;
		const auto file = [](MatchMode mode) {
			return (std::filesystem::temp_directory_path() /
			        (mode == MatchMode::Online ? "deche-parallel-dco.save" : "deche-parallel-dch.save")).string();
		};
		const auto order = [](World &w, IdPoolRef lab, U upgrade) {
			EntityTask task(EntityTaskType::upgrade, lab, invalid_ref);
			task.info_value = unsigned(upgrade);
			WorldEvent ev(invalid_ref, WorldEventType::entity_task, task);
			w.entity_task(ev);
		};
		auto seconds = [](World &w, unsigned n) {
			for (unsigned i = 0; i < n * DEFAULT_TICKS_PER_SECOND; ++i) w.tick_strategy();
		};
		TestServer host;
		for (auto mode : {MatchMode::Offline, MatchMode::Online}) {
			World w(mode);
			setup(w, host);
			auto &p = w.players[1];
			p.development.age = 2;
			p.res = Resources(5000, 5000, 5000, 5000);
			w.add_building(E::granary, 1, 10, 10);
			const auto g1 = find(w, E::granary, 1).ref;
			w.add_building(E::granary, 1, 16, 10);
			w.add_building(E::barracks, 1, 22, 10);
			const auto b1 = find(w, E::barracks, 1).ref;
			w.add_building(E::storage_pit, 1, 28, 10);
			IdPoolRef g2 = invalid_ref;
			for (const auto &entry : w.entities)
				if (entry.second.type == E::granary && entry.first != g1) g2 = entry.first;
			require(g2 != invalid_ref, "Distinct matching labs");
			const auto food = p.res.food;
			order(w, b1, U::tower);
			order(w, g1, U::tower);
			order(w, g1, U::wall);
			order(w, g2, U::tower);
			order(w, b1, U::axeman);
			require(p.development.jobs.size() == 2 && !p.development.technology_remaining(U::wall) &&
			        p.res.food == food - p.development.price(U::tower).food - p.development.price(U::axeman).food,
			        "Two labs run independently; same-lab and duplicate technology requests do not charge");
			seconds(w, 2);
			const auto tower_left = p.development.technology_remaining(U::tower);
			const auto axe_left = p.development.technology_remaining(U::axeman);
			require(tower_left && axe_left, "Both technologies tick together");
			const auto stock = find(w, E::storage_pit, 1).ref;
			WorldEvent gear(invalid_ref, WorldEventType::entity_task, EntityTask(EntityTaskType::equip, stock, invalid_ref));
			w.entity_task(gear);
			require(p.development.equipping && p.development.lab == stock && p.development.seconds == 15,
			        "Equipment can run alongside technology in other labs");
			order(w, stock, U::tool_working);
			require(!p.development.technology_remaining(U::tool_working), "Equipment reserves its selected lab");
			NetPkg hud_pkg;
			NetHudState state;
			state.dev = p.development;
			state.trades[stock] = {TradeGood::food, 7}; // Verify extensions coexist.
			hud_pkg.set_hud_sync(state);
			const auto hud = hud_pkg.get_hud_sync();
			require(hud.dev.equipping && hud.dev.lab == stock && hud.dev.seconds == 15 &&
			        hud.dev.technology_remaining(U::tower) == tower_left &&
			        hud.dev.technology_remaining(U::axeman) == axe_left &&
			        hud.trade_status(stock).gold == 7, "Owner HUD preserves each timer and the trade extension");
			state.trades.clear();
			state.dev.equipping = false;
			state.dev.seconds = 0;
			state.dev.lab = invalid_ref;
			hud_pkg.set_hud_sync(state);
			const auto projected = hud_pkg.get_hud_sync();
			require(!projected.dev.seconds && projected.dev.project == U::count &&
			        projected.dev.jobs.size() == 2, "New HUD discards the legacy countdown projection");

			require(w.save_game(file(mode)), "Save two active jobs and equipment");
			if (mode == MatchMode::Offline) {
				std::ifstream in(file(mode), std::ios::binary);
				const std::string raw{std::istreambuf_iterator<char>(in), {}};
				require(World::valid_offline_save(raw) && !World::valid_offline_save(raw.substr(0, raw.size() - 1)),
				        "Strict import accepts complete research trailer and rejects truncation");
			}
			World loaded(mode);
			loaded.s = &host;
			require(loaded.load_game(file(mode)), "Resume matching offline/online save");
			auto &dev = loaded.players[1].development;
			require(dev.equipping && dev.seconds == 15 && dev.jobs.size() == 2 &&
			        dev.technology_remaining(U::tower) == tower_left &&
			        dev.technology_remaining(U::axeman) == axe_left,
			        "Saved jobs and equipment retain independent durations");
			IdPoolRef lab = invalid_ref;
			for (const auto &entry : dev.jobs)
				if (entry.second.upgrade == U::tower) lab = entry.first;
			loaded.nuke_ref(lab);
			seconds(loaded, 1);
			require(!dev.technology_remaining(U::tower) && !dev.learned(U::tower) &&
			        dev.technology_remaining(U::axeman) == axe_left - 1,
			        "Destroyed lab cancels only its own project");
			loaded.nuke_ref(dev.lab);
			seconds(loaded, axe_left);
			require(dev.learned(U::axeman) && !dev.learned(U::tower) && !dev.gear && !dev.seconds,
			        "Lost equipment lab does not grant upgrade; unrelated research completes");
		}
		{
			World w;
			setup(w, host);
			w.players[1].development.age = 2;
			w.players[1].res.food = 1000;
			w.add_building(E::granary, 1, 17, 10);
			w.add_unit(E::priest, 2, 10, 10);
			auto &priest = find(w, E::priest, 2);
			auto &lab = find(w, E::granary, 1);
			priest.upgrades.set(U::monotheism);
			order(w, lab.ref, U::tower);
			require(w.players[1].development.technology_remaining(U::tower), "Only researched lab is active");
			WorldEvent tap(invalid_ref, WorldEventType::entity_task, EntityTask(EntityTaskType::infer, priest.ref, lab.ref));
			w.entity_task(tap);
			for (unsigned i = 0; i < 20 * DEFAULT_TICKS_PER_SECOND && lab.playerid == 1; ++i) w.tick_entities();
			require(lab.playerid == 2 && w.players[1].development.jobs.empty() && w.players[2].development.jobs.empty(),
			        "Priest conversion cancels the lab's job immediately without gifting it to the captor");
		}
		// Base-layout writes with the legacy fields are byte-identical to the
		// previous serializer when no new projects use the optional trailer.
		for (unsigned legacy = 0; legacy < 3; ++legacy) {
			World w;
			setup(w, host);
			w.add_building(E::granary, 1, 10, 10);
			auto &d = w.players[1].development;
			d.age = 2;
			d.seconds = 4;
			if (legacy == 0) {
				d.project = U::tower;
				d.lab = find(w, E::granary, 1).ref;
			}
			d.equipping = legacy == 2;
			require(w.save_game(file(MatchMode::Offline)), "Legacy-layout active development fixture");
			World loaded;
			loaded.s = &host;
			require(loaded.load_game(file(MatchMode::Offline)), "Read legacy activity");
			auto &dev = loaded.players[1].development;
			require(dev.seconds == 4 && dev.jobs.empty(), "Legacy countdown survives unchanged");
			seconds(loaded, 4);
			require(!dev.seconds && ((legacy == 0 && dev.learned(U::tower)) ||
			        (legacy == 1 && dev.age == 3) || (legacy == 2 && dev.gear == 1)),
			        "Legacy technology, age and equipment still complete");
		}
		std::filesystem::remove(file(MatchMode::Offline));
		std::filesystem::remove(file(MatchMode::Online));
		std::cout << "Parallel research, owner HUD, cancellation and legacy saves: OK\n";
	}

	static void check_two_civ_tech_trees() {
		// Independent IDs from the original data2/empires.dat effect/prereq graph.
		const unsigned palmyran[] = {9,31,80,35,110,30,121,113,66,77,78,79,27,25,8,52,122,21,24,19,119,120};
		const unsigned macedonian[] = {28,34,35,14,110,111,66,77,126,54,27,25,22,21,24,18,19,20,119,23,120,36};
		auto verify = [](const char *civ, const auto &blocked) {
			for (unsigned n = 0; n < unsigned(Upgrade::count); ++n) {
				if (!is_upgrade(Upgrade(n))) continue;
				const auto id = pc::techs[n].id;
				const bool enabled = std::find(std::begin(blocked), std::end(blocked), id) == std::end(blocked);
				require(civ_allows_upgrade(civ, Upgrade(n)) == enabled, civ);
			}
		};
		verify("Palmyran", palmyran);
		verify("Macedonian", macedonian);
		require(civ_allows_unit("Palmyran", EntityType::wall) &&
		        civ_allows_unit("Palmyran", EntityType::gate) &&
		        !civ_allows_unit("Palmyran", EntityType::elephant_archer),
		        "Palmyra may build researched walls but has no Elephant Archer");
	}
	static void check_missing_land_upgrades() {
		using U = Upgrade;
		using E = EntityType;
		Development dev;
		dev.age = 3;
		require(lab_for(U::short_sword) == E::barracks && !dev.permits(E::swordsman) &&
		        !dev.can_learn(U::short_sword), "Short Sword needs Axeman first");
		dev.completed.set(U::axeman);
		require(dev.can_learn(U::short_sword) && !dev.can_learn(U::broad_sword) &&
		        dev.price(U::short_sword).food == 120 && dev.price(U::short_sword).gold == 50 &&
		        pc::techs[unsigned(U::short_sword)].seconds == 50, "Original Short Sword requirements and price");
		dev.completed.set(U::short_sword);
		require(dev.permits(E::swordsman) && dev.can_learn(U::broad_sword),
		        "Short Sword unlocks training and the Broad Sword research");
		Development from104;
		require(research_from_id(71) == U::count && research_id(U::count) == 71 &&
		        research_from_id(research_id(U::short_sword)) == U::short_sword &&
		        research_from_id(research_id(U::massive_catapult)) == U::massive_catapult &&
		        !from104.can_learn(U::legacy_no_research),
		        "Legacy save/wire sentinel must never become an active research");
		from104.completed.set(U::long_sword);
		require(from104.permits(E::swordsman), "Existing upgraded units stay unlocked after Continue");
		dev.age = 4;
		dev.completed.set(U::heavy_catapult);
		require(lab_for(U::massive_catapult) == E::siege &&
		        dev.missing_upgrade(U::massive_catapult) == U::siege_craft &&
		        !civ_allows_upgrade("Macedonian", U::massive_catapult), "Massive Catapult respects its research gate");
		dev.completed.set(U::siege_craft);
		require(dev.can_learn(U::massive_catapult) && dev.price(U::massive_catapult).wood == 900 &&
		        dev.price(U::massive_catapult).food == 1800 && pc::techs[unsigned(U::massive_catapult)].seconds == 150,
		        "Correct Massive Catapult cost and research time");
		World w; TestServer server; setup(w, server);
		w.add_unit(E::catapult, 1, 10, 10);
		auto &catapult = find(w, E::catapult, 1);
		catapult.apply_upgrades(dev.completed);
		catapult.stats.hp = 60;
		dev.completed.set(U::massive_catapult);
		catapult.apply_upgrades(dev.completed);
		require(catapult.stats.hp == 135 && catapult.stats.maxhp == 150 && catapult.stats.attack == 60 &&
		        catapult.attack_range(nullptr) == 13 &&
		        ui::unit_card_look(E::catapult, dev.completed).icon == 51,
		        "Massive Catapult has original stats and retains wounds");
	}
	static void check_catapult_trireme() {
		using E = EntityType;
		using U = Upgrade;
		// Reachability from all 16 DAT tech trees, including prerequisites.
		unsigned index = 0;
		for (const char *civ : {"Egyptian", "Greek", "Babylonian", "Assyrian", "Minoan", "Hittite",
		                        "Phoenician", "Sumerian", "Persian", "Shang", "Yamato", "Choson",
		                        "Roman", "Carthaginian", "Palmyran", "Macedonian"}) {
			const unsigned bit = 1u << index++;
			require(civ_allows_upgrade(civ, U::catapult_trireme) == bool(bit & 0x9553) &&
			        civ_allows_unit(civ, E::catapult_trireme) == bool(bit & 0x9553) &&
			        civ_allows_upgrade(civ, U::juggernaught) == bool(bit & 0x1553), civ);
		}
		const auto old = old_lang.civ_names;
		old_lang.civ_names = {"Egyptian", "Yamato", "Phoenician", "Greek", "Minoan"};
		World w; TestServer server;
		setup(w, server);
		auto &p = w.players[1]; auto &dev = p.development;
		const IdPoolRef owner(101,1);
		w.scn.owners[owner] = 1;
		p.res = Resources(4000, 4000, 4000, 0);
		dev.age = 4;
		w.add_building(E::town_center, 1, 6, 6);
		w.add_building(E::town_center, 2, 36, 36);
		for (int y = 11; y <= 20; ++y)
			for (int x = 6; x <= 30; ++x)
				w.t.set({Terrain::tile_id(TileType::water, 0)}, {0}, x, y, 1, 1);
		w.t.refresh_shores();
		w.add_building(E::dock, 1, 10, 10);
		auto &dock = find(w, E::dock, 1);
		auto order = [&](NetPkg &pkg) {
			WorldEvent ev(owner, WorldEventType::entity_task, std::get<EntityTask>(pkg.get_entity_mod().data));
			w.entity_task(ev);
		};
		auto research = [&](U u) {
			NetPkg pkg; pkg.entity_tech(dock.ref, EntityTaskType::upgrade, unsigned(u)); order(pkg);
		};
		auto train = [&](E type) {
			NetPkg pkg; pkg.entity_train(dock.ref, type); order(pkg);
		};
		auto wait = [&](unsigned seconds) {
			for (unsigned i=0; i < seconds * DEFAULT_TICKS_PER_SECOND; ++i) w.tick_strategy();
		};
		research(U::catapult_trireme);
		require(dev.jobs.empty() && dev.missing_upgrade(U::catapult_trireme) == U::trireme, "Tech 9 requires Trireme");
		dev.completed.set(U::war_galley); dev.completed.set(U::trireme);
		w.spawn_unit(E::warship, 1, 15, 14);
		auto &regular = find(w, E::warship, 1);
		train(E::catapult_trireme); train(E::juggernaught);
		research(U::juggernaught);
		require(dev.jobs.empty() && !w.production(dock.ref).queued && p.res.wood == 4000 &&
		        !ui::training_requirement(E::catapult_trireme, dev, "Egyptian").empty(),
		        "No direct heavy training or early unlock from Trireme");
		research(U::catapult_trireme);
		require(dev.technology_remaining(U::catapult_trireme) == 100 && p.res.wood == 3900 && p.res.food == 3700,
		        "Host charges for DAT 9 exactly once");
		wait(100);
		research(U::juggernaught);
		require(dev.jobs.empty() && dev.missing_upgrade(U::juggernaught) == U::engineering &&
		        ui::training_requirement(E::catapult_trireme, dev, "Egyptian").empty(), "Engineering gates DAT 25, not 9");
		train(E::catapult_trireme);
		require(w.production(dock.ref).seconds == 90 && p.res.wood == 3765 && p.res.gold == 3925,
		        "135 wood, 75 gold, 90 seconds for a separate Catapult Trireme");
		for (unsigned i = 0; i < 90 * DEFAULT_TICKS_PER_SECOND; ++i) w.tick_training();
		auto &ship = find(w, E::catapult_trireme, 1);
		const auto ref = ship.ref;
		require(ship.stats.maxhp == 120 && ship.stats.attack == 35 && ship.attack_range() == 9 &&
		        ship.reload_ms() == 5000 && std::abs(ship.movement_speed() - 1.35f) < .001f &&
		        ui::unit_card_look(ship.type, dev.completed).icon == 30 && is_boat(ship.type) && is_soldier(ship.type),
		        "DAT 250 is an independent ship with its own portrait and stats");
		ship.stats.hp -= 10;
		dev.completed.set(U::engineering);
		research(U::juggernaught);
		require(dev.technology_remaining(U::juggernaught) == 180 && p.res.wood == 2865 && p.res.food == 1700,
		        "Host charges 900 wood and 2000 food for DAT 25");
		wait(180);
		require(ship.ref == ref && ship.type == E::juggernaught && ship.stats.type == E::juggernaught &&
		        ship.stats.maxhp == 200 && ship.stats.hp == 190 && ship.stats.attack == 35 &&
		        ship.attack_range() == 12 && ui::unit_card_look(E::catapult_trireme, dev.completed).icon == 52,
		        "Only DAT 250 upgrades in place to 277, retaining wounds and gaining Engineering range");
		require(regular.type == E::warship && regular.stats.hp == 200 && regular.stats.attack == 12 &&
		        regular.attack_range() == 7 && regular.reload_ms() == 1800 && regular.movement_speed() == 1.75f &&
		        ui::unit_card_look(regular.type, dev.completed).icon == 26, "Ordinary Triremes keep their own stats and icon");
		train(E::catapult_trireme); train(E::warship);
		const auto file = (std::filesystem::temp_directory_path() / "deche-naval-tiers.deche").string();
		require(w.save_game(file), "Save separate naval tiers and queue");
		World resumed; resumed.s = &server;
		require(resumed.load_game(file), "Continue with both lines");
		std::filesystem::remove(file);
		for (unsigned i = 0; i < 150 * DEFAULT_TICKS_PER_SECOND; ++i) resumed.tick_training();
		unsigned regulars = 0, heavy = 0;
		for (auto &kv : resumed.entities) {
			const auto &e = kv.second;
			if (e.type == E::warship && e.stats.attack == 12) ++regulars;
			if (e.type == E::juggernaught && e.stats.maxhp == 200 && e.attack_range() == 12) ++heavy;
		}
		require(regulars == 2 && heavy == 2, "Continue and further training preserve both ship types");
		p.init.civ = 1;
		w.spawn_unit(E::catapult_trireme, 1, 18, 13);
		bool yamato = false;
		for (const auto &kv : w.entities) if (kv.second.x == 18 && kv.second.y == 13)
			yamato = kv.second.type == E::juggernaught && kv.second.stats.maxhp == 260;
		require(yamato, "Yamato bonus applies to final tier");
		ship.civ_tag = "Phoenician"; require(ship.reload_ms() == 2900, "Phoenician ship reload");
		ship.civ_tag = "Greek"; require(std::abs(ship.movement_speed() - 1.65f) < .001f, "Greek ship speed");
		p.init.civ = 4;
		const auto price = p.init.cost(E::catapult_trireme);
		require(price.wood == 94 && price.gold == 52, "Minoan ship discount includes gold");
		for (auto tier : {E::catapult_trireme, E::juggernaught}) {
			World sea; setup(sea, server);
			sea.scn.full_light = sea.scn.explored = false;
			sea.scn.fog_of_war = true;
			for (int y = 22; y <= 27; ++y)
				for (int x = 22; x <= 32; ++x)
					sea.t.set({Terrain::tile_id(TileType::water, 0)}, {0}, x, y, 1, 1);
			sea.add_unit(tier, 1, 24, 24);
			auto &attacker = find(sea, tier, 1);
			const bool heavy = tier == E::juggernaught;
			if (heavy) attacker.upgrades.set(U::engineering);
			else attacker.civ_tag = "Macedonian";
			sea.update_fog();
			const auto edge = 24 * sea.t.w + 24 + (heavy ? 15 : 12);
			require(sea.player_fog[1].at(edge) == 2 && sea.player_fog[1].at(edge + 1) != 2,
			        "Ship vision includes Engineering, not the Macedonian non-ranged bonus");
			sea.add_unit(E::warship, 2, 30, 24);
			sea.add_unit(E::trade_boat, 2, 30, 25);
			sea.add_unit(E::transport_boat, 2, 31, 25);
			auto &target = find(sea, E::warship, 2);
			auto &near = find(sea, E::trade_boat, 2);
			auto &far = find(sea, E::transport_boat, 2);
			require(attacker.task_attack(target), "Naval attack issued");
			sea.tick_entities();
			require(target.stats.hp + 35 == target.stats.maxhp && near.stats.hp < near.stats.maxhp &&
			        (far.stats.hp < far.stats.maxhp) == heavy, "DAT blast radii 1 and 1.5 distinguish the adjacent diagonal");
		}
		old_lang.civ_names = old;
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

	static void check_unit_vision_after_stone_research() {
		using E = EntityType;
		for (auto type : {E::slinger, E::scout, E::horse_archer, E::chariot, E::chariot_archer}) {
			World w; TestServer server; setup(w, server);
			w.scn.fog_of_war = true;
			w.add_unit(type, 1, 10, 10);
			auto &unit = find(w, type, 1);
			TechMask tech;
			for (int tier = 0; tier < 3; ++tier) {
				if (tier == 1) tech.set(Upgrade::stone);
				if (tier == 2) tech.set(Upgrade::siege_craft);
				unit.apply_upgrades(tech);
				w.update_fog();
				const auto &fog = w.player_fog[1];
				const int r = type == E::slinger ? 4 + tier : 7;
				const auto row = 10 * w.scn.width;
				require(fog.at(row + 10 + r) == 2 && fog.at(row + 11 + r) != 2,
				        "Stone research increases Slinger vision only, not mounted units");
			}
		}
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
					require(queue.queued && queue.units.front() == E::melee1,
					        "High starting age alone does not unlock unresearched swordsmen");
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
	// Build the expected tile mask from the scenario records, independently
	// of the game's conversion switch. These are the DAT wood-bearing IDs.
	static unsigned check_pc_forest(World &w) {
		const auto n = size_t(w.t.w) * w.t.h;
		std::vector<bool> expected(n), actual(n);
		for (const auto &o : w.campaign_data.objects) {
			const auto id = o.type;
			if (id == 56 || id == 113 || id == 114 || id == 121 || id == 129 ||
			    (id >= 134 && id <= 153) || id == 161 || (id >= 192 && id <= 195) ||
			    id == 197 || id == 198 || id == 203 || id == 226 ||
			    (id >= 365 && id <= 367) || (id >= 391 && id <= 393))
				expected.at(unsigned(o.y) * w.t.w + unsigned(o.x)) = true;
		}
		unsigned count = 0;
		for (const auto &kv : w.entities) {
			const auto &e = kv.second;
			const unsigned x = unsigned(std::round(e.x)), y = unsigned(std::round(e.y));
			const auto pos = y * w.t.w + x;
			if (is_tree(e.type)) {
				require(e.is_alive() && !actual.at(pos) && w.t.is_obstructed(x, y) &&
				        !is_water(Terrain::tile_type(w.t.tile_at(x, y))), "Unique, live forest tree on land");
				actual[pos] = true;
				++count;
			} else {
				const unsigned side = e.is_building() ? entity_info.at(unsigned(e.type)).size : 1u;
				for (unsigned j = 0; j < side; ++j) for (unsigned i = 0; i < side; ++i)
					expected.at((y + j - side / 2) * w.t.w + x + i - side / 2) = false;
			}
		}
		require(expected == actual, pc_maps[w.map_index].title);
		return count;
	}

	static void check_rome_wood(World &w) {
		// Original worker near the southern drop site, not an injected unit.
		Entity *worker = nullptr;
		std::vector<Entity *> targets;
		for (auto &kv : w.entities) {
			auto &e = kv.second;
			if (e.type == EntityType::villager && e.playerid == 1 &&
			    std::round(e.x) == 40 && std::round(e.y) == 197) worker = &e;
			if (is_soldier(e.type) && e.playerid)
				require(w.nearest_enemy(e, 12, &targets) == w.nearest_enemy(e, 12),
				        "Indexed combat chooses the same target as a full scan");
		}
		require(worker && !targets.empty() && targets.size() < 1000, "Rome combat excludes the forest");
		auto *tree = WorldView(w).try_get_alive(worker->x, worker->y, EntityType::grass_tree1);
		require(tree && tree->x == 41 && tree->y == 197 && worker->task_attack(*tree), "Chop a real Rome tree");
		const auto before = w.players[1].res.wood;
		for (int i = 0; i < 60 * DEFAULT_TICKS_PER_SECOND && w.players[1].res.wood == before; ++i)
			w.tick_entities();
		require(w.players[1].res.wood == before + 10 && worker->target_ref == tree->ref,
		        "Bank the wood and return to the same tree");
	}

	static void check_extra_start_modes() {
		using E = EntityType;
		using U = Upgrade;
		auto town_count = [](const World &w, unsigned pid, bool completed_only = false) {
			unsigned count = 0;
			for (const auto &kv : w.entities) {
				const auto &u = kv.second;
				count += u.type == E::town_center && u.playerid == pid && u.is_alive() &&
				         (!completed_only || !u.is_constructing());
			}
			return count;
		};
		for (unsigned map : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u}) {
			TestServer test;
			Server host(MatchMode::Offline);
			host.configure_match("", 1, 0, 1, 1, map);
			host.set_offline_start_ages(0, 5);
			auto &w = host.w;
			w.scn.width = w.scn.height = 72;
			w.scn.seed = 17 + map;
			setup(w, test, true);
			w.create_entities();
			for (unsigned i : {1u,2u}) {
				require(w.scn.age == 0 && w.players[i].development.age == 1 && w.players[i].res.wood == 200 &&
				        !town_count(w,i) && find(w,E::villager,i).is_alive() && w.can_found_nomad_center(i),
				        "Nomad starts both sides with villagers, Stone Age, no buildings and enough wood");
			}
			// Production AI, including pathfinding and funding, not a synthetic grant.
			for (unsigned tick = 0; tick < 65 * DEFAULT_TICKS_PER_SECOND && !town_count(w,2,true); ++tick)
				w.tick();
			require(town_count(w,2,true) == 1 && !w.can_found_nomad_center(2) && !town_count(w,1),
			        "Nomad CPU founds a single playable Town Center on each PC random map");
		}
		{
			TestServer test;
			Server host(MatchMode::Offline);
			host.set_offline_start_ages(0, 5);
			auto &w = host.w;
			setup(w,test,true);
			w.add_unit(E::villager,1,10,10);
			auto worker = find(w,E::villager,1).ref;
			const int initial_wood = w.players[1].res.wood;
			require(ui::build_requirement(E::town_center,w.development(1),1,std::vector<Entity>{},"",host.can_found_nomad_center(1)).empty(),
			        "Mobile build menu offers a Stone Age Town Center before founding");
			const auto file = (std::filesystem::temp_directory_path() / "deche-nomad-save.deche").string();
			require(w.save_game(file), "Save an unfounded Nomad settlement");
			Server resume(MatchMode::Offline);
			resume.set_offline_start_ages(5, 5);
			resume.w.s = &test;
			require(resume.w.load_game(file) && resume.can_found_nomad_center(1) &&
			        resume.development(1).age == 1, "Continue restores Nomad even after choosing Post-Iron for the next match");
			std::filesystem::remove(file);
			w.task_build(w.entities.at(worker),invalid_ref,E::town_center,15,15);
			require(town_count(w,1) == 1 && !w.can_found_nomad_center(1) &&
			        w.players[1].res.wood == initial_wood - w.players[1].init.cost(E::town_center).wood,
			        "Nomad founding pays the standard price and starts a construction site");
			w.players[1].res.wood += 200;
			w.task_build(w.entities.at(worker),invalid_ref,E::town_center,22,22);
			require(town_count(w,1) == 1 && !ui::build_requirement(E::town_center,w.development(1),1,std::vector<Entity>{},"",false).empty(),
			        "No simultaneous or free second Town Center; UI shows normal requirements again");
			require(w.save_game(file) && resume.w.load_game(file) && town_count(resume.w,1) == 1 &&
			        !town_count(resume.w,1,true) && !resume.can_found_nomad_center(1),
			        "Continue preserves a started foundation and blocks duplicate placement");
			for (unsigned j=0; j<75*DEFAULT_TICKS_PER_SECOND && !town_count(resume.w,1,true); ++j) resume.w.tick_entities();
			require(town_count(resume.w,1,true) == 1, "After Continue the saved villagers finish their normal paid foundation");
			for (unsigned j=0; j<75*DEFAULT_TICKS_PER_SECOND && !town_count(w,1,true); ++j) w.tick_entities();
			require(w.save_game(file) && resume.w.load_game(file) && !resume.can_found_nomad_center(1) &&
			        town_count(resume.w,1,true) == 1, "Continue keeps the completed settlement and construction limits");
			std::filesystem::remove(file);
		}
		{
			const auto saved = old_lang.civ_names;
			old_lang.civ_names = {"Assyrian", "Macedonian"};
			for (bool reverse : {false, true}) {
				TestServer test;
				Server host(MatchMode::Offline);
				host.set_offline_start_ages(reverse ? 4 : 5, reverse ? 5 : 4);
				auto &w = host.w;
				w.s = &test;
				w.scn.players.emplace_back("Human", 0, 1, Resources());
				w.scn.players.emplace_back("CPU", 1, 2, Resources());
				w.scn.players[2].type = PlayerType::cpu;
				w.scn.width = w.scn.height = 72;
				w.scn.type = TerrainType::flat;
				w.create_terrain();
				w.create_players();
				w.create_entities();
				const unsigned post = reverse ? 2 : 1, iron = reverse ? 1 : 2;
				const auto dev = w.development(post);
				const auto &civ = w.players[post].init.civilization();
				require(dev.age == 4 && dev.learned(U::tower) && dev.learned(U::wood) && dev.learned(U::wheel) == !reverse && !dev.gear &&
				        !dev.seconds && !w.development(iron).learned(U::tower) &&
				        w.players[post].res.wood == w.scn.res.wood,
				        "Post-Iron grants eligible research only to the selected side(s), not paid gear or extra resources");
				require(!dev.learned(reverse ? U::mysticism : U::engineering),
				        "Post-Iron respects the original civilization's disabled technology and lab restrictions");
				for (unsigned i = 0; i < unsigned(U::count); ++i) {
					const auto u = U(i);
					require(!dev.can_learn(u) || !civ_allows_upgrade(civ,u) || !civ_allows_unit(civ,lab_for(u)),
					        "Post-Iron completed the reachable dependency closure");
				}
				require(find(w,E::villager,post).has(U::wood) && find(w,E::town_center,post).has(U::tower),
				        "Free eligible research is in effect for starting villagers and buildings");
				const auto file = (std::filesystem::temp_directory_path() / "deche-post-iron-save.deche").string();
				require(w.save_game(file), "Save a mixed Iron/Post-Iron game");
				World again;
				again.s = &test;
				require(again.load_game(file) && again.development(post).learned(U::wood) &&
				        !again.development(iron).learned(U::wood), "Continue preserves Post-Iron research separately from age");
				std::filesystem::remove(file);
			}
			old_lang.civ_names = saved;
		}
		for (auto mode : {MatchMode::Online, MatchMode::Offline}) {
			TestServer test;
			Server host(mode);
			host.configure_match("",1,0,1,mode == MatchMode::Online ? 1 : 2);
			host.set_offline_start_ages(0,5);
			host.w.scn.age = 0;
			setup(host.w,test,true);
			require(!host.can_found_nomad_center(1) && !host.development(2).learned(U::wheel),
			        "Campaign or online cannot enable local Nomad/Post-Iron rules");
		}
		{
			// Follow the same local host + TCP client path that mobile Quick Game uses.
			Server host(MatchMode::Offline);
			host.configure_match("",1,0,1,1,3);
			host.set_offline_start_ages(0,5);
			constexpr unsigned port = 39875;
			struct Guard {
				Server &host;
				std::thread worker;
				~Guard() { host.close(); if (worker.joinable()) worker.join(); }
			} guard{host,std::thread([&] { host.mainloop(port,1,true); })};
			host.wait_active(true);
			Client client("Nomad test");
			client.start("127.0.0.1",port);
			for (unsigned i=0; i<200 && !client.is_joined(); ++i)
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			require(client.is_joined(), "Nomad local TCP client joins the lobby");
			client.send_players_resize(3);
			ScenarioSettings cfg;
			cfg.width = cfg.height = 72;
			cfg.age = 5; // The lobby age cannot override the local host setup.
			client.send_scn_vars(cfg);
			client.claim_player(1);
			client.send_ready(true);
			std::this_thread::sleep_for(std::chrono::milliseconds(80));
			client.send_start_game();
			GameView view;
			IdPoolRef worker = invalid_ref;
			for (unsigned i=0; i<200 && (!client.is_running() || worker==invalid_ref); ++i) {
				view.try_read(client.g);
				for (const auto &u : view.entities)
					if (u.playerid==1 && u.type==E::villager) { worker=u.ref; break; }
				if (!client.is_running() || worker==invalid_ref)
					std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			require(client.is_running() && worker!=invalid_ref && host.can_found_nomad_center(1) &&
			        host.development(1).age == 1, "Quick Game starts Nomad with the normal client");
			int x=0,y=0;
			{
				std::lock_guard<std::mutex> lk(host.w.m);
				const auto &u = host.w.entities.at(worker);
				for (int dy=-7; dy<=7 && !x; ++dy) for (int dx=-7; dx<=7; ++dx)
					if (host.w.can_place(E::town_center,int(u.x)+dx,int(u.y)+dy)) {
						x=int(u.x)+dx; y=int(u.y)+dy; break;
					}
			}
			require(x && y, "Nomad starts with a legal foundation site nearby");
			client.entity_build(worker,E::town_center,unsigned(x),unsigned(y));
			bool founded=false;
			for (unsigned i=0; i<100 && !founded; ++i) {
				view.try_read(client.g);
				for (const auto &u : view.entities) if (u.playerid==1 && u.type==E::town_center) { founded=true; break; }
				if (!founded) std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			require(founded && !host.can_found_nomad_center(1), "Standard mobile construction packet starts and shows the first Town Center");
			client.stop();
		}
		std::cout << "PASS: offline Nomad (10 classic maps, CPU building, UI construction and saves); eligible Post-Iron research\n";
	}
public:
	static void check_campaign_diplomacy(const std::string &root) {
		using E = EntityType;
		using S = CampaignStance;
		Server host(MatchMode::Offline);
		TestServer network;
		World &w = host.w;
		setup(w, network);
		w.scn.players.emplace_back("Third", 0, 3, Resources());
		w.scn.full_light = w.scn.explored = false;
		w.scn.fog_of_war = true;
		w.create_terrain();
		w.create_players();

		// Use Oppression's real asymmetric records on a controlled flat map.
		w.map_mode = 2;
		w.map_index = 52;
		Terrain pc;
		const unsigned side = pc_maps[w.map_index].size;
		pc.resize(side, side, 1, 4, false, TerrainType::flat);
		std::vector<uint8_t> tiles;
		w.campaign_loaded = pc.campaign_scenario(root, w.map_index, tiles, w.campaign_data, true);
		require(w.uses_campaign_stances(), "Offline campaign receives all diplomacy records");
		for (unsigned i = 1; i <= 3; ++i) w.players[i].init.team = w.scn.players[i].team = 1;
		WorldView view(w);
		require(view.is_allied(1,3) && !view.is_allied(3,1) && view.campaign_stance(3,1) == S::neutral &&
		        view.is_allied(2,3) && view.campaign_stance(3,2) == S::enemy, "One team number cannot encode Oppression");
		const auto rows = host.diplomacy_rows(3);
		require(rows[0].stance == S::neutral && rows[0].reciprocal == S::ally &&
		        rows[1].stance == S::enemy && rows[1].reciprocal == S::ally, "Display each side's actual stance");

		w.add_unit(E::villager, 1, 11, 10);
		w.add_unit(E::melee1, 2, 10, 12);
		w.add_unit(E::melee1, 3, 10, 10);
		auto &a = find(w, E::melee1, 2), &b = find(w, E::melee1, 3);
		require(!w.nearest_enemy(a, 6) && w.nearest_enemy(b, 6) == &a, "Ally cannot attack; enemy ignores nearer neutral worker");
		WorldEvent blocked(invalid_ref, WorldEventType::entity_task, EntityTask(EntityTaskType::infer, a.ref, b.ref));
		WorldEvent allowed(invalid_ref, WorldEventType::entity_task, EntityTask(EntityTaskType::infer, b.ref, a.ref));
		w.entity_task(blocked);
		w.entity_task(allowed);
		require(!a.is_attacking() && b.target_ref == a.ref, "Host checks ordered pair, not team or reverse relation");
		require(a.hit(view, b) && !a.is_attacking(), "An ally does not retaliate against a one-sided enemy");
		host.toggle_ally(3, 2);
		require(view.campaign_stance(3,2) == S::neutral && view.is_allied(2,3), "Only the issuing side changes");
		host.toggle_ally(3, 2);
		w.tick_entities();
		require(!b.is_attacking() && !w.nearest_enemy(b, -1), "Truce cancels attacks and neutral villagers are not targets");
		w.add_unit(E::archer, 1, 13, 10);
		auto &soldier = find(w, E::archer, 1);
		require(w.nearest_enemy(b, 6) == &soldier, "Nearby neutral military is a target");
		soldier.x = 32;
		require(!w.nearest_enemy(b, -1), "A global raid cannot target unseen neutral military");
		w.add_building(E::house, 1, 10, 7);
		require(w.nearest_enemy(b, 6) == &find(w, E::house, 1), "Neutral buildings in sight are targets");

		// Mutual A-B and B-C must not leak C's current sight to A.
		a.x = 26; a.y = 24;
		b.x = 40; b.y = 40;
		w.players[2].development.completed.set(Upgrade::writing);
		w.update_fog();
		w.update_fog();
		const size_t at = 40 * w.t.w + 40;
		require(w.player_fog[2][at] == 2 && w.player_fog[1][at] == 0, "Writing shares only directly allied sight");
		host.toggle_ally(3, 2);
		require(w.player_fog[2][at] != 2 && w.players[3].init.team == 1 && w.scn.players[3].team == 1,
		        "Breaking a mutual alliance removes sight without rewriting teams");
		host.toggle_ally(3, 2); // now neutral instead of the original enemy
		const auto file = (std::filesystem::temp_directory_path() / "deche-campaign-diplomacy.deche").string();
		require(w.save_game(file), "Save campaign decisions");
		std::ifstream in(file, std::ios::binary);
		std::string bytes((std::istreambuf_iterator<char>(in)), {});
		in.close();
		World restored; restored.s = &network;
		require(restored.load_game(file) && World::valid_offline_save(bytes) &&
		        WorldView(restored).campaign_stance(3,2) == S::neutral && WorldView(restored).is_allied(2,3),
		        "Resume the saved relations without requiring PC files");
		std::filesystem::remove(file);
		const auto tag = bytes.find("DCD1");
		require(tag != std::string::npos && bytes.size() >= tag + 68, "Bounded campaign diplomacy extension");
		const auto legacy = bytes.substr(0, tag);
		const auto payload = bytes.substr(tag, 68);
		require(!World::valid_offline_save(legacy + payload + payload) &&
		        !World::valid_offline_save(legacy + payload.substr(0,67)), "Reject duplicate or truncated diplomacy");
		bytes[tag + 4] = 2;
		require(!World::valid_offline_save(bytes), "Reject invalid stance in a file selected for import");
		std::istringstream old(legacy, std::ios::binary | std::ios::in);
		require(restored.read_save(old, true) && !restored.uses_campaign_stances() && WorldView(restored).is_allied(3,2),
		        "Old saves clear stale matrix data and keep their original teams");

		World online(MatchMode::Online);
		setup(online, network);
		online.map_mode = 2;
		online.campaign_data = w.campaign_data;
		online.campaign_loaded = true;
		require(!WorldView(online).campaign_stance(1,2) && !WorldView(online).is_allied(1,2),
		        "Online matches ignore even a complete campaign matrix");
		w.map_mode = 0;
		require(!view.campaign_stance(3,2) && view.is_allied(3,2), "Terrain-only matches retain team semantics");
	}

	static void check_discoveries_and_syracuse(const std::string &root) {
		using E = EntityType;
		auto start = [&](World &w, TestServer &test, unsigned index) {
			w.s = &test;
			w.game_root = root;
			w.map_index = index;
			w.map_mode = 2;
			w.scn.width = w.scn.height = pc_maps[index].size;
			w.scn.players.emplace_back("Human", 0,1,Resources());
			w.scn.players.emplace_back("Rival", 0,2,Resources());
			w.create_terrain();
			w.create_players();
			w.create_entities();
			require(w.campaign_loaded, "Original CPN/CPX initializes without synthetic placeholders");
		};
		auto sites = [&](World &w) {
			std::vector<Entity *> out;
			for (auto &kv : w.entities) if (kv.second.type == E::discovery_site) out.push_back(&kv.second);
			std::sort(out.begin(),out.end(),[](auto a,auto b) { return a->x < b->x; });
			return out;
		};
		auto visit = [](World &w, Entity &site, Entity &agent) {
			agent.x = site.x + .9f; agent.y = site.y;
			w.tick_players();
		};
		const auto dir = std::filesystem::temp_directory_path();
		{
			TestServer test;
			World w;
			start(w,test,2);
			auto all = sites(w);
			require(all.size()==5, "Original PC scenario has exactly five fixed white-horse sites");
			for (auto *site : all)
				require(site->playerid == Player::gaia && !site->task_move(site->x+1,site->y),
				        "Discovery sites remain Gaia and cannot be moved");
			auto &scout = find(w,E::scout,2);
			auto &villager = find(w,E::villager,1);
			villager.x = all[0]->x+1.1f; villager.y = all[0]->y;
			w.tick_players();
			require(!(unsigned(all[0]->subimage) & 2u), "Merely seeing the white horse is not finding it");
			visit(w,*all[0],scout);
			visit(w,*all[0],villager);
			w.tick_entities();
			all[0]->imgtick(1);
			NetPkg packet;
			packet.set_entity_update(*all[0]);
			require(unsigned(all[0]->subimage) == 6u && all[0]->playerid == Player::gaia &&
			        std::get<EntityView>(packet.get_entity_mod().data).subimage == 6u,
			        "Independent flags from both sides travel through the original game-view packet");
			for (unsigned i=1; i<4; ++i) visit(w,*all[i],villager);
			w.update_objectives();
			require(!w.gameover && unsigned(all[0]->subimage)==6u && all[0]->playerid==Player::gaia,
			        "Four sites are insufficient; flags neither reset nor turn into owned relics");
			const auto path = (dir / "deche-pc-discoveries-reload.deche").string();
			require(w.save_game(path), "Save after finding four sites");
			World loaded;
			loaded.s = &test;
			require(loaded.load_game(path), "Continue Discoveries using its original save layout");
			auto after=sites(loaded);
			require(after.size()==5 && unsigned(after[0]->subimage)==6u && unsigned(after[3]->subimage)==2u,
			        "All discovery flags survive Continue, including shared ones");
			visit(loaded,*after[4],find(loaded,E::villager,1));
			require(loaded.gameover && test.winner==loaded.players[1].init.team,
			        "The first side with all five discoveries wins immediately");
			World rival;
			rival.s=&test;
			require(rival.load_game(path), "Reopen four-vs-one discovery game");
			after=sites(rival);
			for (auto *site:after) visit(rival,*site,find(rival,E::scout,2));
			require(rival.gameover && test.winner==rival.players[2].init.team,
			        "The Libyan scout can independently win the same race");
			auto import_ok = [&] {
				std::ifstream in(path, std::ios::binary);
				const std::string bytes(std::istreambuf_iterator<char>(in), {});
				return World::valid_offline_save(bytes);
			};
			require(import_ok(), "Valid discovery flags pass imported-save validation");
			for (float corrupt : {-2.f, 1.f, 2.5f, 8.f, std::numeric_limits<float>::quiet_NaN()}) {
				all[0]->subimage = corrupt;
				require(w.save_game(path), "Write malformed discovery flag fixture");
				require(!import_ok(), "Invalid fractional, out-of-roster or nonfinite flags must not import");
			}
			std::filesystem::remove(path);
		}
		{
			TestServer test;
			World w;
			start(w,test,14);
			std::vector<Entity *> born_legions;
			unsigned flags=0, nonroman=0;
			for (auto &kv:w.entities) {
				auto &u=kv.second;
				if (u.type==E::syracuse_forum_flag) ++flags;
				if (u.type!=E::campaign_legion) continue;
				if (u.playerid!=1) { ++nonroman; continue; }
				born_legions.push_back(&u);
				require(u.stats.maxhp==160 && u.stats.attack==13 && u.img_info().slp_alive==(io::DrsId)436 &&
				        u.img_info().slp_decay==(io::DrsId)394, "Authored legion retains native tier, stats and art");
			}
			require(born_legions.size()==6 && flags==2 && nonroman==22 && !w.players[1].development.learned(Upgrade::legion),
			        "Syracuse imports six Roman Legions, 22 opposing Legions and the original two forum flags");
			for (unsigned i=0;i<born_legions.size();++i) { born_legions[i]->x=74.f+i; born_legions[i]->y=31; }
			w.spawn_unit(E::swordsman,1,85,35); // ordinary, in the forum
			w.players[1].development.completed.set(Upgrade::legion);
			for (int i=0;i<3;++i) w.spawn_unit(E::swordsman,1,float(85+i),37);
			w.spawn_unit(E::swordsman,1,94,48); // tenth eligible, outside the forum
			w.tick_players();
			require(!w.gameover, "Nine Legions plus an ordinary swordsman do not win Syracuse");
			const auto path = (dir / "deche-pc-syracuse-reload.deche").string();
			require(w.save_game(path), "Save before the last Legion enters");
			for (bool protect : {true,false}) {
				World loaded;
				loaded.s=&test;
				require(loaded.load_game(path), "Continue authored Syracuse");
				Entity &old_man=find(loaded,E::hero_archimedes,3);
				Entity *tenth=nullptr;
				for (auto &kv:loaded.entities) {
					auto &u=kv.second;
					if (u.type==E::swordsman && u.playerid==1 && u.x==94 && u.y==48) tenth=&u;
				}
				require(tenth && tenth->has(Upgrade::legion), "Trained Legion tier survives Continue");
				tenth->x=93;
				tenth->state=EntityState::garrisoned;
				loaded.tick_players();
				require(!loaded.gameover, "A Legion riding a ship in the zone does not occupy the forum");
				tenth->state=EntityState::alive;
				if (protect) {
					loaded.players[3].lost_entity(old_man.ref,false);
					old_man.playerid=1;
					loaded.players[1].new_entity(old_man);
				} else old_man.die();
				loaded.tick_players();
				require(loaded.gameover && test.winner==(protect ? loaded.players[1].init.team : 0),
				        "Ten Legions at inclusive forum boundary win only with Archimedes alive; conversion is not death");
			}
			std::filesystem::remove(path);
		}
		for (unsigned index : {2u,14u}) {
			TestServer test;
			World network(MatchMode::Online);
			start(network,test,index);
			require(std::none_of(network.entities.begin(),network.entities.end(),[](const auto &kv) {
				const auto t = kv.second.type;
				return t==E::discovery_site || t==E::campaign_legion || t==E::syracuse_forum_flag;
			}), "Online SCN loading keeps existing actors, not offline-only goal types");
			World terrain_only(MatchMode::Offline);
			terrain_only.game_root = root;
			terrain_only.map_index = index;
			terrain_only.scn.width = terrain_only.scn.height = pc_maps[index].size;
			setup(terrain_only,test);
			terrain_only.create_entities();
			require(std::none_of(terrain_only.entities.begin(),terrain_only.entities.end(),[](const auto &kv) {
				const auto t = kv.second.type;
				return t==E::discovery_site || t==E::campaign_legion || t==E::syracuse_forum_flag;
			}), "Terrain-only loading of these maps does not instantiate authored objective actors");
		}
		io::DRS graphics((std::filesystem::path(root) / "data/graphics.drs").string());
		for (unsigned id : {246u,394u,436u,459u,460u})
			require(!graphics.open_slp((io::DrsId)id).frames.empty(), "Original white horse, flags and Legion graphics decode");
		std::cout << "PASS: original Discoveries and Syracuse objectives, flags, native Legions and Continue\n";
	}
	static void check_campaign_rosters(const std::string &root) {
		check_campaign_diplomacy(root);
		// Independent inventory of the original 64 mission object blocks:
		// highest owner with an authored piece, excluding scenario markers.
		constexpr unsigned last_owner[] = {
			1,1,2,1,2,2,4,2,2,2,4,2,7,2,4,3,2,5,4,5,5,3,4,4,5,4,5,4,4,3,2,4,
			2,3,3,4,4,5,4,3,4,4,2,8,5,3,7,2,2,4,4,2,3,3,2,2,2,3,4,1,2,3,2,3,
		};
		static_assert(std::size(last_owner) == pc_map_count);
		unsigned fish = 0, boats = 0, rome_trees = 0;
		uint64_t relation_hash = 14695981039346656037ull;
		std::array<unsigned,4> counts{};
		unsigned asymmetric = 0;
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
				require(w.uses_campaign_stances() && w.t.players == w.players.size(), pc_maps[map].title);
				if (lobby_count == 3) for (unsigned a = 1; a <= 8; ++a) for (unsigned b = 1; b <= 8; ++b) {
					if (a == b) continue;
					const uint8_t rel = w.campaign_data.players[a-1].diplomacy[b-1];
					relation_hash = (relation_hash ^ rel) * 1099511628211ull;
					if (a >= w.players.size() || b >= w.players.size()) continue;
					++counts.at(rel);
					asymmetric += a < b && rel != w.campaign_data.players[b-1].diplomacy[a-1];
					require(WorldView(w).is_allied(a,b) == (rel == 0), pc_maps[map].title);
				}
				// Independent CPN inventory: the 64 maps place 1,646 fishing
				// grounds and 381 ships. A transposed map strands half of them.
				if (lobby_count == 3) for (const auto &kv : w.entities) {
					const auto &e = kv.second;
					if (e.type != EntityType::fish && !is_boat(e.type)) continue;
					const int x = int(std::round(e.x)), y = int(std::round(e.y));
					require(is_water(Terrain::tile_type(w.t.tile_at(x, y))), pc_maps[map].title);
					if (e.type == EntityType::fish) ++fish;
					else if (e.type != EntityType::hero_cleopatra) ++boats; // The unique barge has its own fixture.
				}
				const auto tree_count = check_pc_forest(w);
				if (map == 12 && lobby_count == 3) {
					rome_trees = tree_count;
					require(rome_trees > 8800, "Birth of Rome restores its large PC forest");
					check_rome_wood(w);
					// The original lobby was smaller than the seven authored players.
					// Terrain and scenario counts must agree for a real export/import.
					const auto save = (std::filesystem::temp_directory_path() / "deche-rome-diplomacy.deche").string();
					require(w.save_game(save), "Save Birth of Rome with restored PC roster");
					std::ifstream stream(save, std::ios::binary);
					std::string slot((std::istreambuf_iterator<char>(stream)), {});
					stream.close();
					std::filesystem::remove(save);
					require(World::valid_offline_save(slot), "Original seven-player campaign can be imported");
				}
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
		// Independent FNV-1a from the off-diagonal entries of the editor's
		// 16x16 little-endian matrix, NOT the compact player rows we read.
		require(relation_hash == 0x08ec6e1b85e217daull && counts[0] == 269 && counts[1] == 96 &&
		        counts[3] == 243 && asymmetric == 17, "All 64 PC diplomacy tables and 608 live directed relations");
		require(fish == 1646 && boats == 381, "All authored fishing grounds and ships are on water");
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
			auto received_forest = [&] {
				return view.entities.size() >= rome_trees &&
				       std::count_if(view.entities.begin(), view.entities.end(),
				                     [](const Entity &e) { return is_tree(e.type); }) == rome_trees;
			};
			for (int i = 0; i < 200; ++i) {
				view.try_read(client.g);
				if (client.is_running() && view.players.size() == 8 && received_forest()) break;
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			require(client.is_running() && view.players.size() == 8 && received_forest(),
			        "Offline client receives the full campaign roster and all Rome trees");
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
	static void check_campaign_heroes(const std::string &root) {
		using E = EntityType;
		static_assert(unsigned(E::hero_perseus) == unsigned(E::stormbilly) + 1);
		// Independently recorded from all 64 original SCN object lists (mission, PC ID, owner, count).
		constexpr struct { unsigned map, id, owner, count; E type; } expected[] = {
			{14,382,3,1,E::hero_archimedes}, {18,376,1,1,E::hero_caesar},
			{19,376,1,1,E::hero_caesar}, {20,376,1,1,E::hero_caesar},
			{20,381,4,1,E::hero_vercingetorix}, {21,376,1,1,E::hero_caesar},
			{22,377,3,1,E::hero_cleopatra}, {27,375,1,1,E::hero_hannibal},
			{34,62,1,1,E::hero_alexander}, {34,233,2,1,E::hero_hector},
			{36,227,2,1,E::hero_jason}, {36,229,2,1,E::hero_invisible_demon},
			{36,239,1,1,E::hero_12}, {37,63,5,1,E::hero_xerxes},
			{42,62,2,1,E::hero_alexander}, {47,58,1,1,E::hero_perseus},
			{47,63,2,1,E::hero_xerxes}, {47,228,1,3,E::hero_blind_priest},
			{48,58,2,1,E::hero_perseus},
		};
		unsigned total = 0, catapult_ships = 0, juggernauts = 0;
		for (unsigned id = 0; id < pc_map_count; ++id) {
			TestServer host;
			World w;
			w.s = &host;
			w.game_root = root;
			w.map_index = id;
			w.map_mode = 2;
			w.scn.width = w.scn.height = pc_maps[id].size;
			w.scn.players.emplace_back("Player", 0, 1, Resources());
			w.scn.players.emplace_back("CPU", 0, 2, Resources());
			w.create_terrain();
			w.create_players();
			w.create_entities();
			// The PC rosters include both siege ship tiers, even before research.
			for (const auto &obj : w.campaign_data.objects) {
				if (obj.type != 250 && obj.type != 277) continue;
				bool found = false;
				for (const auto &kv : w.entities) {
					const auto &e = kv.second;
					if (e.playerid == obj.player && e.type == (obj.type == 250 ? E::catapult_trireme : E::juggernaught) &&
					    std::fabs(e.x - std::max(0.f, obj.x - .5f)) < .01f &&
					    std::fabs(e.y - std::max(0.f, obj.y - .5f)) < .01f) { found = true; break; }
				}
				require(found, "Authored ship keeps its tier, owner and position");
				obj.type == 250 ? ++catapult_ships : ++juggernauts;
			}
			unsigned expected_count = 0, actual_count = 0;
			for (const auto &kv : w.entities) if (is_campaign_hero(kv.second.type)) ++actual_count;
			for (const auto &entry : expected) {
				if (entry.map != id) continue;
				unsigned count = 0;
				for (auto &kv : w.entities) {
					auto &e = kv.second;
					if (e.type != entry.type || e.playerid != entry.owner) continue;
					bool authored = false;
					for (const auto &obj : w.campaign_data.objects)
						if (obj.type == entry.id && obj.player == entry.owner &&
						    std::fabs(e.x - std::max(0.f, obj.x - .5f)) < .01f &&
						    std::fabs(e.y - std::max(0.f, obj.y - .5f)) < .01f) authored = true;
					require(authored, "Hero keeps its exact original owner, position and identity");
					if (e.type == E::hero_caesar) {
						require(e.stats.hp == 350 && e.stats.attack == 15 && e.movement_speed() == 2.5f &&
						        e.melee_armor() == 5 && e.pierce_armor() == 2, "Original Caesar DAT stats");
					} else if (e.type == E::hero_cleopatra) {
						require(is_boat(e.type) && e.stats.hp == 500 && e.stats.attack == 60 &&
						        e.attack_range() == 10 && e.reload_ms() == 3000, "Barge retains its original naval role");
					} else if (e.type == E::hero_blind_priest) {
						require(e.attack_range() == 2 && e.movement_speed() == 0 && !e.task_move(e.x + 1,e.y),
						        "Blind Lame Priest converts locally without walking or revealing fog");
					} else if (e.type == E::hero_archimedes) {
						require(e.stats.attack == 0 && e.movement_speed() == 1 &&
						        !is_soldier(e.type), "Archimedes remains a mobile noncombatant");
					}
					++count;
				}
				require(count == entry.count, pc_maps[id].title);
				expected_count += entry.count;
			}
			require(actual_count == expected_count, pc_maps[id].title);
			total += actual_count;
			if (id == 20) {
				auto file = (std::filesystem::path(root) / "campaign-hero-save.bin").string();
				require(w.save_game(file), "Save distinct authored heroes");
				World resumed;
				resumed.s = &host;
				require(resumed.load_game(file), "Reload distinct authored heroes");
				require(find(resumed, E::hero_caesar, 1).stats.hp == 350 &&
				        find(resumed, E::hero_vercingetorix, 4).stats.hp == 350,
				        "Existing save format preserves hero identity and allegiance");
				std::filesystem::remove(file);
			}
		}
		require(catapult_ships == 33 && juggernauts == 15, "All 48 PC siege ships across the 64 rosters");
		require(total == 21 && campaign::hero_count == 13, "All 21 authored placements and 13 distinct heroes present");
		{
			// Exercise the behavior, not only the original template numbers.
			TestServer host;
			World w;
			setup(w, host);
			w.add_unit(E::hero_blind_priest, 1, 10, 10);
			w.add_unit(E::hero_archimedes, 1, 11, 10);
			w.add_unit(E::melee1, 2, 11, 11);
			w.add_unit(E::melee1, 2, 20, 20);
			auto &blind = find(w, E::hero_blind_priest, 1);
			auto &archimedes = find(w, E::hero_archimedes, 1);
			WorldView wv(w);
			auto *foe = wv.try_get_alive(11, 11, E::melee1);
			auto *far = wv.try_get_alive(20, 20, E::melee1);
			require(foe && far, "Fixture selects near and far foes by coordinates, not pool order");
			require(archimedes.task_move(12,10) && !archimedes.task_attack(*foe),
			        "Archimedes accepts movement and rejects attack commands");
			require(!blind.task_attack(*far), "Blind priest does not chase distant targets");
			require(blind.task_attack(*foe), "Blind priest accepts an enemy within reach");
			for (unsigned i = 0; i < 3 && foe->playerid == 2; ++i) foe->hit(wv, blind);
			require(foe->playerid == 1 && foe->stats.hp == foe->stats.maxhp,
			        "Blind priest converts a nearby foe rather than dealing damage");
		}
		io::DRS graphics((std::filesystem::path(root) / "data/graphics.drs").string());
		io::DRS expansion((std::filesystem::path(root) / "data2/graphics.drs").string());
		auto frames = [&](int id) {
			const auto slp = (io::DrsId)id;
			return (expansion.contains(slp, io::DrsKind::slp) ? expansion : graphics).open_slp(slp).frames.size();
		};
		for (const auto &h : campaign::pc_heroes) {
			for (const auto &sprite : {h.idle,h.walk,h.fire,h.die,h.decay}) {
				if (sprite.slp < 0 || h.type == E::hero_cleopatra) continue;
				require(frames(sprite.slp) == 5 * sprite.frames, "Original campaign hero SLP shape");
			}
		}
		require(frames(693) == 9 && frames(695) == 9 && frames(584) == 81 && frames(264) == 10,
		        "Original Cleopatra barge hull, trim, sail and explosion SLP shapes");
		std::cout << "PASS: 13 original PC campaign heroes, 21 placements, owner/stats, authored save and original DRS frames\n";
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
	static void check_standard_wonders(const std::string &root) {
		using E = EntityType;
		const auto path = (std::filesystem::temp_directory_path() / "standard-wonders.deche").string();
		const auto file_bytes = [&] {
			std::ifstream in(path, std::ios::binary);
			return std::string(std::istreambuf_iterator<char>(in), {});
		};
		for (unsigned id : {15u, 16u}) {
			TestServer host; World w;
			w.s = &host; w.game_root = root; w.map_mode = 2; w.map_index = id;
			w.scn.width = w.scn.height = pc_maps[id].size;
			for (unsigned p = 1; p <= 8; ++p) w.scn.players.emplace_back("Player", 0, p, Resources());
			w.create_terrain(); w.create_players(); w.create_entities();
			const auto *rule = campaign::rule(id);
			require(w.standard_wonders && rule && rule->applies_to(w.campaign_briefing) &&
			        !rule->applies_to(w.campaign_data.instructions) && !rule->winner({w.entities,w.players}),
			        "Fresh Metaurus/Zama rules cannot collide with either old PC briefing");
			for (unsigned p = 2; p <= (id == 15 ? 3u : 2u); ++p) {
				require(!rule->winner({w.entities,w.players}), "Every original enemy must fall");
				for (auto &kv : w.entities) if (kv.second.playerid == p) kv.second.die();
				w.add_unit(E::transport_boat, p, 17, 18);
				w.add_unit(E::fishing_boat, p, 18, 18);
				w.add_unit(E::trade_boat, p, 19, 18);
				w.add_building(E::wall, p, 21, 18);
			}
			require(rule->winner({w.entities,w.players}) == 1, "Standard conquest ignores utility ships and walls");

			// Match the old v4 state: original briefing, one team countdown,
			// no individual Wonder clock. Do not convert 73 seconds to years.
			w.standard_wonders = false;
			w.campaign_briefing = w.campaign_data.instructions;
			w.add_building(E::wonder, 1, 11, 11);
			find(w, E::wonder, 1).work_credit = 0;
			w.wonder_team = w.players[1].init.team; w.wonder_ticks = 73;
			require(w.save_game(path), "Write legacy Standard countdown");
			World old; old.s = &host;
			require(old.load_game(path) && !old.standard_wonders && old.wonder_ticks == 73,
			        "Retain legacy timer and briefing");
			old.update_objectives();
			require(!old.gameover && old.wonder_ticks == 72 && !old.wonder_years, "Legacy timer keeps counting in seconds");
		}

		const auto prepare = [&](World &w, TestServer &host) {
			setup(w, host);
			w.map_mode = 2; w.map_index = 16;
			w.campaign_loaded = w.campaign_has_enemies = w.standard_wonders = true;
			w.campaign_briefing = campaign::rule(16)->en;
			w.add_building(E::town_center, 1, 8, 8);
			w.add_building(E::town_center, 2, 46, 46);
		};
		const auto step = [](World &w, unsigned n) {
			for (unsigned i = 0; i < n && !w.gameover; ++i) w.tick_strategy();
		};
		const auto site = [](World &w, unsigned x) -> Entity & {
			for (auto &kv : w.entities)
				if (kv.second.type == E::wonder && kv.second.x == x && kv.second.is_alive()) return kv.second;
			throw std::runtime_error("Missing active Wonder");
		};
		TestServer host; World w;
		prepare(w, host);
		const auto ref = w.spawn_building(E::wonder, 1, 16, 16);
		step(w, 2 * DEFAULT_TICKS_PER_SECOND);
		auto &a = w.entities.at(ref);
		require(!a.work_credit && !w.wonder_years, "Foundation has no timer");
		w.add_unit(E::builder, 1, 15, 16);
		a.build_ticks = pc::wonder.seconds * DEFAULT_TICKS_PER_SECOND - 1;
		a.stats.hp = a.stats.maxhp - 1;
		WorldView view(w);
		require(a.hit(view, find(w,E::builder,1)) && !a.is_constructing(), "Finish construction through normal build action");
		w.tick_strategy();
		require(w.wonder_years == 2000 && w.wonder_ticks == 1000 && a.work_credit == 30000,
		        "Time starts on completion, not initial placement");
		w.set_gamespeed(2);
		step(w, 15);
		require(w.wonder_years == 1999, "One year elapses in 15 simulation ticks at slow speed");
		w.add_building(E::wonder, 1, 25, 16);
		w.set_gamespeed(12);
		step(w, 15);
		require(w.wonder_years == 1998, "One year still elapses in 15 ticks at fast speed");
		w.add_building(E::wonder, 2, 34, 16);
		step(w, 80);
		require(w.save_game(path) && World::valid_offline_save(file_bytes()), "Valid independent timers round-trip");
		World load; load.s = &host;
		require(load.load_game(path) && load.standard_wonders && load.wonder_sites.size() == 3 &&
		        site(load,16).work_credit == 29890 && site(load,25).work_credit == 29905 &&
		        site(load,34).work_credit == 29920, "Continue remaps and preserves staggered same-team and opposing Wonders");
		site(load,16).die(); load.tick_strategy();
		require(load.wonder_sites.size() == 2 && load.wonder_team == 1 && site(load,25).work_credit == 29904,
		        "Destroy only the leader without resetting its teammate");
		site(load,25).die(); load.tick_strategy();
		require(load.wonder_team == 2 && site(load,34).work_credit == 29918,
		        "An opposing Wonder keeps full elapsed progress");
		load.add_building(E::wonder, 1, 16, 16);
		require(site(load,16).work_credit == 30000, "Rebuilding on the same tile does not inherit time");
		step(load, 29917);
		require(!load.gameover && load.wonder_years == 1 && site(load,34).work_credit == 1 &&
		        load.save_game(path), "Save exactly one simulation tick before expiry");
		struct Paused : IServer {
			World &world;
			mutable unsigned polls = 0;
			explicit Paused(World &w) : world(w) {}
			bool is_running() const noexcept override { world.running = false; return ++polls <= 4; }
			void close() override {}
			void broadcast(NetPkg &, bool = true) override {}
		};
		World last;
		Paused pause(last);
		last.load_path = path;
		last.eventloop(pause, nullptr);
		require(!last.gameover && pause.polls == 5 && site(last,34).work_credit == 1 &&
		        last.strategy_ticks == load.strategy_ticks, "Paused real server frames cannot spend simulation time");
		last.s = &host; last.running = true; last.tick();
		require(last.gameover && host.winner == 2, "Next simulation tick resolves the surviving Wonder");
		site(load,34).work_credit = pc::wonder_duration + 1;
		require(load.save_game(path) && !World::valid_offline_save(file_bytes()), "Reject an out-of-range imported clock");
		std::filesystem::remove(path);

		for (const bool rival : {false, true}) {
			TestServer draw; World same;
			prepare(same, draw);
			same.add_building(E::wonder, 1, 16, 16);
			same.add_building(E::wonder, rival ? 2 : 1, 25, 16);
			step(same, pc::wonder_duration - 1);
			require(!same.gameover && same.wonder_years == 1, "A Wonder cannot win early");
			same.tick_strategy();
			require(same.gameover && same.drawn == rival && draw.winner == (rival ? 0u : 1u),
			        "Same-tick finishes draw for opponents, win for teammates");
		}
		std::cout << "PASS: Standard Metaurus/Zama conquest, 2000-year independent Wonders, pause, speed, legacy and last-tick Continue\n";
	}

	static void check_authored_conquest(const std::string &root) {
		for (const auto row : {std::pair{30u,2u}, {39u,3u}, {45u,3u}, {54u,2u}, {61u,3u}}) {
			World w; TestServer server;
			w.s = &server; w.game_root = root; w.map_index = row.first; w.map_mode = 2;
			w.scn.width = w.scn.height = pc_maps[row.first].size;
			for (unsigned p = 1; p <= 8; ++p) w.scn.players.emplace_back("Player", 0, p, Resources());
			w.create_terrain(); w.create_players(); w.create_entities();
			const auto *rule = campaign::rule(row.first);
			require(w.campaign_loaded && rule && w.players.size() == row.second + 1 &&
			        rule->applies_to(w.campaign_briefing) && !rule->winner({w.entities, w.players}), pc_maps[row.first].title);
			w.add_building(EntityType::wonder, 1, 10,10);
			w.update_objectives();
			require(!w.wonder_ticks && !rule->winner({w.entities, w.players}), "Global conquest is not a wonder victory");
			for (unsigned p = 2; p <= row.second; ++p) {
				require(w.players[p].alive && !rule->winner({w.entities, w.players}), "All authored rivals must be alive before elimination");
				for (auto &kv : w.entities)
					if (kv.second.playerid == p) kv.second.die();
				w.add_unit(EntityType::fishing_boat, p, 15,15);
				w.add_unit(EntityType::transport_boat, p, 15,16);
				w.add_building(EntityType::wall, p, 16,16);
				w.add_objective(EntityType::ruins, p, 17,17);
			}
			require(rule->winner({w.entities, w.players}) == 1,
			        "Noncombat ships, walls and ruins do not prevent PC conquest");
		}
	}

	static void check_xenophon_contact(const std::string &root) {
		using E = EntityType;
		TestServer host;
		World w;
		w.s = &host; w.game_root = root; w.map_index = campaign::xenophon_map; w.map_mode = 2;
		w.scn.width = w.scn.height = pc_maps[w.map_index].size;
		for (unsigned p = 1; p <= 8; ++p) w.scn.players.emplace_back("Player", 0, p, Resources());
		w.create_terrain(); w.create_players(); w.create_entities();
		const auto original = [](World &world, uint32_t uid) -> Entity & {
			return world.entities.at(world.campaign_entity_ids.at(uid));
		};
		const auto &center = original(w, campaign::xenophon_center);
		auto &wagon = original(w, campaign::xenophon_wagon);
		require(w.campaign_loaded && w.campaign_entity_ids.size() == 2 && center.playerid == 1 && wagon.playerid == 0,
		        "Xenophon starts with the actual PC Government Center and neutral artifact");
		WorldView view(w);
		const auto routes_to = [](WorldView &v, float x, float y, const Entity &dest) {
			Entity probe(invalid_ref, E::artifact, 1, x, y);
			return campaign::footprint_approach(v, probe, dest).has_value();
		};
		auto send = [](World &world, EntityTask task) {
			WorldEvent ev(invalid_ref, WorldEventType::entity_task, task);
			world.entity_task(ev);
		};
		auto move = [&](World &world, IdPoolRef who, int x, int y) {
			EntityTask cmd(EntityTaskType::move, who, invalid_ref);
			cmd.x = float(x); cmd.y = float(y); send(world, cmd);
		};
		auto approach = [&](World &world, Entity &artifact, const Entity &building) {
			send(world, EntityTask(EntityTaskType::infer, artifact.ref, building.ref));
			require(artifact.state == EntityState::moving, "The normal Government tap produces an approach order");
			for (unsigned i = 0; i < 80 * DEFAULT_TICKS_PER_SECOND &&
			                     !campaign::footprint_contact(artifact.x, artifact.y, building); ++i) {
				world.tick_entities();
				world.tick_players();
			}
			require(campaign::footprint_contact(artifact.x, artifact.y, building),
			        "Actual pathing reaches the building footprint, not just an approximate circle");
		};
		const int cx = int(std::round(center.x)), cy = int(std::round(center.y));
		int lx = -1, ly = -1, wx = -1, wy = -1;
		for (int r = 3; r <= 25 && lx < 0; ++r)
			for (int dy = -r; dy <= r && lx < 0; ++dy)
				for (int dx = -r; dx <= r && lx < 0; ++dx) {
					if (std::max(std::abs(dx),std::abs(dy)) != r) continue;
					const int x = cx + dx, y = cy + dy;
					if (!view.walkable(x, y) || !routes_to(view, x, y, center)) continue;
					// This is the same first shoreline-water choice as the
					// normal transport-to-land order for a one-tile landing.
					for (int oy = -1; oy <= 1 && lx < 0; ++oy)
						for (int ox = -1; ox <= 1 && lx < 0; ++ox) {
							if (!view.walkable(x+ox,y+oy,true)) continue;
							lx=x; ly=y; wx=x+ox; wy=y+oy;
						}
				}
		require(lx >= 0 && !campaign::footprint_contact(float(lx),float(ly),center),
		        "Actual map has a navigable shore leading to the authentic Government Center");
		// Stage the original wagon aboard a real boat off an originally
		// walkable shore. Test the normal unload command and final path.
		w.players[0].lost_entity(wagon.ref, false);
		wagon.playerid = 1;
		w.players[1].new_entity(wagon);
		wagon.x = float(lx); wagon.y = float(ly);
		const auto ship = w.add_unit(E::transport_boat, 1, float(wx), float(wy), 0.f);
		require(view.board_unit(wagon, w.entities.at(ship)), "The original wagon boards through the real transport rule");
		// Deliberately stress the garrison guard even when a boarded wagon
		// has a location on a cardinal footprint-adjacent tile.
		const int size = int(entity_info.at(unsigned(center.type)).size);
		wagon.x = float(cx - size / 2 - 1); wagon.y = float(cy);
		w.tick_players();
		require(!w.gameover && wagon.is_garrisoned(), "An aboard artifact in a contact cell does not win");
		wagon.x = float(wx); wagon.y = float(wy);
		const auto file = (std::filesystem::temp_directory_path() / "deche-xenophon-contact.deche").string();
		require(w.save_game(file), "Save original wagon while aboard at the real campaign shore");
		auto disembark = [&](World &resume) {
			resume.s = &host;
			require(resume.load_game(file), "Resume the actual Xenophon scene while transporting its artifact");
			auto &artifact = original(resume, campaign::xenophon_wagon);
			const auto &government = original(resume, campaign::xenophon_center);
			require(artifact.is_garrisoned() && artifact.boarded_in != invalid_ref,
			        "Continue remaps the original wagon and transport");
			move(resume, artifact.boarded_in, lx, ly);
			for (unsigned i = 0; i < 15 * DEFAULT_TICKS_PER_SECOND && artifact.is_garrisoned(); ++i)
				resume.tick_entities();
			WorldView on_land(resume);
			require(!artifact.is_garrisoned() && routes_to(on_land, artifact.x, artifact.y, government),
			        "Normal unload reaches dry land with a valid path to the target");
			require(!resume.gameover, "Unloading is not by itself victory");
		};
		{
			World replaced;
			disembark(replaced);
			auto &artifact = original(replaced, campaign::xenophon_wagon);
			const auto id = original(replaced, campaign::xenophon_center).ref;
			replaced.nuke_ref(id);
			auto replacement = replaced.add_building(E::government, 1, cx, cy);
			approach(replaced, artifact, replaced.entities.at(replacement));
			require(!replaced.gameover, "A replacement Government Center on the exact same footprint cannot win");
		}
		World resumed;
		disembark(resumed);
		std::filesystem::remove(file);
		auto &resumed_wagon = original(resumed, campaign::xenophon_wagon);
		const auto &resumed_center = original(resumed, campaign::xenophon_center);
		auto &decoy = resumed.entities.at(resumed.add_unit(E::artifact, 1, resumed_wagon.x, resumed_wagon.y, 0.f));
		approach(resumed, decoy, resumed_center);
		require(!resumed.gameover, "A decoy artifact cannot win at the exact original Government Center");
		approach(resumed, resumed_wagon, resumed_center);
		require(resumed.gameover && host.winner == resumed.players[1].init.team,
		        "Real pathfinding places the exact unloaded artifact alongside the original Government Center and wins");
		std::cout << "PASS: Xenophon exact original entities, real shore unload and footprint path, Continue and decoys\n";
	}

	static void check_campaign_identity_objectives(const std::string &root) {
		using E = EntityType;
		auto load = [&](World &w, TestServer &server, unsigned id) {
			w.s = &server; w.game_root = root; w.map_index = id; w.map_mode = 2;
			w.scn.width = w.scn.height = pc_maps[id].size;
			for (unsigned p = 1; p <= 8; ++p) w.scn.players.emplace_back("Player", 0, p, Resources());
			w.create_terrain(); w.create_players(); w.create_entities();
			require(w.campaign_loaded && w.campaign_entity_ids.size() == campaign::identity_count(id), pc_maps[id].title);
		};
		auto entity = [](World &w, uint32_t uid) -> Entity & {
			return w.entities.at(w.campaign_entity_ids.at(uid));
		};
		auto victory = [](World &w) {
			// Same in-engine victory entry point as a live campaign tick.
			w.strategy_ticks = DEFAULT_TICKS_PER_SECOND;
			w.tick_players();
			return w.gameover;
		};
		auto transfer = [](World &w, Entity &e, unsigned owner) {
			w.players[e.playerid].lost_entity(e.ref, false);
			e.playerid = owner;
			w.players[owner].new_entity(e);
		};
		auto seat = [](Entity &e, float x, float y) { e.x = x; e.y = y; };
		auto bytes = [](const std::string &file) {
			std::ifstream in(file, std::ios::binary);
			return std::string(std::istreambuf_iterator<char>(in), {});
		};
		auto valid = [&](const std::string &file) {
			require(World::valid_offline_save(bytes(file)), "Strict import accepts authored identity");
		};
		const auto file = (std::filesystem::temp_directory_path() / "deche-campaign-identity.deche").string();
		{
			World w; TestServer host; load(w, host, 7);
			auto &marked = entity(w, 1093);
			require(marked.type == E::ballista && marked.playerid == 2, "Original Crusade Ballista binding");
			w.add_unit(E::ballista, 1, 60.f, 55.f);
			seat(marked, 45, 29);
			require(!victory(w), "The wrong Ballista cannot substitute; enemy ownership does not count");
			// Run the actual Priest conversion path; prepare a clear contact
			// fixture so unrelated combat cannot prevent the three chants.
			auto &priest = find(w, E::priest, 1);
			seat(priest, 46, 29);
			WorldEvent order(invalid_ref, WorldEventType::entity_task, EntityTask(EntityTaskType::infer, priest.ref, marked.ref));
			w.entity_task(order);
			require(priest.target_ref == marked.ref, "Normal campaign tap dispatches conversion order");
			WorldView view(w);
			for (unsigned i = 0; i < 6 && marked.playerid != 1; ++i) view.try_convert(marked, priest);
			require(marked.playerid == 1, "Actual preplaced Ballista changes ownership via conversion");
			seat(marked, 44, 29);
			require(!victory(w), "The exact Ballista must enter its original area");
			const auto lab = w.add_building(E::granary, 1, 55, 62);
			w.players[1].res.food += 100;
			require(w.start_technology(w.entities.at(lab), Upgrade::tower), "Concurrent research trailer fixture");
			require(w.save_game(file), "Save converted Ballista before returning");
			valid(file);
			const auto raw = bytes(file);
			const auto tag = raw.rfind("DCI1");
			require(tag != std::string::npos && !World::valid_offline_save(raw.substr(0, raw.size() - 1)) &&
			        !World::valid_offline_save(raw + raw.substr(tag)),
			        "Strict import rejects truncated and duplicate DCI1");
			World resumed; resumed.s = &host;
			require(resumed.load_game(file) && entity(resumed, 1093).playerid == 1 &&
			        resumed.players[1].development.technology_remaining(Upgrade::tower) == 10 && !victory(resumed),
			        "Continue remaps the converted Ballista without re-identifying by owner or position");
			seat(entity(resumed, 1093), 45, 29);
			require(victory(resumed) && host.winner == resumed.players[1].init.team,
			        "Original Ballista in original goal boundary ends the scenario");

			w.campaign_entity_ids.clear(); // Same fixed layout as before DCI1.
			for (auto lobby_count : {2u, unsigned(MAX_PLAYERS)}) {
				w.t.players = lobby_count; // Historical pre-trim terrain count.
				require(w.save_game(file) && World::valid_offline_save(bytes(file)),
				        "Strict import accepts historical bounded campaign roster mismatch");
				World legacy; legacy.s = &host;
				require(legacy.load_game(file) && legacy.t.players == legacy.players.size() &&
				        legacy.campaign_entity_ids.empty() && !campaign::rule(7)->applies_to(legacy.campaign_briefing, false),
				        "Historical Continue without DCI1 normalizes roster and keeps legacy behavior");
			}
			w.t.players = unsigned(MAX_PLAYERS) + 1;
			require(w.save_game(file) && !World::valid_offline_save(bytes(file)),
			        "Out-of-range campaign terrain player count remains rejected");
			World skirmish;
			setup(skirmish, host);
			skirmish.t.players = unsigned(skirmish.scn.players.size()) + 1;
			require(skirmish.save_game(file) && !World::valid_offline_save(bytes(file)),
			        "Skirmish terrain player count mismatch remains rejected");
		}
		{
			World w; TestServer host; load(w, host, 24);
			for (auto uid : {4673u, 4686u, 5539u}) {
				auto &wagon = entity(w, uid);
				require(wagon.type == E::artifact, "Original Ctesiphon wagon");
				transfer(w, wagon, 1);
				seat(wagon, 143, 110);
			}
			// The original 4673 has an asymmetric region. Conversion of a
			// Stable is not destruction, and a new Stable is not the original.
			auto &stable = entity(w, 8217);
			transfer(w, stable, 1);
			w.nuke_ref(entity(w, 8219).ref);
			w.nuke_ref(entity(w, 8294).ref);
			seat(entity(w, 4673), 142, 114);
			require(!victory(w), "A converted original Stable still blocks victory");
			const int x = int(stable.x), y = int(stable.y);
			w.nuke_ref(stable.ref);
			w.add_building(E::stable, 2, x, y);
			seat(entity(w, 4673), 143, 110);
			require(!victory(w), "The wrong wagon cannot use a larger target region");
			require(w.save_game(file), "Save removed original Stables as tombstones");
			valid(file);
			World resumed; resumed.s = &host;
			require(resumed.load_game(file) && resumed.campaign_entity_ids.at(8217) == invalid_ref &&
			        resumed.campaign_entity_ids.at(8219) == invalid_ref && !victory(resumed),
			        "Continue retains destroyed identities and the exact theater assignments");
			auto &wagon = entity(resumed, 4673);
			seat(wagon, 142, 114);
			// Preserve a real carrier ref when testing presence aboard.
			auto ship = resumed.add_unit(E::transport_boat, 1, 142, 114, 0);
			WorldView view(resumed);
			require(view.board_unit(wagon, resumed.entities.at(ship)), "Normal transport boarding records this wagon");
			require(!victory(resumed), "Boarded wagon has not been delivered");
			resumed.entities.at(ship).passengers.clear();
			wagon.state = EntityState::alive;
			wagon.boarded_in = invalid_ref;
			require(victory(resumed) && host.winner == resumed.players[1].init.team,
			        "Three exact wagons and three destroyed original Stables win");
		}
		{
			World w; TestServer host; load(w, host, 27);
			require(entity(w, 22138).type == E::hero_hannibal, "Original Hannibal identity");
			seat(entity(w, 22138), 20, 183);
			seat(entity(w, 6081), 19, 183);
			seat(entity(w, 6082), 19, 183);
			w.add_unit(E::war_elephant, 1, 16.f, 183.f);
			require(!victory(w), "Ordinary elephant cannot substitute and exact asymmetric bounds apply");
			require(w.save_game(file), "Save one armored elephant short of its flag");
			valid(file);
			World resumed; resumed.s = &host;
			require(resumed.load_game(file) && !victory(resumed),
			        "Continue keeps both original elephant assignments");
			seat(entity(resumed, 6082), 17, 182);
			require(victory(resumed) && host.winner == resumed.players[1].init.team,
			        "Both designated armored elephants and Hannibal past their exact flags win");
		}
		{
			World xenophon; TestServer host; load(xenophon, host, 37);
			require(entity(xenophon, 5981).type == E::artifact && entity(xenophon, 1058).type == E::government &&
			        entity(xenophon, 1058).playerid == 1,
			        "Xenophon binds the exact original Government Center");
		}
		std::filesystem::remove(file);
		std::cout << "PASS: original campaign identities, three individual objective paths, Continue and strict import\n";
	}

	static void check_named_campaign_objectives(const std::string &root) {
		using E = EntityType;
		auto load = [&](World &w, TestServer &server, unsigned id) {
			w.s = &server; w.game_root = root; w.map_index = id; w.map_mode = 2;
			w.scn.width = w.scn.height = pc_maps[id].size;
			for (unsigned p = 1; p <= 8; ++p) w.scn.players.emplace_back("Player", 0, p, Resources());
			w.create_terrain(); w.create_players(); w.create_entities();
			const auto *rule = campaign::rule(id);
			require(w.campaign_loaded && rule && rule->can_start({w.entities, w.players}) &&
			        rule->applies_to(w.campaign_briefing) && !rule->winner({w.entities, w.players}), pc_maps[id].title);
		};
		auto won = [](World &w) { return campaign::rule(w.map_index)->winner({w.entities, w.players}); };
		auto destroy = [](World &w, E type, int x, int y) {
			for (auto &kv : w.entities) {
				auto &e = kv.second;
				if (e.type == type && e.x == x && e.y == y) { require(e.die(), "Destroy authored target"); return; }
			}
			throw std::runtime_error("Missing authored goal building");
		};
		{
			World w; TestServer server; load(w, server, 13);
			w.players[2].alive = false;
			require(won(w) == 1, "Macedonia defeated while both City Centers survive");
			w.players[2].alive = true;
			destroy(w, E::town_center, 83,126);
			require(won(w) == 2, "Lose when either protected original City Center falls");
		}
		{
			World w; TestServer server; load(w, server, 18);
			constexpr int docks[][2] = {{29,195},{56,183},{96,188},{17,40},{16,10},{85,105},{134,116},{119,75}};
			for (size_t i=0; i+1<std::size(docks); ++i) destroy(w, E::dock, docks[i][0], docks[i][1]);
			require(won(w) == 0, "Seven destroyed docks are not enough");
			destroy(w, E::dock, docks[7][0], docks[7][1]);
			require(won(w) == 1, "All eight original pirate docks destroyed");
			find(w, E::hero_caesar, 1).die();
			require(won(w) == 2, "Caesar's death takes priority");
		}
		{
			World w; TestServer server; load(w, server, 19);
			unsigned ruins = 0;
			for (auto &kv : w.entities) if (kv.second.type == E::ruins) {
				if (++ruins == 3) require(won(w) == 0, "Two held British ruins are not enough");
				kv.second.playerid = 1;
			}
			require(ruins == 3 && won(w) == 1, "Caesar holds all three British ruins");
			find(w, E::hero_caesar, 1).die();
			require(won(w) == 2, "Caesar death loses Britain");
		}
		{
			World w; TestServer server; load(w, server, 20);
			auto &target = find(w, E::hero_vercingetorix, 4);
			target.playerid = 1;
			require(won(w) == 0, "Converting Vercingetorix does not count as killing him");
			target.die();
			require(won(w) == 1, "Defeat Vercingetorix while Caesar lives");
			find(w, E::hero_caesar, 1).die();
			require(won(w) == 2, "Caesar death loses Alesia");
		}
		{
			World w; TestServer server; load(w, server, 21);
			w.players[3].alive = false;
			require(won(w) == 1, "Pompey's force is the faction that must be defeated");
			find(w, E::hero_caesar, 1).die();
			require(won(w) == 2, "Caesar death loses Pharsalus");
			const auto *rule = campaign::rule(21);
			require(!rule->applies_to("Legacy scenario briefing"), "Old saves without a hero keep their earlier fallback");
			const auto path = (std::filesystem::temp_directory_path() / "deche-hero-goal-offline.deche").string();
			require(w.save_game(path), "Save a campaign after Caesar is killed");
			World restored; restored.s = &server;
			require(restored.load_game(path) && rule->applies_to(restored.campaign_briefing) && won(restored) == 2,
			        "New save retains hero win/loss semantics even after hero death");
			w.campaign_briefing = "Legacy scenario briefing";
			require(w.save_game(path) && restored.load_game(path) && !rule->applies_to(restored.campaign_briefing),
			        "An old briefing can still load without hero-specific instant loss");
			std::filesystem::remove(path);
		}
		{
			World w; TestServer server; load(w, server, 22);
			find(w, E::hero_cleopatra, 3).die();
			destroy(w, E::town_center, 37,142);
			require(won(w) == 0, "One fortress remains after sinking Cleopatra's barge");
			destroy(w, E::town_center, 61,76);
			require(won(w) == 1, "Actium needs the barge and both original Town Centers");
		}
		{
			World w; TestServer server; load(w, server, 34);
			find(w, E::hero_hector, 2).die();
			require(won(w) == 0, "Hector alone is insufficient");
			find(w, E::artifact, 0).playerid = 1;
			require(won(w) == 1, "Hector destroyed and Priam's treasure held");
		}
	}

	static void check_campaign_kills(const std::string &root) {
		using E = EntityType;
		using K = campaign::Kills;
		TestServer server;
		auto load = [&](World &w, unsigned map) {
			w.s = &server; server.winner = 999;
			w.game_root = root; w.map_mode = 2; w.map_index = map;
			w.scn.width = w.scn.height = pc_maps[map].size;
			w.scn.popcap = 100;
			unsigned slots = map == 37 ? 5 : map == 38 ? 4 : map == 46 ? 7 : 2;
			for (unsigned i = 1; i <= slots; ++i) {
				w.scn.players.emplace_back("Player", 0, i, Resources());
				if (i > 1) w.scn.players.back().type = PlayerType::cpu;
			}
			w.create_terrain(); w.create_players(); w.create_entities();
			w.update_objectives();
			w.tick_players();
			require(w.campaign_loaded && w.campaign_kills.map == map && !w.gameover &&
			        w.campaign_kills.counts == K::Counts{}, pc_maps[map].title);
		};
		auto resume = [&](World &w, World &next) {
			const auto path = (std::filesystem::temp_directory_path() / "campaign-kills.deche").string();
			require(w.save_game(path), "Save exact historical destruction counts");
			next.s = &server;
			require(next.load_game(path) && next.campaign_kills.map == w.campaign_kills.map &&
			        next.campaign_kills.counts == w.campaign_kills.counts, "Recover destruction counters");
			std::ifstream in(path, std::ios::binary);
			std::string bytes{std::istreambuf_iterator<char>(in), {}};
			in.close();
			std::filesystem::remove(path);
			require(World::valid_offline_save(bytes), "History survives validated import");
			if (w.map_index == 38) {
				const auto tag = bytes.rfind("DCK1");
				require(tag != std::string::npos, "Standard Wonder mission carries DCK1");
				World old;
				std::istringstream prior(bytes.substr(0, tag) + bytes.substr(tag + 9), std::ios::binary);
				require(old.read_save(prior, false) && !old.standard_wonders && !old.campaign_kills.map,
				        "No retroactive year countdown on untagged Wonder saves");
			}
			if (w.map_index != 46) return;
			const auto at = bytes.rfind("DCK1");
			require(at != std::string::npos, "Tagged campaign history");
			World old;
			std::istringstream prior(bytes.substr(0, at), std::ios::binary);
			require(old.read_save(prior, false) && !old.campaign_kills.map && !old.gameover,
			        "A historical save without counters cannot infer a destroyed Wonder");
			require(!World::valid_offline_save(bytes.substr(0, at + 6)) &&
			        !World::valid_offline_save(bytes + bytes.substr(at, 9)), "Reject truncated or duplicate counters");
			bytes[at+5] = 1;
			require(!World::valid_offline_save(bytes), "No Wonder credit without a razing");
			bytes[at+5] = 2;
			require(!World::valid_offline_save(bytes), "Reject counts above the map's target");
			bytes[at+5] = 0;
			bytes[at+4] = 38;
			require(!World::valid_offline_save(bytes), "Reject a different campaign's counters");
		};
		auto defeat = [&](World &w, unsigned by, Entity &victim) {
			// Skip the long approach and soften the target, not the attack or death path.
			auto ref = w.add_unit(E::swordsman, by, victim.x, victim.y, 0.f);
			auto &unit = w.entities.at(ref);
			victim.stats.hp = 1;
			require(unit.task_attack(victim), "Legal attack order");
			for (int i = 0; i < 3 && victim.is_alive(); ++i) w.tick_entities();
			require(!victim.is_alive(), "Kill via tick_entities");
			w.nuke_ref(ref);
		};
		auto outcome = [&](World &w, unsigned pid) {
			w.strategy_ticks = 0;
			w.update_objectives();
			w.tick_players();
			require(pid ? w.gameover && server.winner == w.players[pid].init.team :
			        !w.gameover && server.winner == 999, pc_maps[w.map_index].title);
		};
		{
			World w, next; load(w, 37);
			for (int i = 0; i < 3; ++i) defeat(w, 5, find(w, E::villager, 1));
			require(w.campaign_kills.counts[0] == 3, "Three villagers do not satisfy the P5 quota");
			outcome(w, 0); resume(w, next);
			defeat(next, 5, find(next, E::villager, 1));
			// The earlier editor table has a stale 1028 reference (UID 1027).
			// The final per-player list has one active row; both Ballistas survive.
			require(campaign::State{next.entities, next.players}.owns(E::ballista) == 2,
			        "P5 does not need either of the two surviving Ballistas");
			outcome(next, 5);
		}
		{
			World w, next; load(w, 47);
			auto &leader = w.entities.at(w.campaign_entity_ids.at(2722));
			require(leader.type == E::hero_xerxes && leader.playerid == 2, "Original Izumo leader");
			defeat(w, 1, w.entities.at(w.add_unit(E::hero_xerxes, 2, 27, 27, 0.f)));
			outcome(w, 0);
			resume(w, next);
			defeat(next, 1, next.entities.at(next.campaign_entity_ids.at(2722)));
			outcome(next, 1);
		}
		{
			World w, next; load(w, 47);
			defeat(w, 2, w.entities.at(w.add_unit(E::swordsman, 1, 27, 27, 0.f)));
			require(w.campaign_kills.counts[1] == 0, "A Short Swordsman is not native type 76");
			for (int i = 0; i < 3; ++i) defeat(w, 2, find(w, E::swordsman, 1));
			defeat(w, 2, find(w, E::hero_perseus, 1));
			require(w.campaign_kills.counts == K::Counts{0,3,1,0}, "All three P2 quotas are required");
			outcome(w, 0); resume(w, next);
			defeat(next, 2, find(next, E::cavalry, 1));
			outcome(next, 2);
		}
		{
			World w; load(w, 47);
			for (int i = 0; i < 2; ++i) defeat(w, 2, find(w, E::swordsman, 1));
			defeat(w, 2, find(w, E::hero_perseus, 1));
			defeat(w, 2, find(w, E::cavalry, 1));
			require(w.campaign_kills.counts == K::Counts{0,2,1,1}, "One Broad Swordsman remains");
			outcome(w, 0);
		}
		{
			World w, next; load(w, 47);
			auto &leader = w.entities.at(w.campaign_entity_ids.at(2722));
			auto &hero = find(w, E::hero_perseus, 1);
			for (auto *unit : {&leader, &hero}) {
				const auto boat = w.add_unit(E::transport_boat, unit->playerid, unit->x, unit->y, 0.f);
				require(WorldView(w).board_unit(*unit, w.entities.at(boat)), "Board the mission actor");
			}
			outcome(w, 0); resume(w, next);
			require(next.entities.at(next.campaign_entity_ids.at(2722)).is_garrisoned() &&
			        next.campaign_kills.counts == K::Counts{}, "Hidden actors have not been killed");
			outcome(next, 0);
		}
		{
			World w; load(w, 47);
			auto &leader = w.entities.at(w.campaign_entity_ids.at(2722));
			auto &priest = w.entities.at(w.add_unit(E::priest, 1, leader.x, leader.y, 0.f));
			require(priest.task_attack(leader), "Order a conversion");
			for (int i = 0; i < 16 && leader.playerid != 1; ++i) WorldView(w).try_convert(leader, priest);
			require(leader.playerid == 1, "Converted, not killed");
			outcome(w, 0);
			w.nuke_ref(leader.ref);
			outcome(w, 0);
		}
		{
			World w, next; load(w, 56);
			defeat(w, 1, w.entities.at(w.add_unit(E::melee1, 2, 27, 27, 0.f)));
			require(w.campaign_kills.counts[0] == 0, "No credit for a Clubman");
			for (int i = 0; i < 6; ++i) defeat(w, 1, find(w, E::melee1, 2));
			for (int i = 0; i < 2; ++i) defeat(w, 1, find(w, E::slinger, 2));
			require(w.campaign_kills.counts == K::Counts{6,2,0,0}, "One Slinger still required");
			outcome(w, 0); resume(w, next);
			auto ref = find(next, E::slinger, 2).ref;
			next.add_unit(E::slinger, 2, 30, 30);
			defeat(next, 1, next.entities.at(ref));
			require(find(next, E::slinger, 2).is_alive() && find(next, E::town_center, 2).is_alive(),
			        "Reinforcements and surviving buildings do not cancel past kills");
			outcome(next, 1);
		}
		{
			World w; load(w, 56);
			// Synthetic combat fixtures isolate the automatic tower and splash
			// transitions. No amount of post-death decay should double-credit.
			w.add_building(E::tower, 1, 21, 21);
			const auto guard = w.add_unit(E::slinger, 2, 21, 21, 0.f);
			w.entities.at(guard).stats.hp = 1;
			w.tick_entities();
			require(w.campaign_kills.counts[1] == 1, "Tower receives one Slinger credit");
			const auto bait = w.add_unit(E::melee1, 2, 42, 42, 0.f);
			const auto flank = w.add_unit(E::slinger, 2, 43, 42, 0.f);
			w.entities.at(flank).stats.hp = 1;
			auto &siege = w.entities.at(w.add_unit(E::catapult, 1, 37, 42, 0.f));
			require(siege.task_attack(w.entities.at(bait)), "Attack beside the Slinger");
			for (unsigned i = 0; i < 5; ++i) w.tick_entities();
			require(w.campaign_kills.counts == K::Counts{0,2,0,0}, "Splash counts once, death animation adds nothing");
			outcome(w, 0);
		}
		{
			World w; load(w, 56);
			auto &target = find(w, E::slinger, 2);
			const auto ref = target.ref;
			w.nuke_ref(ref); // Removal/deletion is not a P1 kill.
			auto &other = find(w, E::slinger, 2);
			other.die(); // Unattributed loss.
			w.tick_entities();
			require(w.campaign_kills.counts == K::Counts{}, "Unattributed and deleted units do not earn credit");
			outcome(w, 0);
		}
		auto start_city_wonder = [&](World &w, unsigned city) -> Entity & {
			auto &p = w.players[city];
			const auto before = p.res;
			const auto price = p.init.cost(E::wonder);
			w.strategy_ticks = DEFAULT_TICKS_PER_SECOND - 1;
			w.tick_strategy();
			auto &site = find(w, E::wonder, city);
			require(site.is_constructing() && p.development.age == 4 && before.can_afford(price) &&
			        p.res.wood <= before.wood - price.wood && p.res.gold <= before.gold - price.gold &&
			        p.res.stone <= before.stone - price.stone, "The correct city funds its own Wonder");
			for (int i = 0; i < 450 && !site.build_ticks; ++i) w.tick_entities();
			require(site.build_ticks && !w.cheat_steroids, "A real authored builder reaches the site");
			require(site.is_constructing(), "A single worker action cannot complete the Wonder");
			return site;
		};
		{
			World w, next; load(w, 38);
			auto &original = find(w, E::wonder, 2);
			require(w.standard_wonders && w.wonder_sites.size() == 1 && !original.is_constructing() &&
			        original.work_credit == pc::wonder_duration, "P2 starts with a finished, full-duration Wonder");
			auto &foundation = start_city_wonder(w, 3);
			require(!foundation.work_credit && original.work_credit == pc::wonder_duration - 1 &&
			        w.wonder_years == 2000 && w.wonder_sites.size() == 2, "Only the completed Wonder counts down");
			resume(w, next);
			auto &restored = find(next, E::wonder, 2);
			auto &building = find(next, E::wonder, 3);
			require(next.standard_wonders && next.wonder_sites.size() == 2 && building.is_constructing() &&
			        !building.work_credit && restored.work_credit == pc::wonder_duration - 1,
			        "DCK1 Continue distinguishes a preplaced Wonder from a paid new foundation");
			next.tick_strategy();
			require(restored.work_credit == pc::wonder_duration - 2 && !building.work_credit,
			        "Continue does not add or skip a simulation tick");
			// Advance only this clock to avoid introducing unrelated combat and AI work.
			for (unsigned i = 0; i < pc::wonder_duration - 3; ++i) next.tick_standard_wonders(true);
			require(!next.gameover && next.wonder_years == 1 && restored.work_credit == 1,
			        "The initial Wonder cannot win a tick early");
			next.tick();
			require(next.gameover && !next.drawn && server.winner == next.players[2].init.team,
			        "On the last tick P2 wins by holding its original Wonder");
		}
		for (unsigned map : {38u, 46u}) {
			World w, next; load(w, map);
			const unsigned city = map == 38 ? 3 : 2;
			require(!campaign::State{w.entities,w.players}.owns(E::wonder, city), "No preplaced city Wonder");
			if (map == 38) defeat(w, 1, find(w, E::wonder, 2));
			outcome(w, 0); resume(w, next);
			if (map == 38) next.add_building(E::wonder, 2, 36, 36); // Replacement does not cancel credit.
			auto &site = start_city_wonder(next, city);
			Entity *builder = nullptr;
			for (auto &kv : next.entities) {
				auto &e = kv.second;
				if (e.target_ref == site.ref && e.can_build(site) && e.in_range(site)) { builder = &e; break; }
			}
			require(builder, "Worker still building");
			// Advance only this worker's paid build actions, not 240,000 whole-world ticks.
			WorldView view(next);
			for (unsigned i = 0; i < pc::wonder.seconds * DEFAULT_TICKS_PER_SECOND && site.is_constructing(); ++i)
				site.hit(view, *builder);
			require(!site.is_constructing() && site.stats.hp == site.stats.maxhp, "Completed authentic Wonder");
			outcome(next, 0);
			defeat(next, 1, site);
			outcome(next, 1);
		}
		{
			World w; load(w, 46);
			w.strategy_ticks = DEFAULT_TICKS_PER_SECOND - 1;
			w.tick_strategy();
			auto &p = w.players[2];
			const auto site = find(w, E::wonder, 2).ref;
			require(p.res.food == 0, "Nineveh starts without food for new villagers");
			// Exercise a separate late-game fixture: if combat frees housing and
			// food is delivered, the normal queue must still hire a second builder.
			std::vector<IdPoolRef> departed;
			for (const auto &kv : w.entities)
				if (kv.second.playerid == 2 && is_soldier(kv.second.type)) departed.push_back(kv.first);
			for (auto ref : departed) w.nuke_ref(ref);
			auto price = p.init.cost(E::villager);
			WorldView(w).collect(2, price);
			w.strategy_ticks += DEFAULT_TICKS_PER_SECOND - 1;
			w.tick_strategy();
			require(p.res.food == 0, "Normal queue pays for a replacement");
			for (unsigned i = 0; i < pc::villager.seconds * DEFAULT_TICKS_PER_SECOND; ++i) w.tick_training();
			w.strategy_ticks += DEFAULT_TICKS_PER_SECOND - 1;
			w.tick_strategy();
			unsigned builders = 0;
			for (auto &kv : w.entities) {
				auto &e = kv.second;
				if (e.playerid == 2 && is_worker(e.type) && e.target_ref == site) ++builders;
			}
			require(builders == 2, "The trained villager assists the existing Wonder");
		}
		{
			World w, next; load(w, 46);
			auto &site = start_city_wonder(w, 2);
			require(site.work_credit == K::nineveh_paid, "Only a paid Nineveh site is eligible");
			outcome(w, 0); resume(w, next);
			auto &target = find(next, E::wonder, 2);
			require(target.is_constructing() && target.work_credit == K::nineveh_paid, "Active Nineveh site after Continue");
			// Isolate the combat event: neither the building's HP nor time is edited.
			auto &siege = next.entities.at(next.add_unit(E::catapult, 1, target.x + 4, target.y, 0.f));
			require(siege.task_attack(target), "Target a hostile Wonder foundation");
			for (int i = 0; i < 5 && target.is_alive(); ++i) next.tick_entities();
			require(!target.is_alive() && next.campaign_kills.counts[0] == 1, "Combat razes a paid unfinished Wonder");
			outcome(next, 1);
		}
		{
			World w; load(w, 46);
			const auto ref = start_city_wonder(w, 2).ref;
			w.nuke_ref(ref);
			outcome(w, 0);
			defeat(w, 1, w.entities.at(w.spawn_building(E::wonder, 2, 32, 32)));
			w.campaign_data.players[0].diplomacy[2] = uint8_t(CampaignStance::enemy);
			defeat(w, 1, w.entities.at(w.add_building(E::wonder, 3, 36, 36)));
			require(!w.campaign_kills.counts[0], "Cancellation, unpaid placeholder and another city do not win");
			outcome(w, 0);
		}
		{
			World w; load(w, 38);
			// The three cities start allied. Create a third-party combat fixture
			// without changing live diplomacy or the human player's stance.
			require(WorldView(w).is_allied(4, 2), "Allied cities in the original mission");
			w.campaign_data.players[3].diplomacy[1] = uint8_t(CampaignStance::enemy);
			defeat(w, 4, find(w, E::wonder, 2));
			defeat(w, 1, start_city_wonder(w, 3));
			require(w.campaign_kills.counts == K::Counts{}, "No third-party or unfinished Wonder credit");
			outcome(w, 0);
			for (auto &kv : w.entities) if (kv.second.playerid >= 2) kv.second.die();
			outcome(w, 1);
		}
		std::cout << "PASS: historical campaign counts, enemy city construction, authored tiers and Continue\n";
	}

	static void check_remaining_campaign_goals(const std::string &root) {
		using E = EntityType;
		auto load = [&](World &w, TestServer &server, unsigned id) {
			w.s = &server; w.game_root = root; w.map_index = id; w.map_mode = 2;
			w.scn.width = w.scn.height = pc_maps[id].size;
			for (unsigned p = 1; p <= 8; ++p) w.scn.players.emplace_back("Player", 0, p, Resources());
			w.create_terrain(); w.create_players(); w.create_entities();
			require(w.campaign_loaded && campaign::rule(id), pc_maps[id].title);
			require(campaign::rule(id)->winner({w.entities, w.players}) == 0, pc_maps[id].title);
		};
		auto winner = [](const World &w) { return campaign::rule(w.map_index)->winner({w.entities, w.players}); };
		auto claim = [](World &w, Entity &e) {
			w.players.at(e.playerid).lost_entity(e.ref, false);
			e.playerid = 1;
			w.players[1].new_entity(e);
		};
		auto objectives = [](World &w, E type) {
			std::vector<Entity *> out;
			for (auto &kv : w.entities) if (kv.second.type == type) out.push_back(&kv.second);
			return out;
		};
		auto destroy = [](World &w, E type, int x, int y) {
			for (auto &kv : w.entities) {
				auto &obj = kv.second;
				if (obj.type != type || obj.x != x || obj.y != y) continue;
				require(obj.die(), "Destroy the original mission target");
				w.t.add_building(obj.type, obj.x, obj.y, false);
				return;
			}
			throw std::runtime_error("Missing original campaign target");
		};
		for (const auto p : {std::pair{4u,2u}, {26u,2u}, {41u,4u}, {42u,2u}}) {
			World w; TestServer server; load(w, server, p.first);
			w.players[p.second].alive = false;
			require(winner(w) == 1, "Victory requires defeating the specified faction");
		}
		{
			World w; TestServer server; load(w, server, 29);
			w.players[3].alive = false;
			require(winner(w) == 2, "Loss if the gladiators eliminate the Italians");
			w.players[3].alive = true; w.players[2].alive = false;
			require(winner(w) == 1, "Win if the gladiators are defeated first");
		}
		{
			World w; TestServer server; load(w, server, 25);
			w.players[2].alive = false;
			require(winner(w) == 1, "Defeat Palmyra while the original three Town Centers stand");
			w.players[2].alive = true;
			destroy(w, E::town_center, 90,136);
			require(winner(w) == 2, "Losing even one original Town Center loses the mission");
		}
		for (const auto row : {std::array{17u,unsigned(E::wonder),185u,102u}, {28u,unsigned(E::government),108u,105u},
		                       {52u,unsigned(E::government),23u,88u}}) {
			World w; TestServer server; load(w, server, row[0]);
			destroy(w, E(row[1]), row[2], row[3]);
			require(winner(w) == 1, "Only the original marked building must be destroyed");
		}
		{
			World w; TestServer server; load(w, server, 12);
			constexpr int locations[][2] = {{158,137},{78,202},{55,190},{87,165},{56,174},{48,169},
			                               {49,154},{50,145},{37,132},{27,131},{19,137},{9,134}};
			TechMask sentry; sentry.set(Upgrade::sentry_tower);
			for (size_t i = 0; i + 1 < std::size(locations); ++i) {
				const auto ref = w.spawn_building(E::tower, 1, locations[i][0], locations[i][1]);
				auto &tower = w.entities.at(ref);
				tower.state = EntityState::alive;
				tower.apply_upgrades(sentry);
			}
			require(winner(w) == 0, "Eleven towers cannot cover twelve distinct flags");
			auto ref = w.spawn_building(E::tower, 1, locations[11][0], locations[11][1]);
			require(winner(w) == 0, "Foundation does not cover the final flag");
			w.entities.at(ref).state = EntityState::alive;
			require(winner(w) == 0, "Watch Tower is not yet a Sentry Tower");
			w.entities.at(ref).apply_upgrades(sentry);
			require(winner(w) == 1, "Twelve completed towers cover twelve distinct flags");
		}
		{
			World w; TestServer server; load(w, server, 33);
			const auto ruins = objectives(w, E::ruins);
			require(ruins.size() == 3, "Ionian Expansion loads all three original ruins");
			claim(w, *ruins[0]); claim(w, *ruins[1]);
			require(winner(w) == 0, "Two ruins do not win");
			claim(w, *ruins[2]);
			require(winner(w) == 1, "Three ruins are the alternate win");
			ruins[2]->playerid = 0;
			w.add_building(E::government, 1, 133,63);
			require(winner(w) == 1, "Government Center in the flagged zone also wins");
		}
		{
			World w; TestServer server; load(w, server, 35);
			claim(w, *objectives(w, E::artifact).at(0));
			require(winner(w) == 0, "Holding the artifact alone does not win");
			destroy(w, E::temple, 125,2);
			require(winner(w) == 1, "Artifact and destruction of the designated Temple win");
		}
		for (const auto p : {std::pair{36u,4u}, {43u,1u}, {48u,6u}, {49u,1u}, {60u,1u}}) {
			World w; TestServer server; load(w, server, p.first);
			const auto relics = objectives(w, p.first == 60 ? E::ruins : E::artifact);
			require(relics.size() == p.second, "Load all and only original campaign relics");
			for (size_t i = 0; i + 1 < relics.size(); ++i) claim(w, *relics[i]);
			require(winner(w) == 0, "One fewer than the required relics is not enough");
			claim(w, *relics.back());
			require(winner(w) == 1, "Capturing the last required relic wins");
		}
		for (unsigned id : {40u,51u}) {
			World w; TestServer server; load(w, server, id);
			const auto relics = objectives(w, E::artifact);
			require(relics.size() == (id == 40 ? 2u : 1u), "Authored delivery count");
			for (auto *a : relics) claim(w, *a);
			require(winner(w) == 0, "Relic possession abroad does not win");
			for (auto *a : relics) { a->x = id == 40 ? 100 : 5; a->y = id == 40 ? 40 : 39; }
			require(winner(w) == 1, "All required relics reach the authored destination");
		}
		{
			World w; TestServer server; load(w, server, 50);
			auto &old = find(w, E::temple, 2);
			const auto old_ref = old.ref;
			claim(w, old);
			require(winner(w) == 0, "Conversion is not destruction or replacement of the original temple");
			old.playerid = 2;
			w.players[1].lost_entity(old_ref, false);
			w.players[2].new_entity(old);
			destroy(w, E::temple, 92,5);
			require(winner(w) == 0, "The old temple's destruction alone does not win");
			const auto ref = w.spawn_building(E::temple, 1, 92,5);
			require(winner(w) == 0, "Replacement foundation is not enough");
			w.entities.at(ref).state = EntityState::alive;
			w.entities.at(ref).build_ticks = 1;
			require(winner(w) == 1, "Build a finished replacement at the old site");
		}
		{
			World w; TestServer server; load(w, server, 53);
			w.players[2].alive = false;
			require(winner(w) == 1, "Defeat Scilla with the allied target intact");
			w.players[2].alive = true;
			destroy(w, E::government, 52,4);
			require(winner(w) == 2, "The protective mission fails if the allied target is destroyed");
		}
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
			// Authored shorelines: a newly trained boat must reach the allied
			// port in the Trade tutorial and find its way back to our own.
			TestServer server; World w; load(w, server, 6);
			auto &home = find(w, E::dock, 1);
			auto &foreign = find(w, E::dock, 2);
			require(w.queue_unit(home, E::trade_boat), "Trade: train at the original home dock");
			for (unsigned i = 0; i < pc::trade_boat.seconds * DEFAULT_TICKS_PER_SECOND; ++i) w.tick_training();
			auto &ship = find(w, E::trade_boat, 1);
			const auto before = w.players[1].res;
			WorldEvent order(invalid_ref, WorldEventType::entity_task, EntityTask(EntityTaskType::infer, ship.ref, foreign.ref));
			w.entity_task(order);
			for (unsigned i = 0; i < 150 * DEFAULT_TICKS_PER_SECOND && w.players[1].res.gold == before.gold; ++i)
				w.tick_entities();
			require(ship.in_range(home) && w.players[1].res.wood == before.wood - 20 &&
			        w.players[1].res.gold > before.gold, "Trade: a paid round trip crosses the actual PC map");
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
			// Complete construction, including its normal HP gain. The first legal
			// site in the corrected campaign can be under enemy fire.
			b.stats.hp = b.stats.maxhp;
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

	static void check_pc_skirmish_profiles(const std::string &root) {
		using E = EntityType;
		using U = Upgrade;
		// Independently tallied military U/T quantities: Bronze on land,
		// Iron at sea. A water profile is often a mixed force, not just ships.
		constexpr struct { const char *civ; E land; unsigned n; E sea; unsigned m; } picks[] = {
			{"Egyptian", E::chariot_archer, 12, E::warship, 12},
			{"Greek", E::hoplite, 7, E::warship, 14},
			{"Babylonian", E::swordsman, 18, E::fire_galley, 8},
			{"Assyrian", E::chariot_archer, 10, E::fire_galley, 6},
			{"Minoan", E::archer, 14, E::warship, 10},
			{"Hittite", E::chariot_archer, 4, E::catapult, 12},
			{"Phoenician", E::camel, 4, E::elephant_archer, 12},
			{"Sumerian", E::chariot_archer, 6, E::fire_galley, 10},
			{"Persian", E::camel, 4, E::warship, 12},
			{"Shang", E::cavalry, 13, E::fire_galley, 8},
			{"Yamato", E::cavalry, 16, E::warship, 6},
			{"Choson", E::swordsman, 18, E::warship, 6},
			{"Roman", E::swordsman, 20, E::warship, 6},
			{"Carthaginian", E::cavalry, 6, E::ballista, 8},
			{"Palmyran", E::chariot_archer, 6, E::fire_galley, 8},
			{"Macedonian", E::slinger, 6, E::ballista, 8},
		};
		const auto names = old_lang.civ_names;
		TestServer host;
		auto fixture = [&](World &w, const char *civ, bool sea, bool producers) {
			old_lang.civ_names = {civ};
			w.scn.width = w.scn.height = 72;
			setup(w, host, true);
			w.game_root = root;
			w.map_mode = sea ? 1 : 0;
			w.pc_tiles.assign(72 * 72, 0);
			if (sea) for (unsigned y = 0; y < 72; ++y) for (unsigned x = 36; x < 72; ++x) {
				w.pc_tiles[y * 72 + x] = 1;
				w.t.set({Terrain::tile_id(TileType::water, 0)}, {0}, x, y, 1, 1);
			}
			w.add_building(E::town_center, 1, 5, 5);
			w.add_building(E::town_center, 2, 24, 24);
			w.add_building(E::barracks, 2, 12, 12);
			w.add_building(E::granary, 2, 16, 12);
			w.add_building(E::storage_pit, 2, 20, 12);
			w.add_building(E::market, 2, 24, 12);
			for (int i = 0; i < 4; ++i) w.add_building(E::house, 2, 12 + i * 4, 16);
			for (int i = 0; i < 3; ++i) w.add_building(E::farm, 2, 12 + i * 4, 36);
			for (int i = 0; i < 10; ++i) w.add_unit(E::villager, 2, 16.f + i, 29.f);
			if (producers) {
				if (sea) w.add_building(E::dock, 2, 36, 24);
				int x = 8;
				for (auto type : {E::range, E::stable, E::academy, E::government, E::temple, E::siege}) {
					if (civ_allows_unit(civ, type)) w.add_building(type, 2, x, 42);
					x += 4;
				}
			}
			auto &p = w.players[2];
			p.res = Resources(4000, 4000, 4000, 4000);
			p.development.age = 2;
			p.development.gear = 1;
		};
		auto pulse = [](World &w) {
			w.strategy_ticks = DEFAULT_TICKS_PER_SECOND - 1;
			w.tick_strategy();
			require(!w.players[1].ai_profile, "Never load a CPU profile for the human");
		};
		auto same = [](Resources a, Resources b) { return a.can_afford(b) && b.can_afford(a); };
		for (const auto &pick : picks) for (bool sea : {false, true}) {
			World w;
			fixture(w, pick.civ, sea, true);
			auto &p = w.players[2];
			auto &dev = p.development;
			dev.age = sea ? 4 : 3;
			dev.seconds = 60; // Keep the test focused on production, not another technology.
			const auto type = sea ? pick.sea : pick.land;
			if (type == E::swordsman) dev.completed.set(U::axeman);
			if (const auto need = training_technology(type); need != U::count) dev.completed.set(need);
			const auto start = p.res;
			pulse(w);
			require(p.ai_profile.has_value(), pick.civ);
			const auto &stage = p.ai_profile->forces[dev.age - 1];
			const auto weight = sea ? pick.m : pick.n;
			require(std::any_of(stage.begin(), stage.end(), [&](const auto &v) {
				return v.type == type && v.weight == weight;
			}), pick.civ);
			auto &lab = find(w, producer_for(type), 2);
			const auto queue = w.production(lab.ref);
			require(queue.queued == 1 && queue.units.front() == type &&
			        same(p.res, start - p.init.cost(type)), pick.civ);
			for (unsigned i = 0; i < entity_info.at(unsigned(type)).time * DEFAULT_TICKS_PER_SECOND; ++i)
				w.tick_training();
			const auto &unit = find(w, type, 2);
			require(w.production(lab.ref).queued == 0 && WorldView(w).walkable(unit.x, unit.y, is_boat(type)),
			        "Profile uses the real producer, delay, terrain and training queue");
		}
		{
			World w;
			fixture(w, "Greek", false, true);
			auto &p = w.players[2];
			p.development.age = 3;
			p.development.seconds = 60;
			for (int i = 0; i < 4; ++i) w.add_unit(E::hoplite, 2, 10.f + i, 48.f);
			pulse(w);
			require(w.production(find(w, E::siege, 2).ref).queued == 1 &&
			        w.production(find(w, E::academy, 2).ref).queued == 0,
			        "An established Greek army fills its siege shortage before more Hoplites");
		}
		{
			World w;
			fixture(w, "Egyptian", false, true);
			auto &p = w.players[2];
			p.development.age = 3;
			p.development.seconds = 60;
			pulse(w);
			require(!p.development.learned(U::wheel) &&
			        w.production(find(w, E::range, 2).ref).queued == 0 &&
			        w.production(find(w, E::temple, 2).ref).queued == 1,
			        "Locked Chariot Archers do not bypass Wheel or stall legal alternatives");
		}
		for (bool sea : {false, true}) {
			World w;
			fixture(w, "Greek", sea, false);
			auto &p = w.players[2];
			p.res = Resources(500, 0, 0, 0);
			const auto before = p.res;
			pulse(w);
			const auto type = sea ? E::dock : E::stable;
			auto &foundation = find(w, type, 2);
			require(foundation.is_constructing() && same(p.res, before - p.init.cost(type)),
			        "Greek land prioritizes Stable; water prioritizes Dock; both pay");
			for (unsigned i = 0; i < 110 * DEFAULT_TICKS_PER_SECOND && foundation.is_constructing(); ++i)
				w.tick_entities();
			require(foundation.state == EntityState::alive, "Villager finishes the profiled building");
		}
		for (bool roman : {false, true}) {
			World w;
			fixture(w, roman ? "Roman" : "Greek", false, true);
			auto &p = w.players[2];
			const auto u = roman ? U::axeman : U::domestication;
			p.res = p.development.price(u);
			pulse(w);
			const auto seconds = pc::techs[unsigned(u)].seconds;
			require(p.development.jobs.size() == 1 && p.development.technology_remaining(u) == seconds &&
			        p.development.jobs.begin()->first == find(w, lab_for(u), 2).ref && same(p.res, {}),
			        "Research respects the profile, correct lab, price and time");
			for (unsigned i = 0; i < seconds; ++i) pulse(w);
			require(p.development.learned(u), "Research completes through normal simulation");
		}
		for (unsigned scenario = 0; scenario < 4; ++scenario) {
			World w(scenario == 0 ? MatchMode::Online : MatchMode::Offline);
			fixture(w, scenario == 3 ? "Unknown" : "Greek", false, false);
			if (scenario == 1) w.map_mode = 2;
			if (scenario == 2) w.game_root.clear();
			w.players[2].res = Resources(500, 0, 0, 0);
			pulse(w);
			const auto &profile = w.players[2].ai_profile;
			require((scenario < 2 ? !profile : profile && profile->buildings.empty()) &&
			        find(w, E::range, 2).is_constructing(),
			        "Online, campaign, missing data and unknown civ keep the generic build order");
		}
		old_lang.civ_names = {"Greek"};
		for (unsigned map = 0; map < pc_random_map_count; ++map) {
			Server game(MatchMode::Offline);
			game.configure_match(root, 1, 0, 1, 1, map);
			game.set_offline_start_ages(0, 5);
			auto &w = game.w;
			w.scn.width = w.scn.height = 72;
			w.scn.seed = 17 + map;
			setup(w, host, true);
			w.create_entities();
			auto &p = w.players[2];
			require(w.can_found_nomad_center(2), "Unfounded Nomad start");
			for (unsigned i = 0; i < 65 * DEFAULT_TICKS_PER_SECOND; ++i) w.tick();
			require(p.ai_profile && !p.ai_profile->buildings.empty() && p.development.age == 1 &&
			        !w.can_found_nomad_center(2) && !find(w, E::town_center, 2).is_constructing(),
			        "Profiled Nomad CPU establishes a town before pursuing military preferences");
		}
		old_lang.civ_names = names;
		std::cout << "PASS: 16 land and 16 water skirmish profiles; training, construction, research, fallback and Nomad\n";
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

	static void check_repairs() {
		using E = EntityType;
		TestServer server;
		auto tick = [](World &w, unsigned n) { while (n--) w.tick_entities(); };
		auto send = [](World &w, IdPoolRef peer, Entity &worker, Entity &site, EntityTaskType type = EntityTaskType::repair) {
			NetPkg pkg;
			pkg.entity_task(worker.ref, site.ref, type);
			const auto task = std::get<EntityTask>(pkg.get_entity_mod().data);
			require(task.type == type && task.ref1 == worker.ref && task.ref2 == site.ref, "Repair packet round trip");
			w.running = true;
			w.add_event(peer, WorldEventType::entity_task, task);
			w.pump_events();
		};
		{
			World w(MatchMode::Online); setup(w, server);
			const IdPoolRef owner{81,1}, other{82,2};
			w.scn.owners = {{owner,1}, {other,2}};
			w.players[2].init.team = w.players[1].init.team;
			w.add_building(E::house, 1, 10, 10);
			w.add_unit(E::villager, 1, 11, 10);
			w.add_unit(E::worker_gold, 1, 10, 11);
			w.add_unit(E::melee1, 1, 15, 10);
			auto &house = find(w, E::house, 1), &a = find(w, E::villager, 1), &b = find(w, E::worker_gold, 1);
			auto &res = w.players[1].res;
			res = Resources(6,0,0,0);
			require(!a.task_repair(house), "Do not charge a healthy target");
			house.stats.hp = 45;
			house.build_ticks = 600; // completed house in earlier saves
			house.state = EntityState::constructing;
			require(!a.task_repair(house) && a.can_build(house), "Construction is not repair");
			house.state = EntityState::alive;
			require(repair::tap(a, house, 1, false) && !repair::tap(a, house, 2, true) &&
			        !find(w, E::melee1, 1).task_repair(house), "Only the selected owner's workers can repair");
			send(w, other, a, house);
			send(w, {99,9}, a, house);
			house.playerid = 2;
			send(w, owner, a, house);
			house.playerid = 1;
			require(a.target_ref == invalid_ref, "Reject spoofed peers and allied targets");
			send(w, owner, a, house);
			house.playerid = 2;
			tick(w, 100);
			require(a.target_ref == invalid_ref && house.stats.hp == 45 && res.wood == 6,
			        "Converted site cancels work without charging or attacking");
			house.playerid = 1;
			a.stats.hp = 9;
			a.cargo.food = 3;
			send(w, owner, a, house);
			tick(w, 400);
			require(house.stats.hp == 60 && res.wood == 3 && a.stats.hp == 9 && a.cargo.food == 3 &&
			        w.dirty_entities.count(house.ref) && w.resources_out.count(1), "One worker supplies 15 HP for 3 wood");
			send(w, owner, b, house);
			tick(w, 199);
			require(house.stats.hp == 74, "Two villagers share fractional work");
			tick(w, 2);
			require(house.stats.hp == 75 && !res.wood && !a.is_attacking() && !b.is_attacking(),
			        "Two workers finish in half the time with one capped bill");
		}
		{
			LocalClient client;
			auto &w = client.w; setup(w, server);
			w.add_building(E::house, 1, 10, 10);
			w.add_building(E::house, 1, 20, 10);
			w.add_unit(E::villager, 1, 11, 10);
			w.add_unit(E::worker_stone, 1, 21, 10);
			auto &a = find(w, E::villager, 1), &b = find(w, E::worker_stone, 1);
			auto &res = w.players[1].res;
			res = Resources(1,0,0,0);
			unsigned sum = 0;
			w.running = true;
			for (auto &it : w.entities) if (auto &site = it.second; site.type == E::house) {
				site.stats.hp = 50;
				client.entity_repair(site.x == 10 ? a.ref : b.ref, site.ref);
			}
			w.pump_events();
			tick(w, 200);
			for (auto &it : w.entities) if (it.second.type == E::house) sum += it.second.stats.hp;
			require(sum == 105 && !res.wood && !a.is_attacking() && !b.is_attacking(),
			        "Two sites competing for one wood can only repair five HP in total");
		}
		for (E type : {E::fishing_boat, E::trade_boat, E::fire_galley, E::warship, E::transport_boat, E::hero_cleopatra}) {
			World w; setup(w, server);
			for (unsigned x = 15; x < w.t.w; ++x) for (unsigned y = 0; y < w.t.h; ++y)
				w.t.set({Terrain::tile_id(TileType::water, 0)}, {0}, x, y, 1, 1);
			w.add_unit(E::villager, 1, 11, 10);
			w.add_unit(type, 1, 15, 10);
			auto &worker = find(w, E::villager, 1), &ship = find(w, type, 1);
			auto &res = w.players[1].res;
			res = Resources(100,0,0,0);
			ship.stats.hp -= 3;
			require(repair::tap(worker, ship, 1, true) && repair::tap(worker, ship, 1, false) == (type != E::transport_boat),
			        "Repair button disambiguates transport boarding");
			if (type == E::fire_galley || type == E::hero_cleopatra) {
				send(w, invalid_ref, worker, ship);
				tick(w, 200);
				require(!worker.is_attacking() && ship.stats.hp + 3 == ship.stats.maxhp && res.wood == 100,
				        "No partial payment if a material is missing");
				res.gold = 1;
			}
			if (type == E::transport_boat) {
				ship.x = 21;
				send(w, invalid_ref, worker, ship);
				tick(w, 2);
				require(!worker.is_attacking() && res.wood == 100, "Cannot repair ships at sea");
				ship.x = 15;
			}
			if (type == E::hero_cleopatra) worker.x = 14;
			send(w, invalid_ref, worker, ship);
			if (type == E::hero_cleopatra) {
				// 500 HP / (90 seconds / 2) at the simulation's 30 Hz.
				tick(w, 8);
				require(ship.stats.hp == 499 && res.wood == 99 && !res.gold && worker.is_attacking(),
				        "Cleopatra's barge requires both materials and real work");
				tick(w, 1);
				require(ship.stats.hp == 500 && !worker.is_attacking() && producer_for(type) == E::max,
				        "Repair does not make a unique campaign hero trainable");
			}
			tick(w, 8 * DEFAULT_TICKS_PER_SECOND);
			require(ship.stats.hp == ship.stats.maxhp && worker.x < 15 && worker.state == EntityState::alive &&
			        ship.passengers.empty() && res.wood < 100 && !res.gold, "Approach a damaged ship from shore and pay for repairs");
			if (type == E::transport_boat) {
				--ship.stats.hp;
				send(w, invalid_ref, worker, ship, EntityTaskType::infer);
				tick(w, 2);
				require(worker.is_garrisoned() && ship.passengers.size() == 1, "Normal taps still board a damaged transport");
			}
		}
		{
			World w; setup(w, server);
			w.add_building(E::farm, 1, 10, 10);
			w.add_unit(E::villager, 1, 12, 10);
			auto &worker = find(w, E::villager, 1), &farm = find(w, E::farm, 1);
			farm.stats.hp -= 10;
			const unsigned food = farm.food_left;
			w.players[1].res = Resources(10,0,0,0);
			require(!repair::tap(worker, farm, 1, false) && worker.can_farm(farm) && repair::tap(worker, farm, 1, true),
			        "Normal taps on a damaged farm still harvest");
			send(w, invalid_ref, worker, farm);
			tick(w, 95);
			const auto file = (std::filesystem::temp_directory_path() / "deche-repair.deche").string();
			require(w.save_game(file), "Save during a repair");
			World resumed; resumed.s = &server;
			require(resumed.load_game(file), "Resume active repairs without changing the save layout");
			std::filesystem::remove(file);
			tick(resumed, 505);
			auto &fixed = find(resumed, E::farm, 1);
			require(fixed.stats.hp == fixed.stats.maxhp && fixed.food_left == food && resumed.players[1].res.wood == 2,
			        "Save retains partial credit and billing, not free repairs or extra food");
		}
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

	static void check_score_modes() {
		using E = EntityType;
		using M = ScoreMode;
		const auto path = (std::filesystem::temp_directory_path() / "deche-score-limit.deche").string();
		for (unsigned y = 3000; y <= 15000; y += 2000)
			require(ScoreGoal{M::time, y}.valid(), "All seven time-limit entries are selectable");
		{
			Server online(MatchMode::Online), local(MatchMode::Offline);
			require(!online.set_offline_score_goal({M::score, 1}) &&
			        !online.set_offline_score_goal({M::time, 3000}) &&
			        !local.set_offline_score_goal({M::score, 0}) &&
			        !local.set_offline_score_goal({M::score, ScoreGoal::max_points + 1}) &&
			        !local.set_offline_score_goal({M::time, 4000}) &&
			        !local.set_offline_score_goal({M(99), 900}), "Reject online and invalid score policies");
			local.configure_match("", 1, 0, 1, 2);
			require(!local.set_offline_score_goal({M::score, 100}), "Campaign keeps its own objectives");
			local.configure_match("", 1, 0, 1, 0, 3, path);
			require(!local.set_offline_score_goal({M::score, 100}), "Continue ignores setup preferences");
		}
		auto towns = [](World &w, TestServer &test, bool allied) {
			setup(w, test);
			if (allied) {
				w.scn.players.emplace_back("Ally", 0, 1, Resources());
				w.create_terrain();
				w.create_players();
				w.players[3].init.team = w.players[1].init.team;
				w.add_building(E::town_center, 3, 24, 5);
			}
			w.add_building(E::town_center, 1, 7, 7);
			w.add_building(E::town_center, 2, 38, 38);
			for (auto &fog : w.player_fog) std::fill(fog.begin(), fog.end(), 0);
		};
		{
			Server host(MatchMode::Offline); TestServer test;
			World &w = host.w;
			towns(w, test, true);
			require(host.set_offline_score_goal({M::score, 5}), "Custom offline point target");
			for (unsigned i = 0; i < 9; ++i) w.players[1].killed_building();
			w.tick();
			require(!w.gameover && host.score_status(1).team_points == 9 && host.score_status(1).members == 2,
			        "4.5 average cannot be rounded up to five");
			require(w.save_game(path), "Save just below score threshold");
			World resume;
			resume.s = &test;
			require(resume.load_game(path) && resume.score_goal.mode == M::score && resume.score_goal.target == 5,
			        "Restore score target and the team's cumulative points");
			std::filesystem::remove(path);
			resume.players[3].killed_building();
			resume.tick();
			require(resume.gameover && test.winner == 1, "First tick on the exact threshold wins");
		}
		{
			Server host(MatchMode::Offline); TestServer test;
			World &w = host.w;
			towns(w, test, false);
			host.set_offline_score_goal({M::score, 900});
			w.add_building(E::wonder, 1, 16, 20);
			w.add_objective(E::artifact, 1, 20, 28);
			w.add_building(E::wall, 2, 35, 35);
			w.add_unit(E::transport_boat, 2, 35, 31);
			w.add_unit(E::warship, 2, 36, 31);
			w.nuke_ref(find(w, E::town_center, 2).ref);
			w.wonder_ticks = w.objective_ticks = w.wonder_team = w.objective_team = 1;
			w.update_objectives();
			w.tick_players();
			require(!w.gameover && !w.wonder_ticks && !w.objective_ticks && w.players[1].get_score().score == 160,
			        "Holdings score but cannot short-circuit the threshold; a warship prevents conquest");
			w.nuke_ref(find(w, E::warship, 2).ref);
			w.tick_players();
			require(w.gameover && test.winner == 1, "Score conquest ignores walls and civilian ships");
		}
		{
			Server host(MatchMode::Offline); TestServer test;
			World &w = host.w;
			towns(w, test, false);
			host.set_offline_score_goal({M::score, 1});
			w.players[1].killed_building(); w.players[2].killed_building();
			w.tick();
			require(w.gameover && !test.winner && host.score_status(1).draw,
			        "Same-update threshold tie is explicitly a draw, not a slot-order winner");
		}
		for (unsigned speed : {3u, 4u, 6u}) {
			Server host(MatchMode::Offline); TestServer test;
			World &w = host.w;
			towns(w, test, false);
			host.set_offline_score_goal({M::time, 3000});
			w.set_gamespeed(speed);
			const auto end = w.score_goal.deadline();
			require(end == 25u * 60 * DEFAULT_TICKS_PER_SECOND && host.score_status(1).remaining_years == 3000,
			        "Clock calibration is in game time, independent of speed");
			w.strategy_ticks = end - 2;
			w.tick();
			require(!w.gameover && host.score_status(1).remaining_years == 1, "Last partial year is not an early win");
			w.tick();
			require(w.gameover && test.winner == 0 && host.score_status(1).draw && !host.score_status(1).remaining_years,
			        "Equal scores at exactly zero give a draw");
		}
		{
			Server host(MatchMode::Offline); TestServer test;
			World &w = host.w;
			towns(w, test, true);
			host.set_offline_score_goal({M::time, 9000});
			const auto end = w.score_goal.deadline();
			require(end == 75u * 60 * DEFAULT_TICKS_PER_SECOND, "9000 years use the same two-year clock");
			w.strategy_ticks = end - 1;
			for (unsigned i = 0; i < 9; ++i) w.players[1].killed_building();
			for (unsigned i = 0; i < 4; ++i) w.players[2].killed_building();
			require(w.save_game(path), "Save the last active timed tick");
			std::ifstream file(path, std::ios::binary);
			const std::string bytes{std::istreambuf_iterator<char>(file), {}};
			const auto at = bytes.rfind("DCL1");
			require(at != std::string::npos && World::valid_offline_save(bytes) &&
			        !World::valid_offline_save(bytes + bytes.substr(at)) &&
			        !World::valid_offline_save(bytes.substr(0, bytes.size() - 1)), "Reject duplicate or truncated limits");
			std::string broken = bytes;
			broken[at + 4] = char(77);
			require(!World::valid_offline_save(broken), "Reject unknown saved mode");
			broken = bytes;
			std::fill_n(broken.begin() + at + 5, 4, char(0));
			require(!World::valid_offline_save(broken), "Reject zero saved years");
			// Run the actual event loop paused for multiple frame intervals.
			struct Paused final : IServer {
				mutable int remaining = 4;
				bool is_running() const noexcept override { return remaining-- > 0; }
				void close() override {}
				void broadcast(NetPkg &, bool = true) override {}
			} paused;
			World resume;
			resume.load_path = path;
			resume.add_event(invalid_ref, WorldEventType::gamespeed_control, NetGamespeedControl(NetGamespeedType::toggle_pause, 0));
			resume.eventloop(paused, nullptr);
			std::filesystem::remove(path);
			require(!resume.running && !resume.gameover && resume.strategy_ticks == end - 1 &&
			        resume.score_goal.mode == M::time && resume.score_goal.target == 9000,
			        "Paused Continue does not spend wall time or restart the clock");
			resume.s = &test;
			resume.tick();
			require(resume.gameover && test.winner == 1 && !resume.drawn,
			        "4.5 beats 4 on the first simulated tick after resuming, without flooring team averages");
		}
	}
	static void check_score_feed() {
		using E = EntityType;
		// The original foldout (X03-33049) awards half a point per kill,
		// positive generalship, and no starting survival bonus.
		PlayerAchievements a{};
		a.alive = true;
		require(a.recompute() == 0, "No free points for not yet being eliminated");
		a.kills = 6; a.losses = 2; a.razings = 3;
		a.gold = 200; a.tribute = -120; a.explored_max = 10000; a.explored_tiles = 599;
		a.temples = 1; a.conversions = 2; a.technologies = 1;
		require(a.recompute() == 20 && a.military_score == 10 && a.economy_score == 1 &&
		        a.religion_score == 7 && a.technology_score == 2, "Foldout coefficients and net tribute");
		a.explored_tiles = 600;
		a.losses = 9;
		require(a.recompute() == 17 && a.economy_score == 2 && a.military_score == 6,
		        "Three percent per exploration point and no negative generalship");
		a.alive = false;
		require(a.recompute() == -83, "Elimination costs 100 points");

		struct Capture final : IServer {
			std::vector<NetPlayerScore> sent;
			bool is_running() const noexcept override { return true; }
			void close() override {}
			void broadcast(NetPkg &pkg, bool = true) override {
				if (pkg.hdr.type != unsigned(NetPkgType::playermod)) return;
				auto ctl = pkg.get_player_control();
				if (ctl.type == NetPlayerControlType::set_score) sent.push_back(std::get<NetPlayerScore>(ctl.data));
			}
		} capture;
		Server server(MatchMode::Offline);
		World &w = server.w;
		setup(w, capture);
		auto &one = w.players[1];
		auto &two = w.players[2];
		for (auto &fog : w.player_fog) std::fill(fog.begin(), fog.end(), 0);
		w.add_building(E::town_center, 1, 7, 7);
		w.add_building(E::town_center, 2, 36, 36);
		w.add_unit(E::melee1, 1, 10, 10);
		w.send_scores();
		require(capture.sent.size() == 2 && capture.sent[0].military == 25 &&
		        capture.sent[1].score == 0, "Only the leading army starts with its 25 points");
		w.push_scores();
		require(capture.sent.size() == 2, "Unchanged score packets are suppressed");
		w.add_unit(E::melee1, 2, 28, 28);
		auto lost = find(w, E::melee1, 2).ref;
		two.lost_entity(lost); w.nuke_ref(lost);
		w.push_scores();
		require(capture.sent.size() == 3 && capture.sent.back().playerid == 2 &&
		        capture.sent.back().losses == 1 && capture.sent.back().score == 0,
		        "Changed loss count reaches a peer even when total and age did not change");
		w.add_building(E::tower, 2, 30, 32);
		w.refresh_scores();
		require(!one.get_score().military_score && !two.get_score().military_score,
		        "Tied armies do not favor the first slot");
		w.add_building(E::tower, 2, 30, 37);
		w.add_unit(E::villager, 1, 11, 12);
		w.add_unit(E::fishing_boat, 1, 13, 13);
		w.add_unit(E::transport_boat, 1, 15, 13);
		w.add_unit(E::trade_boat, 1, 17, 13);
		w.add_objective(E::ruins, 1, 18, 18);
		w.add_objective(E::artifact, 0, 22, 24);
		w.add_building(E::wonder, 1, 23, 23);
		w.spawn_building(E::wonder, 1, 30, 9);
		one.development.completed.set(Upgrade::wall);
		one.development.age = 2;
		one.development.seconds = 1;
		one.res = Resources(500, 500, 500, 500);
		WorldView view(w);
		view.collect(1, Resources(0, 0, 100, 0));
		for (int i = 0; i < DEFAULT_TICKS_PER_SECOND; ++i) w.tick_strategy();
		auto live = one.get_score();
		require(live.villager_count == 4 && live.economy_score == 30 &&
		        live.gold == uint64_t(one.res.gold - 500) && live.gold >= 100,
		        "Civilian boats count, starting gold does not, actual mined gold does");
		require(live.wonders == 1 && live.religion_score == 60 && live.technology_score == 77 &&
		        live.score == 267 && two.get_score().military_score == 25,
		        "Unique lead transfers to towers; finished wonder, all ruins, learned tech and first Bronze score");
		require(!server.tribute(1, 2, 3, 9999) && !server.tribute(1, 2, 5, 80) && server.tribute(1, 2, 3, 80),
		        "Only a successful transfer earns tribute credit");
		w.push_scores();
		require(capture.sent.back().economy == -1 && server.diplomacy_rows()[1].economy == -1 &&
		        one.get_score().economy_score == 31, "Host and peer show the same signed net tribute");
		w.add_building(E::granary, 1, 15, 32);
		one.development.jobs.emplace(find(w, E::granary, 1).ref, TechnologyJob{Upgrade::tower, 2});
		one.killed_unit(); one.killed_building();
		w.map_mode = 2; w.campaign_loaded = true; w.campaign_data.diplomacy_complete = true;
		const auto path = (std::filesystem::temp_directory_path() / "deche-score.deche").string();
		require(w.save_game(path), "Save accumulated scores with research and diplomacy");
		std::ifstream raw(path, std::ios::binary);
		const std::string bytes{std::istreambuf_iterator<char>(raw), {}};
		const auto d = bytes.rfind("DCD1"), r = bytes.rfind("DCR1"), h = bytes.rfind("DCA1");
		require(d < r && r < h && h != std::string::npos && World::valid_offline_save(bytes),
		        "Campaign, research and score extensions coexist");
		const auto history = bytes.substr(h);
		const auto old = bytes.substr(0, h);
		const auto research = bytes.substr(r, h - r);
		const auto diplomacy = bytes.substr(d, r - d);
		require(World::valid_offline_save(old) && World::valid_offline_save(bytes.substr(0, d) + history + research + diplomacy) &&
		        !World::valid_offline_save(bytes + history) && !World::valid_offline_save(bytes + research) &&
		        !World::valid_offline_save(bytes + diplomacy) && !World::valid_offline_save(bytes + "????") &&
		        !World::valid_offline_save(bytes.substr(0, bytes.size() - 1)),
		        "Old and reordered tags work; reject duplicate, unknown and truncated extensions");
		World copy;
		copy.s = &capture;
		require(copy.load_game(path), "Continue offline score history");
		std::filesystem::remove(path);
		const auto restored = copy.players[1].get_score();
		require(restored.same_score_packet(one.get_score()) && restored.gold == live.gold &&
		        restored.bronze_first && restored.tribute == one.get_score().tribute &&
		        copy.players[2].get_score().losses == 1, "Rebuild live holdings without losing cumulative history");
		World online(MatchMode::Online);
		setup(online, capture);
		online.players[1].killed_unit();
		require(online.save_game(path), "Save online match");
		std::ifstream network(path, std::ios::binary);
		const std::string wire{std::istreambuf_iterator<char>(network), {}};
		require(wire.find("DCA1") == std::string::npos, "Do not append offline score history to an online save");
		std::filesystem::remove(path);
	}
	static void check_priest_orders() {
		using E = EntityType;
		// Exercise the actual tap packet, owner check and inferred order, not just Entity::hit.
		auto tap = [](World &w, Entity &priest, Entity &target) {
			const IdPoolRef sender{7, 1};
			w.scn.owners[sender] = 1;
			NetPkg pkg;
			pkg.entity_task(priest.ref, target.ref);
			WorldEvent order(sender, WorldEventType::entity_task, std::get<EntityTask>(pkg.get_entity_mod().data));
			w.entity_task(order);
			return priest.target_ref == target.ref && priest.is_attacking();
		};
		constexpr unsigned sec = DEFAULT_TICKS_PER_SECOND;
		{
			World w; TestServer server;
			setup(w, server);
			w.players[2].init.team = w.players[1].init.team;
			w.add_unit(E::priest, 1, 10, 10);
			w.add_unit(E::priest, 2, 15.25f, 10);
			auto &priest = find(w, E::priest, 1);
			auto &patient = find(w, E::priest, 2);
			patient.stats.hp -= 5;
			const auto before = patient.stats.hp;
			require(tap(w, priest, patient), "A priest can heal an allied priest without Monotheism");
			w.tick_entities();
			require(patient.stats.hp == before && priest.x > 10, "Healing requires walking up to the ally");
			for (unsigned i=0; i<12*sec && patient.stats.hp<patient.stats.maxhp; ++i) w.tick_entities();
			require(patient.stats.hp == patient.stats.maxhp && patient.playerid == 2 && priest.target_ref == invalid_ref,
			        "Allied healing restores health, never transfers ownership, and stops on full health");
			priest.upgrades.set(Upgrade::monotheism);
			require(!tap(w, priest, patient), "A full-health ally cannot be converted even with Monotheism");
			w.add_unit(E::melee1, 2, 15, 10);
			auto &ally = find(w, E::melee1, 2);
			ally.stats.hp -= 6;
			priest.upgrades.set(Upgrade::medicine);
			require(tap(w, priest, ally), "A tap on wounded allied infantry orders healing even with Monotheism");
			for (unsigned i=0; i<2*sec; ++i) w.tick_entities();
			require(ally.stats.hp == ally.stats.maxhp && ally.playerid == 2,
			        "Medicine heals allied infantry without taking ownership");
			w.add_unit(E::warship, 2, 15, 13);
			w.add_building(E::house, 2, 18, 13);
			for (auto type : {E::warship, E::house}) {
				auto &target = find(w, type, 2);
				--target.stats.hp;
				require(!tap(w, priest, target), "Allied boats and buildings cannot be healed or converted");
			}
		}
		for (auto type : {E::villager, E::melee1, E::priest, E::house, E::fishing_boat, E::transport_boat, E::warship,
		                  E::fire_galley, E::trade_boat, E::town_center, E::wonder, E::wall, E::gate}) {
			World w; TestServer server;
			setup(w, server);
			w.add_unit(E::priest, 1, 10, 10);
			if (is_building(type)) w.add_building(type, 2, 17, 10);
			else w.add_unit(type, 2, 17, 10);
			auto &priest = find(w, E::priest, 1);
			auto &target = find(w, type, 2);
			target.stance = UnitStance::stand_ground;
			if (is_building(type) || type == E::priest) {
				require(!tap(w, priest, target), "Enemy priests and buildings require Monotheism");
				priest.upgrades.set(Upgrade::monotheism);
				if (type == E::town_center || type == E::wonder || type == E::wall || type == E::gate) {
					require(!tap(w, priest, target), "Protected structures are not convertible");
					continue;
				}
			}
			if (type == E::transport_boat) {
				w.add_unit(E::villager, 2, 17, 10);
				require(WorldView(w).board_unit(find(w, E::villager, 2), target), "Enemy transport has a passenger");
			}
			require(tap(w, priest, target), "Legal conversion accepted via the same tap as ordinary combat");
			w.tick_entities();
			require(target.playerid == 2, "Conversion is not instant");
			if (is_building(type)) require(priest.x > 10, "A priest must approach the building footprint");
			for (unsigned i=1; i<4*sec; ++i) w.tick_entities();
			if (is_boat(type) || is_building(type)) require(target.playerid == 2, "Boats resist, buildings require contact");
			for (unsigned i=0; i<15*sec && target.playerid==2; ++i) w.tick_entities();
			require(target.playerid == 1 && priest.target_ref == invalid_ref,
			        "Conversion transfers ownership and leaves the priest idle");
			if (type == E::transport_boat) {
				require(find(w, E::villager, 2).boarded_in == target.ref && target.passengers.size() == 1,
				        "Capturing a transport does not convert its passenger");
			} else require(!w.players[2].has_entities(), "Capturing the last unit clears the old owner's roster");
			w.refresh_scores();
			require(w.players[1].get_score().religion_score == 27 && !w.players[2].get_score().losses,
			        "One successful conversion adds two points and its leader bonus, not a combat loss");
			if (type != E::villager) continue;

			w.add_unit(E::melee1, 2, 18, 10);
			auto &next = find(w, E::melee1, 2);
			require(!tap(w, priest, next), "A second conversion needs replenished faith");
			target.x = 11;
			--target.stats.hp;
			require(tap(w, priest, target), "Healing remains possible while faith recovers");
			for (unsigned i=0; i<2*sec; ++i) w.tick_entities();
			require(target.stats.hp == target.stats.maxhp && !tap(w, priest, next), "Healing does not reset faith");
			const auto path = (std::filesystem::temp_directory_path() / "deche-priest.deche").string();
			require(w.save_game(path), "Save a priest with partial faith");
			World loaded;
			loaded.s = &server;
			require(loaded.load_game(path), "Load a priest with partial faith");
			std::filesystem::remove(path);
			auto &reloaded = find(loaded, E::priest, 1);
			auto &foe = find(loaded, E::melee1, 2);
			require(!tap(loaded, reloaded, foe), "Continue cannot bypass rejuvenation");
			for (unsigned i=2*sec; i<50*sec; ++i) loaded.tick_entities();
			require(reloaded.target_ref == invalid_ref && tap(loaded, reloaded, foe),
			        "Replenished priest waits for a new conversion order");
		}
		for (unsigned rate : {20u, 26u, 30u, 36u}) {
			World w; TestServer server;
			setup(w, server);
			w.add_unit(E::priest, 1, 10, 10);
			w.add_unit(E::villager, 2, 16, 10);
			auto &p = find(w, E::priest, 1);
			auto &v = find(w, E::villager, 2);
			p.civ_tag = rate % 10 ? "Babylonian" : "Egyptian";
			if (rate >= 30) p.upgrades.set(Upgrade::fanaticism);
			w.fog_ticks = p.ref.first & 3;
			w.tick_entities();
			require(!p.is_attacking() && tap(w, p, v), "Priests do not initiate unrequested conversions");
			for (unsigned i=0; i<4*sec && v.playerid==2; ++i) w.tick_entities();
			require(v.playerid == 1, "Priest converted the requested villager");
			w.add_unit(E::melee1, 2, 18, 10);
			auto &foe = find(w, E::melee1, 2);
			foe.stance = UnitStance::stand_ground;
			const unsigned recovery_ticks = (1000*sec + rate - 1) / rate;
			for (unsigned i=1; i<recovery_ticks; ++i) w.tick_entities();
			require(!tap(w, p, foe), "A priest needs full faith before casting again");
			w.tick_entities();
			require(!p.is_attacking() && tap(w, p, foe), "Faith recovers on the expected simulation tick");
			w.tick_entities();
			w.players[2].init.team = w.players[1].init.team;
			for (unsigned i=0; i<4*sec; ++i) w.tick_entities();
			require(foe.playerid == 2 && !p.is_attacking(), "A stale order cannot convert a new ally");
		}
	}

	static void run() {
		check_repairs();
		check_lion_combat();
		check_score_modes();
		check_score_feed();
		check_priest_orders();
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
		check_age_building_types();
		check_two_civ_tech_trees();
		check_parallel_research();
		check_missing_land_upgrades();
		check_catapult_trireme();
		check_starting_ages();
		check_extra_start_modes();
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
			if ((ET(i)>=ET::bird1 && ET(i)<=ET::trade_boat) || is_cheat_unit(ET(i)) || is_catapult_ship(ET(i))) {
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
		require(!owner.development.technology_remaining(Upgrade::tower),"Tower requires the granary");
		researchAt(ET::granary,Upgrade::tower);
		researchAt(ET::granary,Upgrade::tower);
		require(owner.res.food==startFood-50 && owner.development.technology_remaining(Upgrade::tower)==10,"Charge research once");
		for (int i=0;i<10*DEFAULT_TICKS_PER_SECOND;++i) village.tick_strategy();
		require(owner.development.permits(ET::tower) && !owner.development.permits(ET::wall),"Separate tower and wall unlocks");
		researchAt(ET::market,Upgrade::plow);
		require(!owner.development.technology_remaining(Upgrade::plow),"Plow requires domestication");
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

		check_unit_vision_after_stone_research();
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
		auto &trader = find(navy, ET::trade_boat, 1);
		auto &ally = find(navy, ET::dock, 2);
		navy.players[1].res.wood = 20;
		auto gold_before = navy.players[1].res.gold;
		WorldEvent trade(invalid_ref, WorldEventType::entity_task, EntityTask(EntityTaskType::infer, trader.ref, ally.ref));
		navy.entity_task(trade);
		for (int i = 0; i < 60 * DEFAULT_TICKS_PER_SECOND && navy.players[1].res.gold == gold_before; ++i)
			navy.tick_entities();
		require(!navy.players[1].res.wood && navy.players[1].res.gold == gold_before + 24 &&
		        trader.in_range(find(navy, ET::dock, 1)), "Only a paid round trip from an allied dock earns gold");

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

		// 2c. Real tap/host order path. A dock is either foreign (exchange)
		// or ours (deposit), never a source of free gold.
		{
			const auto old_civs = old_lang.civ_names;
			old_lang.civ_names = {"Egyptian", "Palmyran"};
			TestServer tSrv;
			Server host(MatchMode::Offline);
			World &tw = host.w;
			setup(tw, tSrv);
			for (int y = 11; y <= 20; ++y)
				for (int x = 6; x <= 30; ++x)
					tw.t.set({Terrain::tile_id(TileType::water, 0)}, {0}, x, y, 1, 1);
			tw.t.refresh_shores();
			tw.add_building(ET::town_center, 1, 6, 6);
			tw.add_building(ET::town_center, 2, 36, 36);
			tw.add_building(ET::dock, 1, 10, 10);
			auto &home = find(tw, ET::dock, 1);
			tw.add_building(ET::dock, 1, 22, 10);
			tw.add_unit(ET::trade_boat, 1, 11, 13);
			auto &ship = find(tw, ET::trade_boat, 1);
			auto &stock = tw.players[1].res;
			stock = Resources(19, 20, 7, 20);
			const IdPoolRef owner(101,1);
			tw.scn.owners[owner] = 1;
			auto order = [&](const Entity &target) {
				NetPkg tap;
				tap.entity_task(ship.ref, target.ref);
				WorldEvent ev(owner, WorldEventType::entity_task, std::get<EntityTask>(tap.get_entity_mod().data));
				tw.entity_task(ev);
			};
			auto advance = [&](auto done) {
				for (int i = 0; i < 30 * DEFAULT_TICKS_PER_SECOND && !done(); ++i) tw.tick();
				require(done(), "Trade boat completes this leg over water");
			};
			order(home);
			for (unsigned i = 0; i < 600; ++i) tw.tick();
			require(stock.gold == 7 && stock.wood == 19 && ship.target_ref == invalid_ref,
			        "Two owned docks never generate gold, even on repeated simulation ticks");
			// Old saves used drop alone as proof of a visit, including between owned docks.
			ship.drop = home.ref; ship.target_ref = home.ref; ship.state = EntityState::attack_follow;
			tw.tick_entities();
			require(stock.gold == 7 && ship.target_ref == invalid_ref, "A legacy dock reference is not paid cargo");

			tw.add_building(ET::dock, 2, 28, 10);
			auto &foreign = find(tw, ET::dock, 2);
			auto &partner = tw.players[2].res;
			partner = Resources(5, 4, 3, 2);
			order(foreign);
			advance([&]{return ship.in_range(foreign) && ship.state == EntityState::alive;});
			require(stock.wood == 19 && stock.food == 20 && stock.stone == 20 && stock.gold == 7 &&
			        !ship.cargo.gold && ship.target_ref == foreign.ref, "Short one wood: wait, never switch or underflow");
			++stock.wood;
			advance([&]{return ship.cargo.gold > 0;});
			require(stock.wood == 0 && stock.gold == 7 && ship.cargo.gold == 24 && ship.drop == foreign.ref &&
			        tw.entities.at(ship.target_ref).playerid == 1, "Foreign exchange charges once; gold is not yet banked");

			// Resource selection travels through the ordinary command and owner-only HUD.
			const Peer peer(11,"","",true);
			host.peers.emplace(peer, ClientInfo(owner,""));
			auto choose = [&](unsigned good) {
				NetMatchCmd cmd; cmd.cmd = MatchCmdType::trade_goods;
				cmd.a = ship.ref.first; cmd.b = ship.ref.second; cmd.c = good;
				NetPkg pkg; pkg.set_match_cmd(cmd);
				host.process_match_cmd(peer, pkg.get_match_cmd());
			};
			choose(999);
			require(!host.select_trade_good(2,ship.ref,1) && !host.select_trade_good(1,home.ref,1) &&
			        ship.trade_good == TradeGood::wood, "Only the owner can select valid goods on a trade vessel");
			choose(unsigned(TradeGood::food));
			NetHudState hud;
			hud.trades[ship.ref] = host.trade_status(ship.ref);
			NetPkg update; update.set_hud_sync(hud);
			auto status = update.get_hud_sync().trade_status(ship.ref);
			require(status.good == TradeGood::food && status.gold == 24, "Changing the next good preserves in-transit gold");
			const auto slot = (std::filesystem::temp_directory_path() / "deche-paid-trade.deche").string();
			require(tw.save_game(slot), "Save a trade on its way home");
			World resumed; resumed.s = &tSrv;
			require(resumed.load_game(slot), "Load the paid trade");
			std::filesystem::remove(slot);
			auto &loaded = find(resumed, ET::trade_boat, 1);
			for (int i = 0; i < 500 && resumed.players[1].res.gold == 7; ++i) resumed.tick_entities();
			require(loaded.trade_good == TradeGood::food && resumed.players[1].res.gold == 31 &&
			        !loaded.cargo.gold && loaded.target_ref == find(resumed, ET::dock, 2).ref,
			        "Continue deposits exactly once and keeps the selected foreign dock and resource");

			advance([&]{return stock.gold != 7;});
			require(stock.gold == 31 && stock.food == 20, "Egyptian mining bonus does not multiply a trade");
			ship.upgrades.set(Upgrade::coinage);
			advance([&]{return stock.gold != 31;});
			require(stock.gold == 55 && !stock.food && stock.stone == 20, "Food trade pays once without Coinage bonus");
			tw.players[1].init.civ = 1;
			ship.upgrades = {}; ship.upgrades.set(Upgrade::merchant_ship);
			choose(unsigned(TradeGood::stone));
			advance([&]{return stock.gold != 55;});
			require(stock.gold == 119 && !stock.stone && !stock.wood && !stock.food,
			        "Palmyran Merchant Ship pays 20 stone and earns double, not a worker yield bonus");
			require(tw.players[1].get_score().gold == 112 && resumed.players[1].get_score().gold == 24,
			        "Only deposited trade gold counts; Continue cannot count initial stock twice");
			require(partner.wood == 5 && partner.food == 4 && partner.gold == 3 && partner.stone == 2 &&
			        foreign.stats.hp == foreign.stats.maxhp, "A foreign dock is neither attacked nor debited");
			for (auto &kv : tw.entities)
				if (kv.second.type == ET::dock && kv.second.playerid == 1) kv.second.die();
			stock.stone = 20;
			advance([&]{return ship.target_ref == invalid_ref;});
			require(stock.gold == 119 && stock.stone == 20 && !ship.cargo.gold,
			        "Do not spend when no reachable home dock exists");
			old_lang.civ_names = old_civs;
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
			// Test only: create three finished research buildings on the
			// real room host without waiting through an age and construction.
			IdPoolRef granary, barracks, untouched;
			{
				std::lock_guard<std::mutex> lock(srv.w.m);
				auto &guest = srv.w.players[2];
				guest.development.age = 2;
				guest.res.food = 500;
				auto finished = [&](ET type, int x) {
					auto ref = srv.w.spawn_building(type, 2, x, 18);
					auto &lab = srv.w.entities.at(ref);
					lab.state = EntityState::alive;
					lab.stats.hp = lab.stats.maxhp;
					return ref;
				};
				granary = finished(ET::granary, 14);
				barracks = finished(ET::barracks, 20);
				untouched = finished(ET::granary, 26);
			}
			c1.entity_upgrade(untouched, Upgrade::wall); // Not this client's building.
			c2.entity_upgrade(granary, Upgrade::tower);
			c2.entity_upgrade(untouched, Upgrade::tower); // Duplicate technology in another lab.
			c2.entity_upgrade(barracks, Upgrade::axeman);
			GameView host_hud;
			for (int i = 0; i < 100; ++i) {
				gv2.try_read(c2.g);
				host_hud.try_read(c1.g);
				if (gv2.hud.dev.jobs.size() == 2) break;
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			require(gv2.hud.dev.jobs.count(granary) && gv2.hud.dev.jobs.count(barracks) &&
			        !gv2.hud.dev.jobs.count(untouched) && host_hud.hud.dev.jobs.empty(),
			        "Remote research commands trigger two owner-only timers; foreign and duplicate commands fail");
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
			aoe::GameplayTest::check_pc_skirmish_profiles(out.string());
			aoe::GameplayTest::check_discoveries_and_syracuse(out.string());
			aoe::GameplayTest::check_remaining_campaign_goals(out.string());
			aoe::GameplayTest::check_campaign_heroes(out.string());
			aoe::GameplayTest::check_named_campaign_objectives(out.string());
			aoe::GameplayTest::check_authored_conquest(out.string());
			aoe::GameplayTest::check_campaign_identity_objectives(out.string());
			aoe::GameplayTest::check_standard_wonders(out.string());
			aoe::GameplayTest::check_xenophon_contact(out.string());
			aoe::GameplayTest::check_campaign_kills(out.string());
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
