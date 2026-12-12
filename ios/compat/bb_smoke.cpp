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
bool render_smoke_frame(bool ready, const std::string &error, bool in_game) {
	const char *output = std::getenv("DECHE_RENDER_SMOKE");
	if (!output) return false;
	static Uint32 started = SDL_GetTicks();
	static int home_frames = 0, game_frames = 0;
	static bool launched = false;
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
	};
	if (ready && !launched && ++home_frames == 8) {
		screenshot("home.png");
		aoe::sp_player_ui_count = 2; aoe::sp_player_count = 3;
		aoe::eng->bb_quick_game();
		launched = true;
	}
	if (in_game && ++game_frames == 24) { screenshot("game.png"); return true; }
	return false;
}
} // namespace bb
#endif
