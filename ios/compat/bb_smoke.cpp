#include "../../engine/game/src/localization.hpp"
#include "bb_ios.h"

#if !defined(__APPLE__)
#include "bb_gl.h"
#include <imgui_internal.h>
#include "../../engine/game/src/engine.hpp"
#include "../../engine/game/src/world/pc_rules.hpp"
#define MINIZ_HEADER_FILE_ONLY
#include <miniz.c>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace aoe::ui {
class MobileSmoke {
public:
	static void provision() { eng->cfg.rich_start = true; }
	static void terrainFixture() {
		eng->cfg.map_mode = 0;
		eng->cfg.map_size = 27; // Crossing the Alps
		eng->cfg.reveal_map = true;
		eng->cfg.fog_of_war = false;
		eng->cfg.full_light = true;
		eng->cfg.opponents = 1;
	}
	static void focusTerrain(int offset) {
		auto &t = eng->gv.t;
		int bx=int(t.w)/2, by=int(t.h)/2, best=-1;
		for (int y=12;y<int(t.h)-12;++y) for (int x=12;x<int(t.w)-12;++x) {
			int delta=0;
			for(int j=-4;j<=4;++j) for(int i=-4;i<=4;++i) {
				int a=t.h_at(x+i,y+j);
				delta+=std::abs(a-int(t.h_at(x+i+1,y+j)))+std::abs(a-int(t.h_at(x+i,y+j+1)));
			}
			if(delta>best) { bx=x; by=y; best=delta; }
		}
		const auto p=eng->tilepos(bx+offset,by);
		eng->cam_x=p.x;
		eng->cam_y=p.y;
		fprintf(stderr,"[terrain-smoke] focus %d,%d variation=%d\n",bx+offset,by,best);
	}
	static void largeMatch() {
		eng->cfg.map_size = 12; // Birth of Rome
		eng->cfg.player_start_age = 2; // Stage 3 exercises the pre-existing barracks shortcut at a higher starting age.
		if (eng->cfg.map_tiles() != 250) throw std::runtime_error("Expected a 250x250 map");
		eng->cfg.civilization = 15;
		eng->cfg.player_color = 2;
		eng->cfg.team_mode = 5;
		eng->cfg.custom_teams[2] = 1;
		eng->cfg.custom_teams[3] = 3;
		eng->cfg.reveal_map = true;
		eng->cfg.fog_of_war = false;
		eng->cfg.opponents = 7;
		eng->cfg.difficulty = 2;
		eng->cfg.rich_start = true;
	}
	static void islandMatch() {
		largeMatch();
		eng->cfg.map_mode=1;
		eng->cfg.random_map=1;
		eng->cfg.random_size=3;
		eng->cfg.player_start_age=1; // The next smoke stage chooses independent ages in the UI.
	}
	static void checkAgeChoices() {
		const auto &cfg = eng->cfg;
		IniParser ini(cfg.path.empty() ? "config.ini" : cfg.path.c_str());
		if (cfg.player_start_age != 2 || cfg.ai_start_age != 3 ||
		    ini.get_or_default("match", "player_start_age", 0.) != 2 ||
		    ini.get_or_default("match", "ai_start_age", 0.) != 3)
			throw std::runtime_error("Independent starting age choices did not persist");
	}
	static unsigned startSector() {
		for (const auto &e : eng->gv.entities)
			if (e.type==EntityType::town_center && e.playerid==eng->cv.playerindex)
				return unsigned(e.x)/(eng->gv.t.w/3) + 3*(unsigned(e.y)/(eng->gv.t.h/3));
		throw std::runtime_error("Missing random map town center");
	}
	static unsigned terrainSignature() {
		auto &t=eng->gv.t;
		unsigned hash=2166136261u;
		for (unsigned y=0;y<t.h;++y) for (unsigned x=0;x<t.w;++x)
			hash=(hash^unsigned(Terrain::tile_type(t.tile_at(x,y))))*16777619u;
		return hash;
	}
	static void checkRestored(unsigned expected) {
		if (eng->bb_save_slot!=12 || eng->gv.players.size()!=3 || eng->gv.players.at(1).init.civ!=0 ||
		    terrainSignature()!=expected)
			throw std::runtime_error("Slot 12 did not restore the previous terrain, civilization and players");
		checkHouse();
	}
	static ImVec2 workerPoint() {
		auto &ui = eng->ui;
		auto size = ImGui::GetIO().DisplaySize;
		for (const auto &v : ui.entities) {
			const auto &unit = eng->gv.get(v.ref);
			if (unit.playerid != eng->cv.playerindex || !is_worker(unit.type)) continue;
			float x = v.x+v.w*.5f, y = v.y+v.h*.5f;
			if (y < .16f*size.y || y > .69f*size.y) continue;
			std::vector<IdPoolRef> hit;
			ui.collect(hit,x,y);
			if (hit.empty() || hit.front() == unit.ref) return ImVec2(x/size.x,y/size.y);
		}
		throw std::runtime_error("No villager to tap");
	}
	static void checkSingle() {
		const auto &sel = eng->ui.selected;
		if (sel.size()!=1 || !is_worker(eng->gv.get(sel.front()).type))
			throw std::runtime_error("Direct villager tap failed");
	}
	static ImVec2 occupiedSite() {
		auto size = ImGui::GetIO().DisplaySize;
		for (const auto &unit : eng->gv.entities) {
			if (unit.playerid != eng->cv.playerindex || unit.type != EntityType::town_center) continue;
			for (const auto &tile : eng->ui.display_area)
				if (tile.tx == (int)unit.x && tile.ty == (int)unit.y)
					return ImVec2((tile.bnds.x+tile.bnds.w*.5f)/size.x,(tile.bnds.y+tile.bnds.h*.5f)/size.y);
		}
		throw std::runtime_error("No visible occupied site");
	}
	static void checkDrag(bool valid, SDL_Point *site = nullptr) {
		float x,y;
		int tx,ty;
		auto &ui=eng->ui;
		if (bb::building_preview(x,y)!=bb::house || !ui.tile_at(x,y,tx,ty) ||
		    ui.valid_site(EntityType::house,tx,ty)!=valid)
			throw std::runtime_error("Incorrect build preview or position");
		if (site) *site = SDL_Point{tx,ty};
	}
	static ImVec2 buildSite(SDL_Point &site, bool tap = true) {
		auto &ui = eng->ui;
		if (tap && ui.place_type != (int)EntityType::house) throw std::runtime_error("House icon did not arm construction");
		auto size = ImGui::GetIO().DisplaySize;
		for (auto &tile : ui.display_area) {
			const float px = tile.bnds.x + tile.bnds.w * .5f;
			const float py = tile.bnds.y + tile.bnds.h * .5f;
			const float x = px/size.x, y = py/size.y;
			int tx, ty;
			// Check the tile the real tap resolver will find, not the iterated sprite bounds.
			if (x>.32f && x<.68f && y>.30f && y<.66f && ui.tile_at(px,py,tx,ty) &&
			    ui.valid_site(EntityType::house,tx,ty)) {
				site = SDL_Point{tx,ty};
				return ImVec2(x,y);
			}
		}
		throw std::runtime_error("No buildable tile");
	}
	static bool hasHouse(const SDL_Point *site = nullptr) {
		for (const Entity &u : eng->gv.entities)
			if (u.playerid == eng->cv.playerindex && u.type == EntityType::house && u.is_alive() &&
			    (!site || (int(u.x)==site->x && int(u.y)==site->y))) return true;
		return false;
	}
	static void checkHouse(const SDL_Point *site = nullptr) {
		if (hasHouse(site)) return;
		throw std::runtime_error("Touch placement did not create a house at the expected tile; HUD: " + eng->ui.feedback);
	}
	static void checkMatch() {
		if (!Mix_PlayingMusic() || Mix_VolumeMusic(-1)<=0) throw std::runtime_error("Match soundtrack did not start");
		auto *server = dynamic_cast<Server *>(eng->server.get());
		if (eng->cfg.pace != 1 || !server || server->match_speed() != 1.0)
			throw std::runtime_error("Match must default to 1x");
		printf("[smoke] Default speed %.2fx, %u simulation ticks/second\n", server->match_speed(),DEFAULT_TICKS_PER_SECOND);
		for (const auto &style : pc::buildings)
			for (const auto &era : style)
				for (const auto &model : era) {
					const auto &anim = eng->assets->anim_at((io::DrsId)model.base);
					if (anim.imgs.size() < (model.frame+1)*(anim.dynamic ? MAX_PLAYERS : 1))
						throw std::runtime_error("Missing PC building frame");
				}
		if (old_lang.civ_names.size()!=16 || eng->gv.players.at(1).init.civ!=eng->cfg.civilization)
			throw std::runtime_error("Civilization selection did not reach the match");
		if (eng->gv.t.w != eng->cfg.map_tiles() || eng->gv.players.size() != eng->cfg.opponents + 2u)
			throw std::runtime_error("Match configuration did not reach the client");
		for (unsigned i = 1; i < eng->gv.players.size(); ++i) {
			const unsigned age = i == 1 ? eng->cfg.player_start_age : eng->cfg.ai_start_age;
			if (server->development(i).age != age || eng->gv.hud.ages[i] != age ||
			    eng->gv.players.at(i).age != age)
				throw std::runtime_error("Starting age did not reach simulation, HUD and score");
		}
		if (eng->cfg.team_mode==5) {
			if (eng->ui.display_color(1)!=2 || eng->ui.display_color(2)!=1)
				throw std::runtime_error("Color choice did not reach the match");
			for (unsigned i=1;i<=8;++i)
				if (eng->gv.players.at(i).init.team!=unsigned(eng->cfg.custom_teams[i-1]))
					throw std::runtime_error("Custom teams did not reach the match");
		}
	}
	static bool checkSlots() {
		auto &ui=eng->ui;
		for (unsigned i=1;i<=12;++i)
			if (bb::has_save_game(i)) return false; // Never overwrite existing saves.
		for (int i=0;i<12;++i) {
			if (ui.mobile_panel != bb::save_game) ui.bb_action(bb::save_game);
			ui.bb_action(bb::save_slot_1+i);
			if (!bb::has_save_game(i+1) || ui.mobile_panel!=0)
				throw std::runtime_error("Unable to create a distinct save in slot "+std::to_string(i+1));
		}
		ui.bb_action(bb::save_game);
		ui.bb_action(bb::save_slot_1+11);
		if (ui.confirm_slot!=12 || ui.mobile_panel!=bb::save_game)
			throw std::runtime_error("Missing overwrite confirmation");
		return true;
	}
	static void checkPage(unsigned page) {
		if (eng->ui.mobile_panel!=bb::build_menu || eng->ui.build_page!=page)
			throw std::runtime_error("Construction page did not change");
	}
	static void checkWorkers() {
		const auto &group = eng->ui.selected;
		if (group.size() != 3) throw std::runtime_error("Touch rectangle expected three villagers, got " + std::to_string(group.size()));
		for (auto ref : group) {
			const Entity &unit = eng->gv.get(ref);
			if (!is_worker(unit.type) || unit.playerid != eng->cv.playerindex)
				throw std::runtime_error("Selection included an invalid villager");
		}
	}
	static void checkResearch() {
		auto *host = dynamic_cast<Server *>(eng->server.get());
		if (!host) throw std::runtime_error("Missing local host");
		const auto dev=host->development(eng->cv.playerindex);
		const auto requirement=std::string(aoe::tr("Cần 2 nhà đời "))+std::to_string(dev.age);
		if (!dev.seconds && eng->ui.feedback != requirement)
			throw std::runtime_error("Research button did not start or explain age requirement");
	}
	static void checkOverview(bool open) {
		if ((eng->ui.mobile_panel == bb::overview) != open) throw std::runtime_error("Overview state mismatch");
		if (eng->gv.t.w != 250 || eng->gv.t.h != 250 || eng->gv.players.size() != 9)
			throw std::runtime_error("Expected Birth of Rome with eight players");
		for (unsigned y=0; y<250; ++y) for (unsigned x=0; x<250; ++x)
			if (Terrain::tile_type(eng->gv.t.tile_at(x,y)) == TileType::unexplored)
				throw std::runtime_error("Map transfer incomplete");
	}
	static void checkMenu(bool open) {
		if ((eng->ui.mobile_panel == bb::leave_menu) != open) throw std::runtime_error("Match menu state mismatch");
	}
	static void checkQueue() {
		auto *host = dynamic_cast<Server *>(eng->server.get());
		auto selected = eng->ui.first_selected_entity();
		if (!host || !selected || !host->production(selected->ref).queued)
			throw std::runtime_error("Selected building did not train");
	}
	static void checkMap() {
		if (eng->cam_x < (eng->gv.t.w-1)*eng->tw*.82f)
			throw std::runtime_error("Minimap did not move to the far corner");
	}
};
}

namespace bb {
namespace {
bool cursor_valid = false;
ImVec2 cursor;
int pending_button = 0;
}

void render_smoke_input() {
	// Inject after SDL's desktop pointer polling, just before ImGui::NewFrame().
	// Xvfb has no window manager, so its OS pointer cannot drive a touch UI reliably.
	if (!cursor_valid) return;
	ImGuiIO &io = ImGui::GetIO();
	io.AddMousePosEvent(cursor.x, cursor.y);
	if (pending_button) {
		io.AddMouseButtonEvent(0, pending_button == 1);
		pending_button = 0;
	}
}

bool render_smoke_frame(bool ready, const std::string &error, bool in_game) {
	const char *output = std::getenv("DECHE_RENDER_SMOKE");
	const bool terrain_only = std::getenv("DECHE_TERRAIN_SMOKE") != nullptr;
	if (!output) return false;
	static Uint32 started = SDL_GetTicks();
	static bool saved=false;
	static unsigned original=0, islands=0, sector=0;
	static int home_frames = 0, game_frames = 0, stage = 0, release_after = 0;
	if (!error.empty()) throw std::runtime_error(error);
	if (SDL_GetTicks() - started > 85000) throw std::runtime_error("Rendered game startup timed out");
	auto screenshot = [&](const char *name) {
		int w, h;
		SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(), &w, &h);
		std::vector<unsigned char> pixels((size_t)w * h * 4), row((size_t)w * 4);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		for (int y = 0; y < h / 2; ++y) {
			auto top = pixels.data() + (size_t)y * w * 4;
			auto bottom = pixels.data() + (size_t)(h - y - 1) * w * 4;
			memcpy(row.data(), top, row.size()); memcpy(top, bottom, row.size()); memcpy(bottom, row.data(), row.size());
		}
		size_t size = 0;
		void *png = tdefl_write_image_to_png_file_in_memory(pixels.data(), w, h, 4, &size);
		if (!png) throw std::runtime_error("Cannot encode render screenshot");
		std::filesystem::create_directories(output);
		auto path = std::filesystem::path(output) / name;
		FILE *file = fopen(path.string().c_str(), "wb");
		if (!file) { std::free(png); throw std::runtime_error("Cannot save render screenshot"); }
		fwrite(png, 1, size, file); fclose(file); std::free(png);
		printf("[smoke] saved %s\n", name);
	};
	ImGuiIO &io = ImGui::GetIO();
	auto click = [&](float x, float y) {
		cursor = ImVec2(x,y); cursor_valid = true; pending_button = 1; release_after = 2;
	};
	auto setup = []() {
		auto *p = ImGui::FindWindowByName("###deche-new-game");
		if (!p || !p->Active || p->ScrollMax.y > 2)
			throw std::runtime_error("Missing or overflowing New Game setup");
		return p;
	};
	auto launch = [&]() {
		auto *p = setup();
		const float u = io.DisplaySize.y / 600.f;
		click(p->Pos.x + p->Size.x - 112*u, p->Pos.y + p->Size.y - 39*u);
		++stage;
		game_frames = 0;
	};
	if (ready && !in_game && stage>=4 && stage%2==0) {
		using Smoke = aoe::ui::MobileSmoke;
		++home_frames;
		if (home_frames==1) SDL_SetWindowSize(SDL_GL_GetCurrentWindow(),1280,600);
		if (home_frames==9 && stage==4) {
			Smoke::islandMatch();
			click(640,298);
		}
		if (home_frames==17 && stage==4) {
			auto *p = setup();
			screenshot("island-settings.png");
			click(p->Pos.x + 110, p->Pos.y + p->Size.y - 39); // Back, not Start.
		}
		if (home_frames==26) {
			if (stage==8 && !saved) return true;
			if (stage==8) click(640,380);
			else {
				auto *p = ImGui::FindWindowByName("###deche-new-game");
				if (p && p->Active) throw std::runtime_error("Back did not dismiss New Game");
				click(640,298);
			}
		}
		if (stage==4 && home_frames==34) {
			auto *p = setup();
			click(p->Pos.x + p->Size.x - 160, p->Pos.y + 42); // Rules & starting ages
		}
		if (stage==4 && (home_frames==42 || home_frames==48)) {
			auto *p = setup();
			// These two rows share the same four age columns at 1280x600.
			bool human = home_frames==42;
			float left = p->Pos.x + 20 + 148 + 10, cell = (p->Size.x - 40 - 148 - 10) / 4;
			click(left + (human ? 1.5f : 2.5f)*cell, p->Pos.y + (human ? 98 : 150));
		}
		if (stage==4 && home_frames==56) {
			Smoke::checkAgeChoices();
			screenshot("starting-ages.png");
			launch();
		}
		if (stage==6 && home_frames==34) launch();
		if (stage==8 && home_frames==34) {
			auto *p=ImGui::FindWindowByName(aoe::tr("Chọn ô lưu trận##home"));
			if (!p || !p->Active) throw std::runtime_error("Cannot open load menu");
			screenshot("load-slots.png");
			click(p->Pos.x+p->Size.x*.5f, p->Pos.y+p->Size.y-82);
			++stage; game_frames=0;
		}
	}
	if (ready && !in_game && home_frames == 0 && (stage == 0 || stage == 2))
		SDL_SetWindowSize(SDL_GL_GetCurrentWindow(), stage == 0 ? 1280 : 800, 600);
	if (release_after && --release_after == 0) pending_button = 2;
	if (ready && !in_game && (stage == 0 || stage == 2)) ++home_frames;
	if (stage == 0 && home_frames == 7) click(io.DisplaySize.x/2, io.DisplaySize.y*.77f);
	if (stage == 0 && home_frames >= 15 && home_frames <= 33 && (home_frames-15)%6==0) {
		auto *p = ImGui::FindWindowByName("###deche-home-settings");
		if (!p || !p->Active) throw std::runtime_error("Settings did not open");
		const int tab = (home_frames-15)/6;
		const char *names[] = {"settings.png", "language.png", "about.png", "credits.png"};
		screenshot(names[tab]);
		const float u = io.DisplaySize.y / 600.f;
		if (tab < 3) {
			const float tw = (p->Size.x - (40+188)*u)/4;
			click(p->Pos.x + (20+188)*u + (tab+1.5f)*tw, p->Pos.y + 42*u);
		} else click(p->Pos.x + p->Size.x - 112*u, p->Pos.y + p->Size.y - 39*u);
	}
	if (ready && !in_game && (stage == 0 || stage == 2) && home_frames == 44) {
		screenshot(stage == 0 ? "home.png" : "returned-home.png");
		aoe::ui::MobileSmoke::provision();
		if (stage == 2) aoe::ui::MobileSmoke::largeMatch();
		if (terrain_only) aoe::ui::MobileSmoke::terrainFixture();
		click(io.DisplaySize.x / 2, io.DisplaySize.y * (0.44f + 34.0f / 600.0f));
	}
	if (ready && !in_game && (stage == 0 || stage == 2) && home_frames == 52) {
		screenshot(stage == 0 ? "new-game.png" : "new-game-tablet.png");
		launch();
	}
	if (in_game && stage%2==1) {
		++game_frames;
		if (terrain_only) {
			if (game_frames==30) aoe::ui::MobileSmoke::focusTerrain(0);
			if (game_frames==37) screenshot("slope.png");
			if (game_frames==38) aoe::ui::MobileSmoke::focusTerrain(8);
			if (game_frames==45) { screenshot("slope-panel.png"); return true; }
			return false;
		}
		auto finger = [](Uint32 type, float x, float y, SDL_FingerID id=1) {
			SDL_Event ev{};
			ev.type = type;
			ev.tfinger.fingerId = id;
			ev.tfinger.x = x;
			ev.tfinger.y = y;
			if (SDL_PushEvent(&ev) < 0) throw std::runtime_error("Touch injection failed");
		};
		auto tap = [&](float x, float y) { finger(SDL_FINGERDOWN,x,y); finger(SDL_FINGERUP,x,y); };
		if (stage>=5) {
			using Smoke = aoe::ui::MobileSmoke;
			if (game_frames==50) {
				if (stage==9) {
					Smoke::checkRestored(original);
					screenshot("restored.png");
					return true;
				}
				Smoke::checkMatch();
				tap(.74f,.045f);
			}
			if (game_frames==57) {
				Smoke::checkOverview(true);
				unsigned hash=Smoke::terrainSignature();
				if (stage==7 && islands==hash) throw std::runtime_error("Random terrain repeated across matches");
				if (stage==7 && sector==Smoke::startSector()) throw std::runtime_error("Repeated player starting sector");
				sector=Smoke::startSector();
				islands=hash;
				screenshot(stage==5 ? "islands-a.png" : "islands-b.png");
				tap(.74f,.045f);
			}
			if (game_frames==63) tap(.91f,.048f);
			if (game_frames==69) { tap(.41f,.94f); ++stage; home_frames=0; }
			return false;
		}
		bool wide = stage == 1;
		if (game_frames == 43) {
			auto point = aoe::ui::MobileSmoke::workerPoint();
			tap(point.x,point.y);
		}
		if (game_frames == 49) {
			aoe::ui::MobileSmoke::checkSingle();
			screenshot(wide ? "single.png" : "single-tablet.png");
			tap(.9f,.84f);
		}
		if (game_frames == 60) {
			aoe::ui::MobileSmoke::checkMatch();
			screenshot(wide ? "game.png" : "second-game.png");
			tap(wide ? .40f : .43f, .84f);
		}
		if (game_frames == 65) {
			if (!selection_armed()) throw std::runtime_error("Touch button did not arm selection");
			finger(SDL_FINGERDOWN,.90f,.73f);
			finger(SDL_FINGERMOTION,.10f,.12f);
		}
		if (game_frames == 68) {
			screenshot(wide ? "box.png" : "box-tablet.png");
			finger(SDL_FINGERUP,.10f,.12f);
		}
		// Visual fade-out must not postpone selection until the overlay disappears.
		if (game_frames == 69) aoe::ui::MobileSmoke::checkWorkers();
		if (game_frames == 73) {
			aoe::ui::MobileSmoke::checkWorkers();
			screenshot(wide ? "workers.png" : "workers-tablet.png");
			tap(.55f,.93f);
		}
		if (game_frames>=76 && game_frames<96 && (game_frames-76)%4==0) {
			unsigned page=(game_frames-76)/4;
			aoe::ui::MobileSmoke::checkPage(page);
			if (wide) screenshot(("construction-"+std::to_string(page+1)+".png").c_str());
			tap(.89f,.84f);
		}
		if (game_frames == 96) {
			aoe::ui::MobileSmoke::checkPage(0);
			screenshot(wide ? "build.png" : "build-tablet.png");
			if (wide) tap(.235f,.88f);
			else {
				finger(SDL_FINGERDOWN,.265f,.88f);
				auto blocked = aoe::ui::MobileSmoke::occupiedSite();
				finger(SDL_FINGERMOTION,blocked.x,blocked.y+.07f);
			}
		}
		static ImVec2 drop;
		static SDL_Point house_site{};
		static Uint32 house_order = 0;
		if (!wide && game_frames == 99) {
			aoe::ui::MobileSmoke::checkDrag(false);
			screenshot("drag-blocked.png");
			finger(SDL_FINGERUP,.265f,.88f); // return to toolbar to cancel
		}
		if (!wide && game_frames == 102) {
			drop = aoe::ui::MobileSmoke::buildSite(house_site, false);
			finger(SDL_FINGERDOWN,.265f,.88f);
			finger(SDL_FINGERMOTION,drop.x,drop.y+.07f);
		}
		if (!wide && game_frames == 105) {
			aoe::ui::MobileSmoke::checkDrag(true, &house_site);
			screenshot("drag-valid.png");
			finger(SDL_FINGERUP,drop.x,drop.y+.07f);
			house_order=SDL_GetTicks();
		}
		if (wide && game_frames == 101) {
			auto site = aoe::ui::MobileSmoke::buildSite(house_site);
			tap(site.x,site.y);
			house_order=SDL_GetTicks();
		}
		if (game_frames == 115) {
			// Rendering cadence is independent of the server's placement and the
			// reply reaching the UI. Wait for the exact tile, not N render frames.
			if (!aoe::ui::MobileSmoke::hasHouse(&house_site) && SDL_GetTicks()-house_order < 3000) {
				--game_frames;
				return false;
			}
			aoe::ui::MobileSmoke::checkHouse(&house_site);
			screenshot(wide ? "placed.png" : "placed-tablet.png");
			tap(.89f,.93f);
		}
		if (game_frames == 120) {
			screenshot(wide ? "tech.png" : "tech-tablet.png");
			tap(wide ? .235f : .265f,.88f);
		}
		if (game_frames == 150) {
			aoe::ui::MobileSmoke::checkQueue();
			screenshot(wide ? "queue.png" : "queue-tablet.png");
			tap(.41f,.88f);
		}
		if (game_frames == 180) {
			aoe::ui::MobileSmoke::checkResearch();
			tap(wide ? .145f : .164f,.955f);
		}
		if (game_frames == 186) {
			aoe::ui::MobileSmoke::checkMap();
			if (stage == 3) {
				tap(.90f,.84f); // clear town center
			} else tap(.91f,.048f);
		}
		if (stage == 3 && game_frames>186) {
			if (game_frames == 190) tap(.90f,.88f); // barracks shortcut
			if (game_frames == 195) tap(.265f,.88f); // train
			if (game_frames == 225) {
				aoe::ui::MobileSmoke::checkQueue();
				screenshot("barracks.png");
				SDL_SetWindowSize(SDL_GL_GetCurrentWindow(),1920,900);
			}
			if (game_frames == 231) tap(.90f,.84f);
			if (game_frames == 236) tap(.78f,.85f); // center on the town
			if (game_frames == 242) {
				screenshot("rome-base.png");
				tap(.74f,.045f);
			}
			if (game_frames == 248) {
				aoe::ui::MobileSmoke::checkOverview(true);
				screenshot("rome-map.png");
				tap(.74f,.045f);
			}
			if (game_frames == 254) {
				aoe::ui::MobileSmoke::checkOverview(false);
				finger(SDL_FINGERDOWN,.22f,.42f);
				finger(SDL_FINGERDOWN,.78f,.42f,2);
				finger(SDL_FINGERMOTION,.38f,.42f);
				finger(SDL_FINGERMOTION,.62f,.42f,2);
				finger(SDL_FINGERUP,.38f,.42f);
				finger(SDL_FINGERUP,.62f,.42f,2);
			}
			if (game_frames == 261) {
				if (io.DisplaySize.y < 1400) throw std::runtime_error("Pinch zoom failed");
				screenshot("rome-wide.png");
				tap(.102f,.865f); // center of minimap
			}
			if (game_frames == 268) {
				screenshot("rome-center.png");
				tap(.91f,.048f);
			}
			if (game_frames==274) {
				tap(.41f,.94f);
				stage=4; home_frames=0;
			}
			return false;
		}
		if (game_frames == 189 && stage==1) tap(.72f,.845f);
		if (game_frames == 191) {
			if (Mix_PlayingMusic()) throw std::runtime_error("Mute button did not stop music");
			tap(.72f,.845f);
		}
		if (game_frames == 194) {
			if (!Mix_PlayingMusic()) throw std::runtime_error("Unmute button did not restart music");
			aoe::ui::MobileSmoke::checkMenu(true);
			screenshot("menu.png");
			original=aoe::ui::MobileSmoke::terrainSignature();
			tap(.63f,.94f); // existing Save Match target in the wide pause menu
		}
		if (game_frames == 199) {
			auto *slots = ImGui::FindWindowByName("##SaveSlotsOverlay");
			if (!slots || !slots->Active) throw std::runtime_error("Save slots did not open through the HUD");
			screenshot("save-sheet.png");
			saved = aoe::ui::MobileSmoke::checkSlots();
			tap(.89f,.94f);
		}
		if (game_frames == 204) {
			aoe::ui::MobileSmoke::checkMenu(false);
			tap(.91f,.048f);
		}
		if (game_frames == 209) {
			tap(.41f,.94f);
			stage = 2;
			home_frames = 0;
		}
	}
	return false;
}
} // namespace bb
#endif
