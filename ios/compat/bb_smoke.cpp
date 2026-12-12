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
		GLint viewport[4];
		glGetIntegerv(GL_VIEWPORT, viewport);
		int w = viewport[2], h = viewport[3];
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
		// Exercise the actual Play button, including its enabled state and hit area.
		cursor = ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y * (0.44f + 34.0f / 600.0f));
		cursor_valid = true;
		pending_button = 1;
		release_after = 2;
		++stage;
		game_frames = 0;
	}
	if (in_game && (stage == 1 || stage == 3) && ++game_frames == 90) {
		screenshot(stage == 1 ? "game.png" : "second-game.png");
		if (stage == 3) return true;
		aoe::eng->trigger_multiplayer_stop();
		stage = 2;
		home_frames = 0;
	}
	return false;
}
} // namespace bb
#endif
