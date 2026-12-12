/* iOS glue for the Age of Empires remake: paths, fonts, UI scaling, touch. */
#pragma once

#include <string>
#include <SDL2/SDL.h>

namespace bb {

// Call first thing in main(): SDL hints, working directory, log file.
void init();

// Folder visible in the Files app ("On My iPhone > Đế Chế").
const std::string &documents();

// First folder under Documents that looks like an AoE / RoR install, or "".
std::string find_game_dir();
void import_game_data(bool force = false);
const std::string &data_import_status();
bool extract_game_zip(const std::string &input, const std::string &output, std::string &error);
bool render_smoke_frame(bool ready, const std::string &error, bool in_game);
void render_smoke_input();

// Path of a font: the player's copy of the original font if present
// (Documents/Fonts or the game folder), else a free font shipped in the app.
std::string font(const char *original, const char *fallback);

// After ImGui_ImplSDL2_NewFrame(): make the UI at least 600 logical px tall,
// like the original 800x600 game, and keep the touch mapping in sync.
void frame(SDL_Window *win);

// Touch handling. Returns true when the event was consumed (finger events);
// synthesized mouse events are pushed into SDL's queue.
bool event(SDL_Event &ev, SDL_Window *win);
void tick(SDL_Window *win);

// Called every frame while a game is shown: enables pinch zoom.
void game_frame();
void reset_game_controls();

// Draw the on-screen touch buttons (call while a game is shown, inside the ImGui frame).
void overlay();

// Screen rectangles of the game's top and bottom bars (logical px), so a drag
// that starts on them is not taken as a camera pan.
void hud_rects(int tx, int ty, int tw, int th, int bx, int by, int bw, int bh);

// Next pending button action, 0 if none:
// 1 idle villagers, 2 town center, 3 army, 4 deselect, 5 pause, 6 build menu,
// 7 centre the camera on the town center (sent at game start).
int take_action();
// Report whether an action could be carried out (7 is retried for a while).
void action_done(int action, bool ok);

// Camera pan requested by a two-finger drag since the last call (logical px).
void take_pan(float &dx, float &dy);

void open_url(const char *url);

// <game>/data/<name> if it exists (any letter case), else <game>/data/<alt>.
// EGOPlay-style installs merge Border/Terrain/graphics into graphic.drs.
std::string drs_path(const std::string &game, const char *name, const char *alt);

}
