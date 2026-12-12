#include "bb_ios.h"

#include <imgui.h>
#include <imgui_internal.h>

#define MINIZ_HEADER_FILE_ONLY
#include <miniz.c>   // implementation is compiled in legacy/scenario.cpp

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace bb {

namespace {

std::string g_docs;
float g_lw = 0, g_lh = 0;           // logical UI size
float g_sx = 1, g_sy = 1;           // logical px per window point
float g_zoom = 1.0f;                 // pinch zoom while in a game (1 = 600 logical px tall)
Uint32 g_game_tick = 0;              // last frame the engine was showing a game

bool is_dir(const std::string &p) {
	struct stat st;
	return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool is_file(const std::string &p) {
	struct stat st;
	return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string lower(std::string s) {
	for (char &c : s) c = (char)tolower((unsigned char)c);
	return s;
}

// Case-insensitive lookup of one entry in a folder.
std::string child(const std::string &dir, const char *name) {
	DIR *d = opendir(dir.c_str());
	if (!d) return "";
	std::string want = lower(name), found;
	while (dirent *e = readdir(d)) {
		if (lower(e->d_name) == want) { found = dir + "/" + e->d_name; break; }
	}
	closedir(d);
	return found;
}

bool looks_like_game(const std::string &dir) {
	std::string data = child(dir, "data");
	return !data.empty() && is_dir(data) && !child(data, "interfac.drs").empty()
		&& (!child(data, "graphics.drs").empty() || !child(data, "graphic.drs").empty())
		&& !child(dir, "language.dll").empty();
}

const char *kReadme =
	"DE CHE (Age of Empires 1 / Rise of Rome) cho iPhone\n"
	"====================================================\n\n"
	"Chep thu muc game Age of Empires cua ban vao day (ngay trong thu muc nay),\n"
	"vi du: Tep > Tren iPhone > De Che > Age of Empires\n"
	"Hoac chep file .zip cua thu muc game vao day: app tu giai nen khi mo.\n\n"
	"Thu muc game can co:\n"
	"  - language.dll\n"
	"  - data/  (Interfac.drs, Border.drs, Terrain.drs, graphics.drs, sounds.drs, ...)\n"
	"  - sound/ (khong bat buoc)\n\n"
	"Font goc (khong bat buoc): chep COPRGTB.TTF, COPRGTL.TTF, ARIAL.TTF vao thu muc Fonts.\n"
	"Mo lai app sau khi chep xong. Log loi: log.txt\n";

} // namespace

const std::string &documents() { return g_docs; }

void init() {
	const char *home = getenv("HOME");
#if defined(__APPLE__)
	g_docs = std::string(home ? home : ".") + "/Documents";
#else
	g_docs = std::string(home ? home : ".") + "/DeCheDocuments";  // Linux test build
#endif
	mkdir(g_docs.c_str(), 0755);
	mkdir((g_docs + "/Fonts").c_str(), 0755);
	chdir(g_docs.c_str());

	std::string log = g_docs + "/log.txt";
	freopen(log.c_str(), "w", stdout);
	freopen(log.c_str(), "a", stderr);
	setvbuf(stdout, nullptr, _IOLBF, 0);
	setvbuf(stderr, nullptr, _IONBF, 0);

	std::string readme = g_docs + "/HUONG DAN.txt";
	if (!is_file(readme)) {
		if (FILE *f = fopen(readme.c_str(), "w")) { fputs(kReadme, f); fclose(f); }
	}

	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
	SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
	SDL_SetHint(SDL_HINT_IDLE_TIMER_DISABLED, "1");
	printf("[ios] documents: %s\n", g_docs.c_str());
}

// Extract every .zip found directly in Documents into Documents/<name>/,
// then delete the zip (the player keeps the original on the computer).
static void import_zips() {
	DIR *d = opendir(g_docs.c_str());
	if (!d) return;
	std::vector<std::string> zips;
	while (dirent *e = readdir(d)) {
		std::string n = e->d_name;
		if (n.size() > 4 && lower(n.substr(n.size() - 4)) == ".zip") zips.push_back(n);
	}
	closedir(d);
	for (const std::string &name : zips) {
		std::string zpath = g_docs + "/" + name, out = g_docs + "/" + name.substr(0, name.size() - 4);
		mz_zip_archive zip;
		memset(&zip, 0, sizeof zip);
		if (!mz_zip_reader_init_file(&zip, zpath.c_str(), 0)) { printf("[ios] cannot open %s\n", zpath.c_str()); continue; }
		mkdir(out.c_str(), 0755);
		bool ok = true;
		unsigned n = mz_zip_reader_get_num_files(&zip);
		printf("[ios] extracting %s (%u entries)\n", name.c_str(), n);
		for (unsigned i = 0; i < n && ok; ++i) {
			mz_zip_archive_file_stat st;
			if (!mz_zip_reader_file_stat(&zip, i, &st)) { ok = false; break; }
			std::string rel = st.m_filename;
			for (char &c : rel) if (c == '\\') c = '/';
			if (rel.find("..") != std::string::npos || rel.empty() || rel[0] == '/') continue;
			std::string dst = out + "/" + rel;
			for (size_t pos = out.size() + 1; (pos = dst.find('/', pos)) != std::string::npos; ++pos)
				mkdir(dst.substr(0, pos).c_str(), 0755);
			if (mz_zip_reader_is_file_a_directory(&zip, i) || rel.back() == '/') { mkdir(dst.c_str(), 0755); continue; }
			// miniz v1.09 can report a false CRC failure after writing the file
			// correctly, so check the written size instead of the return value.
			mz_zip_reader_extract_to_file(&zip, i, dst.c_str(), 0);
			struct stat written;
			if (stat(dst.c_str(), &written) != 0 || (mz_uint64)written.st_size != st.m_uncomp_size) {
				printf("[ios] failed: %s\n", rel.c_str());
				ok = false;
			}
		}
		mz_zip_reader_end(&zip);
		if (ok) { remove(zpath.c_str()); printf("[ios] extracted to %s\n", out.c_str()); }
	}
}

std::string find_game_dir() {
	static bool imported = false;
	if (!imported) { imported = true; import_zips(); }
	if (looks_like_game(g_docs)) return g_docs;
	std::vector<std::string> level = {g_docs};
	for (int depth = 0; depth < 2; ++depth) {
		std::vector<std::string> next;
		for (const std::string &dir : level) {
			DIR *d = opendir(dir.c_str());
			if (!d) continue;
			while (dirent *e = readdir(d)) {
				if (e->d_name[0] == '.') continue;
				std::string p = dir + "/" + e->d_name;
				if (!is_dir(p)) continue;
				if (looks_like_game(p)) { closedir(d); printf("[ios] game dir: %s\n", p.c_str()); return p; }
				next.push_back(p);
			}
			closedir(d);
		}
		level.swap(next);
	}
	printf("[ios] no game dir found under %s\n", g_docs.c_str());
	return "";
}

std::string font(const char *original, const char *fallback) {
	for (const std::string &dir : {g_docs + "/Fonts", g_docs}) {
		std::string p = child(dir, original);
		if (!p.empty()) return p;
	}
	std::string game = find_game_dir();
	if (!game.empty()) {
		std::string p = child(game, original);
		if (!p.empty()) return p;
	}
	char *base = SDL_GetBasePath();
	std::string path = std::string(base ? base : "./") + "fonts/" + fallback;
	SDL_free(base);
	return path;
}

void frame(SDL_Window *win) {
	int w = 0, h = 0, fw = 0, fh = 0;
	SDL_GetWindowSize(win, &w, &h);
	SDL_GL_GetDrawableSize(win, &fw, &fh);
	if (w <= 0 || h <= 0) return;
	static int last_w = -1, last_h = -1;
	if (w != last_w || h != last_h) {
		printf("[ios] window %dx%d points, %dx%d pixels\n", w, h, fw, fh);
		last_w = w; last_h = h;
	}
	bool in_game = g_game_tick && SDL_GetTicks() - g_game_tick < 500;
	if (!in_game) g_zoom = 1.0f;
	float target_h = in_game ? 600.0f / g_zoom : 600.0f;
	float scale = h < target_h || in_game ? target_h / h : 1.0f;
	g_lw = std::floor(w * scale);
	g_lh = std::floor(h * scale);
	g_sx = g_lw / w;
	g_sy = g_lh / h;
	ImGuiIO &io = ImGui::GetIO();
	static bool styled = false;
	if (!styled) {
		ImGuiStyle &st = ImGui::GetStyle();
		st.TouchExtraPadding = ImVec2(6, 6);
		st.ScrollbarSize = std::max(st.ScrollbarSize, 20.0f);
		st.GrabMinSize = std::max(st.GrabMinSize, 18.0f);
		st.FramePadding = ImVec2(std::max(st.FramePadding.x, 10.0f), std::max(st.FramePadding.y, 7.0f));
		st.ItemSpacing = ImVec2(std::max(st.ItemSpacing.x, 10.0f), std::max(st.ItemSpacing.y, 8.0f));
		st.FrameRounding = st.GrabRounding = 6.0f;
		st.WindowRounding = st.PopupRounding = st.ChildRounding = 8.0f;
		st.FrameBorderSize = 1.0f;
		// Bronze and gold, like the game's own art, with clear contrast for touch.
		ImVec4 *c = st.Colors;
		c[ImGuiCol_Button]           = ImVec4(0.44f, 0.29f, 0.11f, 0.95f);
		c[ImGuiCol_ButtonHovered]    = ImVec4(0.60f, 0.41f, 0.16f, 1.00f);
		c[ImGuiCol_ButtonActive]     = ImVec4(0.80f, 0.58f, 0.22f, 1.00f);
		c[ImGuiCol_FrameBg]          = ImVec4(0.18f, 0.12f, 0.06f, 0.90f);
		c[ImGuiCol_FrameBgHovered]   = ImVec4(0.28f, 0.19f, 0.09f, 0.95f);
		c[ImGuiCol_FrameBgActive]    = ImVec4(0.36f, 0.25f, 0.11f, 1.00f);
		c[ImGuiCol_Header]           = ImVec4(0.44f, 0.29f, 0.11f, 0.85f);
		c[ImGuiCol_HeaderHovered]    = ImVec4(0.60f, 0.41f, 0.16f, 0.95f);
		c[ImGuiCol_HeaderActive]     = ImVec4(0.80f, 0.58f, 0.22f, 1.00f);
		c[ImGuiCol_Border]           = ImVec4(0.90f, 0.75f, 0.45f, 0.55f);
		c[ImGuiCol_CheckMark]        = ImVec4(1.00f, 0.85f, 0.40f, 1.00f);
		c[ImGuiCol_SliderGrab]       = ImVec4(0.95f, 0.75f, 0.35f, 1.00f);
		c[ImGuiCol_SliderGrabActive] = ImVec4(1.00f, 0.88f, 0.50f, 1.00f);
		c[ImGuiCol_PopupBg]          = ImVec4(0.14f, 0.10f, 0.05f, 0.96f);
		c[ImGuiCol_Text]             = ImVec4(1.00f, 0.95f, 0.84f, 1.00f);
		styled = true;
	}
	// Show the on-screen keyboard while a text box is focused.
	if (io.WantTextInput && !SDL_IsTextInputActive()) SDL_StartTextInput();
	else if (!io.WantTextInput && SDL_IsTextInputActive()) SDL_StopTextInput();
	io.DisplaySize = ImVec2(g_lw, g_lh);
	if (fw > 0 && fh > 0)
		io.DisplayFramebufferScale = ImVec2(fw / g_lw, fh / g_lh);
}

// ------------------------------------------------------------------ touch
//
// Menus:  tap = click, drag = drag (sliders, lists), hold = right click.
// In a game (like a mobile RTS):
//   tap                  select a unit, or give the selected units an order
//   drag one finger      scroll the map
//   hold, then drag      box-select several units
//   two fingers          scroll; pinch to zoom
// Drags that start on the game's bars or on a window still act as a mouse drag.
namespace {

constexpr Uint32 kSynth = 0x5BB;     // 'which' of the mouse events we create
constexpr float kMove = 14.0f;       // logical px before a press becomes a drag
constexpr Uint32 kHoldMs = 380;      // hold this long for box select / right click

enum class Mode { none, pending, drag, pan1, box, pan, held, button };

struct Finger { float x, y; };      // normalized 0..1
struct Rect { float x, y, w, h; bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; } };

std::map<SDL_FingerID, Finger> g_fingers;
Mode g_mode = Mode::none;
bool g_on_ui = false;                // press started on a bar / window / button
float g_x0 = 0, g_y0 = 0;            // where the press started (logical)
float g_lx = 0, g_ly = 0;            // last position for one-finger pan
Uint32 g_t0 = 0;
float g_cx = 0, g_cy = 0;            // two-finger centroid (normalized)
float g_pinch_d0 = 0, g_zoom0 = 1;   // pinch start distance (window points) and zoom
std::mutex g_pan_lock;
float g_pan_x = 0, g_pan_y = 0;
std::vector<Rect> g_ui_rects;        // filled every game frame
Rect g_hud_top{}, g_hud_bottom{};
std::vector<int> g_actions;
Uint32 g_game_start = 0;
float g_box_x = -1, g_box_y = -1;    // hold indicator
struct Button { Rect r; int action; };
std::vector<Button> g_buttons;       // on-screen buttons of the last frame
int g_pressed = -1;                  // index of the button under the finger

bool in_game() { return g_game_tick && SDL_GetTicks() - g_game_tick < 500; }

int button_at(float x, float y) {
	if (!in_game()) return -1;
	for (size_t i = 0; i < g_buttons.size(); ++i)
		if (g_buttons[i].r.has(x, y)) return (int)i;
	return -1;
}

bool on_ui(float x, float y) {
	if (g_hud_top.has(x, y) || g_hud_bottom.has(x, y)) return true;
	for (const Rect &r : g_ui_rects)
		if (r.has(x, y)) return true;
	return false;
}

void push_motion(SDL_Window *win, float x, float y) {
	SDL_Event e{};
	e.type = SDL_MOUSEMOTION;
	e.motion.windowID = SDL_GetWindowID(win);
	e.motion.which = kSynth;
	e.motion.x = (Sint32)x;
	e.motion.y = (Sint32)y;
	SDL_PushEvent(&e);
}

void push_button(SDL_Window *win, Uint8 button, bool down, float x, float y) {
	SDL_Event e{};
	e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
	e.button.windowID = SDL_GetWindowID(win);
	e.button.which = kSynth;
	e.button.button = button;
	e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
	e.button.clicks = 1;
	e.button.x = (Sint32)x;
	e.button.y = (Sint32)y;
	SDL_PushEvent(&e);
}

void click(SDL_Window *win, Uint8 button, float x, float y) {
	push_motion(win, x, y);
	push_button(win, button, true, x, y);
	push_button(win, button, false, x, y);
}

void centroid(float &x, float &y) {
	x = y = 0;
	for (auto &kv : g_fingers) { x += kv.second.x; y += kv.second.y; }
	if (!g_fingers.empty()) { x /= g_fingers.size(); y /= g_fingers.size(); }
}

float spread(SDL_Window *win) {
	if (g_fingers.size() < 2) return 0;
	int w = 1, h = 1;
	SDL_GetWindowSize(win, &w, &h);
	auto a = g_fingers.begin(), b = std::next(a);
	return std::hypot((a->second.x - b->second.x) * w, (a->second.y - b->second.y) * h);
}

void add_pan(float dx, float dy) {
	std::lock_guard<std::mutex> lk(g_pan_lock);
	g_pan_x += dx; g_pan_y += dy;
}

} // namespace

bool event(SDL_Event &ev, SDL_Window *win) {
	if (g_lw <= 0) frame(win);
#ifndef __APPLE__
	// Desktop test hook: BB_MOUSE_TOUCH=1 turns the left mouse button into a finger.
	static const bool mouse_touch = getenv("BB_MOUSE_TOUCH") != nullptr;
	static bool mouse_finger = false;
	if (mouse_touch && (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP || ev.type == SDL_MOUSEMOTION) &&
	    ev.button.which != kSynth) {
		int w = 1, h = 1;
		SDL_GetWindowSize(win, &w, &h);
		SDL_Event f{};
		bool send = false;
		if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
			f.type = SDL_FINGERDOWN; mouse_finger = send = true;
			f.tfinger.x = (float)ev.button.x / w; f.tfinger.y = (float)ev.button.y / h;
		} else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT && mouse_finger) {
			f.type = SDL_FINGERUP; mouse_finger = false; send = true;
			f.tfinger.x = (float)ev.button.x / w; f.tfinger.y = (float)ev.button.y / h;
		} else if (ev.type == SDL_MOUSEMOTION && mouse_finger) {
			f.type = SDL_FINGERMOTION; send = true;
			f.tfinger.x = (float)ev.motion.x / w; f.tfinger.y = (float)ev.motion.y / h;
		}
		if (send) {
			f.tfinger.fingerId = 1;
			return event(f, win);
		}
		return true;
	}
#endif
	switch (ev.type) {
	case SDL_MOUSEMOTION:
		if (ev.motion.which != kSynth) {  // a real mouse/trackpad (iPad)
			ev.motion.x = (Sint32)(ev.motion.x * g_sx); ev.motion.y = (Sint32)(ev.motion.y * g_sy);
		}
		return false;
	case SDL_MOUSEBUTTONDOWN:
	case SDL_MOUSEBUTTONUP:
		if (ev.button.which != kSynth) {
			ev.button.x = (Sint32)(ev.button.x * g_sx); ev.button.y = (Sint32)(ev.button.y * g_sy);
			int b = button_at(ev.button.x, ev.button.y);
			if (b >= 0 && ev.button.button == SDL_BUTTON_LEFT) {
				if (ev.type == SDL_MOUSEBUTTONDOWN) g_pressed = b;
				else if (g_pressed == b) { g_actions.push_back(g_buttons[b].action); g_pressed = -1; }
				return true;
			}
			if (ev.type == SDL_MOUSEBUTTONUP) g_pressed = -1;
		}
		return false;
	case SDL_FINGERDOWN: {
		float x = ev.tfinger.x * g_lw, y = ev.tfinger.y * g_lh;
		g_fingers[ev.tfinger.fingerId] = Finger{ev.tfinger.x, ev.tfinger.y};
		if (g_fingers.size() == 1 && (g_pressed = button_at(x, y)) >= 0) {
			g_mode = Mode::button;
		} else if (g_fingers.size() == 1) {
			g_mode = Mode::pending; g_x0 = g_lx = x; g_y0 = g_ly = y; g_t0 = SDL_GetTicks();
			g_on_ui = !in_game() || on_ui(x, y);
			push_motion(win, x, y);
		} else if (g_fingers.size() == 2 && g_mode != Mode::button) {
			if (g_mode == Mode::drag || g_mode == Mode::box) push_button(win, SDL_BUTTON_LEFT, false, g_lx, g_ly);
			g_box_x = -1;
			g_mode = Mode::pan;
			centroid(g_cx, g_cy);
			g_pinch_d0 = spread(win);
			g_zoom0 = g_zoom;
		}
		return true;
	}
	case SDL_FINGERMOTION: {
		auto it = g_fingers.find(ev.tfinger.fingerId);
		if (it == g_fingers.end()) return true;
		float x = ev.tfinger.x * g_lw, y = ev.tfinger.y * g_lh;
		it->second = Finger{ev.tfinger.x, ev.tfinger.y};
		if (g_mode == Mode::pending && std::hypot(x - g_x0, y - g_y0) > kMove) {
			if (g_on_ui) {
				// Mouse drag: sliders, scroll bars, box select on menus.
				push_motion(win, g_x0, g_y0);
				push_button(win, SDL_BUTTON_LEFT, true, g_x0, g_y0);
				g_mode = Mode::drag;
			} else {
				g_mode = Mode::pan1;  // scroll the map with one finger
			}
		}
		if (g_mode == Mode::drag || g_mode == Mode::box) {
			push_motion(win, x, y);
			g_lx = x; g_ly = y;
		} else if (g_mode == Mode::pan1) {
			add_pan(x - g_lx, y - g_ly);
			g_lx = x; g_ly = y;
		} else if (g_mode == Mode::pan && g_fingers.size() >= 2) {
			float cx, cy;
			centroid(cx, cy);
			add_pan((cx - g_cx) * g_lw, (cy - g_cy) * g_lh);
			g_cx = cx; g_cy = cy;
			// Pinch: spreading the fingers zooms in, pinching zooms out.
			float d = spread(win);
			if (g_pinch_d0 > 20 && d > 0)
				g_zoom = std::min(1.3f, std::max(0.6f, g_zoom0 * d / g_pinch_d0));
		}
		return true;
	}
	case SDL_FINGERUP: {
		auto it = g_fingers.find(ev.tfinger.fingerId);
		float x = ev.tfinger.x * g_lw, y = ev.tfinger.y * g_lh;
		if (it != g_fingers.end()) g_fingers.erase(it);
		if (g_mode == Mode::button) {
			if (g_pressed >= 0 && button_at(x, y) == g_pressed)
				g_actions.push_back(g_buttons[g_pressed].action);
			g_pressed = -1;
			if (g_fingers.empty()) g_mode = Mode::none;
		} else if (g_mode == Mode::pending) {
			click(win, SDL_BUTTON_LEFT, g_x0, g_y0);  // a tap
			g_mode = Mode::none;
		} else if (g_mode == Mode::drag || g_mode == Mode::box) {
			push_motion(win, x, y);
			push_button(win, SDL_BUTTON_LEFT, false, x, y);
			g_mode = Mode::none;
			g_box_x = -1;
		} else if (g_mode == Mode::pan) {
			if (g_fingers.empty()) g_mode = Mode::none;
			else { centroid(g_cx, g_cy); g_pinch_d0 = spread(win); g_zoom0 = g_zoom; }
		} else if (g_fingers.empty()) {
			g_mode = Mode::none;
		}
		return true;
	}
	case SDL_MULTIGESTURE:
	case SDL_DOLLARGESTURE:
	case SDL_DOLLARRECORD:
		return true;
	default:
		return false;
	}
}

void tick(SDL_Window *win) {
	if (g_mode == Mode::pending && g_fingers.size() == 1 && SDL_GetTicks() - g_t0 >= kHoldMs) {
		if (!g_on_ui) {
			// Long press on the map: start a selection box from here.
			push_motion(win, g_x0, g_y0);
			push_button(win, SDL_BUTTON_LEFT, true, g_x0, g_y0);
			g_lx = g_x0; g_ly = g_y0;
			g_box_x = g_x0; g_box_y = g_y0;
			g_mode = Mode::box;
		} else if (!in_game()) {
			click(win, SDL_BUTTON_RIGHT, g_x0, g_y0);
			g_mode = Mode::held;
		}
	}
}

void game_frame() {
	Uint32 now = SDL_GetTicks();
	if (!in_game()) {
		// A new game: centre the camera on our town center.
		g_game_start = now ? now : 1;
		g_zoom = 1.0f;
		g_actions.clear();
		g_actions.push_back(7);
	}
	g_game_tick = now ? now : 1;
}

int take_action() {
	if (g_actions.empty()) return 0;
	int a = g_actions.front();
	g_actions.erase(g_actions.begin());
	return a;
}

void action_done(int action, bool ok) {
	if (action == 7 && !ok && SDL_GetTicks() - g_game_start < 6000)
		g_actions.push_back(7);
}

void hud_rects(int tx, int ty, int tw, int th, int bx, int by, int bw, int bh) {
	g_hud_top = Rect{(float)tx, (float)ty, (float)tw, (float)th};
	g_hud_bottom = Rect{(float)bx, (float)by, (float)bw, (float)bh};
}

enum class Icon { villager, army, home, none, pause };

static ImU32 scale_rgb(ImU32 c, float f, int alpha = -1) {
	int r = (int)std::min(255.0f, ((c >> IM_COL32_R_SHIFT) & 255) * f);
	int g = (int)std::min(255.0f, ((c >> IM_COL32_G_SHIFT) & 255) * f);
	int b = (int)std::min(255.0f, ((c >> IM_COL32_B_SHIFT) & 255) * f);
	int a = alpha >= 0 ? alpha : (int)((c >> IM_COL32_A_SHIFT) & 255);
	return IM_COL32(r, g, b, a);
}

static void draw_icon(ImDrawList *dl, Icon icon, ImVec2 c, float r, ImU32 col) {
	const float t = std::max(2.0f, r * 0.13f);  // stroke width
	switch (icon) {
	case Icon::villager: {  // a worker with a hammer
		dl->AddCircleFilled(ImVec2(c.x - r * 0.12f, c.y - r * 0.38f), r * 0.17f, col, 16);
		dl->AddQuadFilled(ImVec2(c.x - r * 0.40f, c.y + r * 0.42f), ImVec2(c.x - r * 0.30f, c.y - r * 0.15f),
		                  ImVec2(c.x + r * 0.06f, c.y - r * 0.15f), ImVec2(c.x + r * 0.16f, c.y + r * 0.42f), col);
		dl->AddLine(ImVec2(c.x + r * 0.08f, c.y - r * 0.05f), ImVec2(c.x + r * 0.42f, c.y - r * 0.40f), col, t * 0.8f);
		dl->AddRectFilled(ImVec2(c.x + r * 0.28f, c.y - r * 0.58f), ImVec2(c.x + r * 0.56f, c.y - r * 0.36f), col, r * 0.04f);
		break;
	}
	case Icon::army: {  // two crossed swords
		for (int sgn = -1; sgn <= 1; sgn += 2) {
			ImVec2 h(c.x - sgn * r * 0.48f, c.y + r * 0.48f), tip(c.x + sgn * r * 0.50f, c.y - r * 0.50f);
			ImVec2 d(tip.x - h.x, tip.y - h.y);
			float len = std::sqrt(d.x * d.x + d.y * d.y);
			d.x /= len; d.y /= len;
			ImVec2 n(-d.y, d.x);
			ImVec2 g(h.x + d.x * r * 0.30f, h.y + d.y * r * 0.30f);
			// blade (tapered), guard, grip, pommel
			dl->AddTriangleFilled(ImVec2(g.x + n.x * t * 0.6f, g.y + n.y * t * 0.6f), ImVec2(g.x - n.x * t * 0.6f, g.y - n.y * t * 0.6f), tip, col);
			dl->AddLine(ImVec2(g.x + n.x * r * 0.22f, g.y + n.y * r * 0.22f), ImVec2(g.x - n.x * r * 0.22f, g.y - n.y * r * 0.22f), col, t);
			dl->AddLine(h, g, col, t * 0.9f);
			dl->AddCircleFilled(h, t * 0.8f, col, 12);
		}
		break;
	}
	case Icon::home: {  // house
		dl->AddTriangleFilled(ImVec2(c.x, c.y - r * 0.55f), ImVec2(c.x - r * 0.55f, c.y - r * 0.02f),
		                      ImVec2(c.x + r * 0.55f, c.y - r * 0.02f), col);
		dl->AddRectFilled(ImVec2(c.x - r * 0.38f, c.y - r * 0.04f), ImVec2(c.x + r * 0.38f, c.y + r * 0.48f), col);
		dl->AddRectFilled(ImVec2(c.x - r * 0.10f, c.y + r * 0.14f), ImVec2(c.x + r * 0.10f, c.y + r * 0.48f), IM_COL32(40, 28, 14, 255));
		break;
	}
	case Icon::none: {  // X
		float k = r * 0.38f;
		dl->AddLine(ImVec2(c.x - k, c.y - k), ImVec2(c.x + k, c.y + k), col, t * 1.2f);
		dl->AddLine(ImVec2(c.x - k, c.y + k), ImVec2(c.x + k, c.y - k), col, t * 1.2f);
		break;
	}
	case Icon::pause: {
		float w = r * 0.18f, h = r * 0.42f;
		dl->AddRectFilled(ImVec2(c.x - w * 2.0f, c.y - h), ImVec2(c.x - w * 0.6f, c.y + h), col, w * 0.3f);
		dl->AddRectFilled(ImVec2(c.x + w * 0.6f, c.y - h), ImVec2(c.x + w * 2.0f, c.y + h), col, w * 0.3f);
		break;
	}
	}
}

// A round game button: dark bronze disc, coloured ring, icon, label underneath.
static void round_button(ImDrawList *dl, Icon icon, const char *label, ImVec2 c, float r, ImU32 tint, bool held) {
	const float k = held ? 0.92f : 1.0f;  // pressed buttons shrink a little
	const float rr = r * k;
	dl->AddCircleFilled(ImVec2(c.x + r * 0.06f, c.y + r * 0.10f), rr * 1.04f, IM_COL32(0, 0, 0, 110), 40);  // shadow
	dl->AddCircleFilled(c, rr, held ? scale_rgb(tint, 0.55f, 245) : IM_COL32(52, 38, 22, 235), 40);
	dl->AddCircleFilled(ImVec2(c.x, c.y - rr * 0.18f), rr * 0.78f, held ? scale_rgb(tint, 0.70f, 120) : IM_COL32(92, 70, 42, 120), 40);  // soft highlight
	dl->AddCircle(c, rr, IM_COL32(230, 196, 120, 255), 40, std::max(2.0f, r * 0.07f));                 // gold rim
	dl->AddCircle(c, rr - std::max(3.0f, r * 0.12f), tint, 40, std::max(2.0f, r * 0.09f));           // colour ring
	draw_icon(dl, icon, c, rr * 0.82f, held ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 244, 214, 255));
	if (label && *label) {
		ImFont *f = ImGui::GetFont();
		float fs = std::max(ImGui::GetFontSize(), r * 0.55f);
		ImVec2 ts = f->CalcTextSizeA(fs, 1e9f, 0, label);
		ImVec2 p(c.x - ts.x / 2, c.y + r + r * 0.12f);
		dl->AddRectFilled(ImVec2(p.x - 6, p.y - 1), ImVec2(p.x + ts.x + 6, p.y + ts.y + 1), IM_COL32(0, 0, 0, 170), (ts.y + 2) / 2);
		dl->AddText(f, fs, ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 255), label);
		dl->AddText(f, fs, p, IM_COL32(255, 238, 190, 255), label);
		dl->AddText(f, fs, ImVec2(p.x + 0.6f, p.y), IM_COL32(255, 238, 190, 255), label);  // a touch bolder
	}
}

void overlay() {
	ImGuiIO &io = ImGui::GetIO();
	const float W = io.DisplaySize.x, H = io.DisplaySize.y;
	// The buttons keep the same size on screen whatever the zoom.
	const float u = H / 600.0f;
	const float top = g_hud_top.h > 0 ? g_hud_top.y + g_hud_top.h : 0;
	const float bottom = g_hud_bottom.h > 0 ? g_hud_bottom.y : H;

	// Drawn on top of everything; presses are handled in event(), so the map
	// underneath keeps getting its touches.
	ImDrawList *dl = ImGui::GetForegroundDrawList();
	std::vector<Rect> rects;
	std::vector<Button> buttons;

	auto add = [&](Icon icon, const char *label, ImVec2 c, float rr, ImU32 tint, int action) {
		int idx = (int)buttons.size();
		round_button(dl, icon, label, c, rr, tint, g_mode == Mode::button && g_pressed == idx);
		float lab = label ? rr * 0.7f : 0;
		Rect hit{c.x - rr - 6, c.y - rr - 6, 2 * rr + 12, 2 * rr + 12 + lab};
		buttons.push_back(Button{hit, action});
		rects.push_back(hit);
	};
	struct Btn { Icon icon; const char *label; int action; ImU32 tint; };
	static const Btn right[] = {
		{Icon::villager, "N\xC3\xB4ng d\xC3\xA2n r\xE1\xBA\xA3nh", 1, IM_COL32(110, 215, 110, 255)},
		{Icon::army, "Ch\xE1\xBB\x8Dn qu\xC3\xA2n", 3, IM_COL32(235, 95, 75, 255)},
		{Icon::home, "Nh\xC3\xA0 ch\xC3\xADnh", 2, IM_COL32(95, 160, 245, 255)},
		{Icon::none, "B\xE1\xBB\x8F ch\xE1\xBB\x8Dn", 4, IM_COL32(190, 190, 190, 255)},
	};
	const float gap = 8.0f * u;
	float avail = bottom - top - 2 * gap;
	float r = std::min(32.0f * u, avail / 4.0f / 2.7f);
	float step = avail / 4.0f;
	float x = W - std::max(r, 52.0f * u) - gap;
	float y = top + gap + step / 2 - r * 0.3f;
	for (const Btn &b : right) {
		add(b.icon, b.label, ImVec2(x, y), r, b.tint, b.action);
		y += step;
	}
	// Pause, top left under the bar.
	{
		float pr = 24.0f * u;
		add(Icon::pause, nullptr, ImVec2(gap + pr + 4 * u, top + gap + pr + 4 * u), pr, IM_COL32(240, 200, 90, 255), 5);
	}

	// Long-press feedback: a ring where the selection box starts.
	if (g_mode == Mode::box && g_box_x >= 0) {
		dl->AddCircle(ImVec2(g_box_x, g_box_y), 22.0f, IM_COL32(255, 255, 255, 220), 24, 3.0f);
	}
	// Short how-to at the start of a game.
	Uint32 since = SDL_GetTicks() - g_game_start;
	if (since < 9000) {
		const char *tips[] = {
			"Ch\xE1\xBA\xA1m l\xC3\xADnh \xC4\x91\xE1\xBB\x83 ch\xE1\xBB\x8Dn, ch\xE1\xBA\xA1m ch\xE1\xBB\x97 kh\xC3\xA1" "c \xC4\x91\xE1\xBB\x83 ra l\xE1\xBB\x87nh",
			"K\xC3\xA9o 1 ng\xC3\xB3n \xC4\x91\xE1\xBB\x83 cu\xE1\xBB\x99n b\xE1\xBA\xA3n \xC4\x91\xE1\xBB\x93, gi\xE1\xBB\xAF r\xE1\xBB\x93i k\xC3\xA9o \xC4\x91\xE1\xBB\x83 ch\xE1\xBB\x8Dn nhi\xE1\xBB\x81u",
			"Ch\xE1\xBB\xA5m / t\xC3\xA1" "ch 2 ng\xC3\xB3n \xC4\x91\xE1\xBB\x83 thu nh\xE1\xBB\x8F / ph\xC3\xB3ng to",
		};
		float a = since > 7500 ? (9000 - since) / 1500.0f : 1.0f;
		float lh = ImGui::GetTextLineHeightWithSpacing();
		float ty = top + gap + 60.0f * u;
		float bw = 0;
		for (const char *t : tips) bw = std::max(bw, ImGui::CalcTextSize(t).x);
		float bx = (W - bw) / 2;
		dl->AddRectFilled(ImVec2(bx - 12, ty - 8), ImVec2(bx + bw + 12, ty + lh * 3 + 6), IM_COL32(0, 0, 0, (int)(170 * a)), 8);
		for (const char *t : tips) {
			float tw = ImGui::CalcTextSize(t).x;
			dl->AddText(ImVec2((W - tw) / 2, ty), IM_COL32(255, 240, 200, (int)(255 * a)), t);
			ty += lh;
		}
	}

	// Every other visible window (popups, chat, dialogs) is UI too.
	ImGuiContext &g = *ImGui::GetCurrentContext();
	for (ImGuiWindow *w : g.Windows) {
		if (!w->WasActive || w->Hidden || (w->Flags & ImGuiWindowFlags_NoInputs)) continue;
		if (w->Size.x * w->Size.y > 0.8f * W * H) continue;  // full-screen backdrops
		rects.push_back(Rect{w->Pos.x, w->Pos.y, w->Size.x, w->Size.y});
	}
	g_ui_rects.swap(rects);
	g_buttons.swap(buttons);
}

void take_pan(float &dx, float &dy) {
	std::lock_guard<std::mutex> lk(g_pan_lock);
	dx = g_pan_x; dy = g_pan_y;
	g_pan_x = g_pan_y = 0;
}

std::string drs_path(const std::string &game, const char *name, const char *alt) {
	std::string data = child(game, "data");
	if (data.empty()) data = game + "/data";
	std::string p = child(data, name);
	if (p.empty()) p = child(data, alt);
	if (p.empty()) p = data + "/" + name;
	printf("[ios] %s -> %s\n", name, p.c_str());
	return p;
}

void open_url(const char *url) {
	SDL_OpenURL(url);
}

} // namespace bb
