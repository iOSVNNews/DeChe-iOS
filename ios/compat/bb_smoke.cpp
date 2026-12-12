#include "bb_ios.h"

#if !defined(__APPLE__)
#include "bb_gl.h"
#include "../../engine/game/src/engine.hpp"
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
	static void largeMatch() {
		eng->cfg.map_size = 2;
		eng->cfg.opponents = 3;
		eng->cfg.rich_start = true;
	}
	static ImVec2 buildSite() {
		auto &ui = eng->ui;
		if (ui.place_type != (int)EntityType::house) throw std::runtime_error("House icon did not arm construction");
		auto size = ImGui::GetIO().DisplaySize;
		for (auto &tile : ui.display_area) {
			float x = (tile.bnds.x + tile.bnds.w * .5f)/size.x;
			float y = (tile.bnds.y + tile.bnds.h * .5f)/size.y;
			if (x>.32f && x<.68f && y>.30f && y<.66f && ui.valid_site(EntityType::house,tile.tx,tile.ty))
				return ImVec2(x,y);
		}
		throw std::runtime_error("No buildable tile");
	}
	static void checkHouse() {
		for (const Entity &u : eng->gv.entities)
			if (u.playerid == eng->cv.playerindex && u.type == EntityType::house) return;
		throw std::runtime_error("Touch placement never created a house");
	}
	static void checkMatch() {
		if (eng->gv.t.w != eng->cfg.map_tiles() || eng->gv.players.size() != eng->cfg.opponents + 2u)
			throw std::runtime_error("Match configuration did not reach the client");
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
		if (!host || !host->development(eng->cv.playerindex).seconds)
			throw std::runtime_error("Research button did not start a project");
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
	if (!output) return false;
	static Uint32 started = SDL_GetTicks();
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
	if (ready && !in_game && home_frames == 0 && (stage == 0 || stage == 2))
		SDL_SetWindowSize(SDL_GL_GetCurrentWindow(), stage == 0 ? 1280 : 800, 600);
	if (release_after && --release_after == 0) pending_button = 2;
	if (ready && !in_game && (stage == 0 || stage == 2) && ++home_frames == 20) {
		screenshot(stage == 0 ? "home.png" : "returned-home.png");
		if (stage == 2) aoe::ui::MobileSmoke::largeMatch();
		// Exercise the actual Play button, including its enabled state and hit area.
		cursor = ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y * (0.44f + 34.0f / 600.0f));
		cursor_valid = true;
		pending_button = 1;
		release_after = 2;
		++stage;
		game_frames = 0;
	}
	if (in_game && (stage == 1 || stage == 3)) {
		++game_frames;
		auto finger = [](Uint32 type, float x, float y) {
			SDL_Event ev{};
			ev.type = type;
			ev.tfinger.fingerId = 1;
			ev.tfinger.x = x;
			ev.tfinger.y = y;
			if (SDL_PushEvent(&ev) < 0) throw std::runtime_error("Touch injection failed");
		};
		auto tap = [&](float x, float y) { finger(SDL_FINGERDOWN,x,y); finger(SDL_FINGERUP,x,y); };
		bool wide = stage == 1;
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
		if (game_frames == 73) {
			aoe::ui::MobileSmoke::checkWorkers();
			screenshot(wide ? "workers.png" : "workers-tablet.png");
			tap(.55f,.93f);
		}
		if (game_frames == 76) {
			screenshot(wide ? "build.png" : "build-tablet.png");
			tap(wide ? .235f : .265f,.88f);
		}
		if (game_frames == 78) {
			auto site = aoe::ui::MobileSmoke::buildSite();
			tap(site.x,site.y);
		}
		if (game_frames == 95) {
			aoe::ui::MobileSmoke::checkHouse();
			screenshot(wide ? "placed.png" : "placed-tablet.png");
			tap(.89f,.93f);
		}
		if (game_frames == 99) {
			screenshot(wide ? "tech.png" : "tech-tablet.png");
			tap(.31f,.93f);
		}
		if (game_frames == 130) {
			aoe::ui::MobileSmoke::checkResearch();
			tap(wide ? .145f : .164f,.955f);
		}
		if (game_frames == 136) {
			aoe::ui::MobileSmoke::checkMap();
			if (stage == 3) return true;
			tap(.91f,.048f);
		}
		if (game_frames == 141) {
			tap(.41f,.94f);
			stage = 2;
			home_frames = 0;
		}
	}
	return false;
}
} // namespace bb
#endif
