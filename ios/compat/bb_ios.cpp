#include "bb_ios.h"

#include <imgui.h>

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
	return !data.empty() && is_dir(data) && !child(data, "graphics.drs").empty()
		&& !child(dir, "language.dll").empty();
}

const char *kReadme =
	"DE CHE (Age of Empires 1 / Rise of Rome) cho iPhone\n"
	"====================================================\n\n"
	"Chep thu muc game Age of Empires cua ban vao day (ngay trong thu muc nay),\n"
	"vi du: Tep > Tren iPhone > De Che > Age of Empires\n\n"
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

std::string find_game_dir() {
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
	float scale = h < 600 ? 600.0f / h : 1.0f;
	g_lw = std::floor(w * scale);
	g_lh = std::floor(h * scale);
	g_sx = g_lw / w;
	g_sy = g_lh / h;
	ImGuiIO &io = ImGui::GetIO();
	io.DisplaySize = ImVec2(g_lw, g_lh);
	if (fw > 0 && fh > 0)
		io.DisplayFramebufferScale = ImVec2(fw / g_lw, fh / g_lh);
}

// ------------------------------------------------------------------ touch
namespace {

constexpr Uint32 kSynth = 0x5BB;     // 'which' of the mouse events we create
constexpr float kMove = 14.0f;       // logical px before a press becomes a drag
constexpr Uint32 kHoldMs = 420;      // hold this long for a right click

enum class Mode { none, pending, drag, pan, held };

struct Finger { float x, y; };

std::map<SDL_FingerID, Finger> g_fingers;
Mode g_mode = Mode::none;
float g_x0 = 0, g_y0 = 0;            // where the press started
Uint32 g_t0 = 0;
float g_cx = 0, g_cy = 0;            // two-finger centroid
std::mutex g_pan_lock;
float g_pan_x = 0, g_pan_y = 0;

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

} // namespace

bool event(SDL_Event &ev, SDL_Window *win) {
	if (g_lw <= 0) frame(win);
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
		}
		return false;
	case SDL_FINGERDOWN: {
		float x = ev.tfinger.x * g_lw, y = ev.tfinger.y * g_lh;
		g_fingers[ev.tfinger.fingerId] = Finger{x, y};
		if (g_fingers.size() == 1) {
			g_mode = Mode::pending; g_x0 = x; g_y0 = y; g_t0 = SDL_GetTicks();
			push_motion(win, x, y);
		} else if (g_fingers.size() == 2) {
			if (g_mode == Mode::drag) push_button(win, SDL_BUTTON_LEFT, false, g_x0, g_y0);
			g_mode = Mode::pan;
			centroid(g_cx, g_cy);
		}
		return true;
	}
	case SDL_FINGERMOTION: {
		auto it = g_fingers.find(ev.tfinger.fingerId);
		if (it == g_fingers.end()) return true;
		float x = ev.tfinger.x * g_lw, y = ev.tfinger.y * g_lh;
		it->second = Finger{x, y};
		if (g_mode == Mode::pending && std::hypot(x - g_x0, y - g_y0) > kMove) {
			// Becomes a drag: box selection / dragging a slider.
			push_motion(win, g_x0, g_y0);
			push_button(win, SDL_BUTTON_LEFT, true, g_x0, g_y0);
			g_mode = Mode::drag;
		}
		if (g_mode == Mode::drag) {
			push_motion(win, x, y);
		} else if (g_mode == Mode::pan && g_fingers.size() >= 2) {
			float cx, cy;
			centroid(cx, cy);
			std::lock_guard<std::mutex> lk(g_pan_lock);
			g_pan_x += cx - g_cx; g_pan_y += cy - g_cy;
			g_cx = cx; g_cy = cy;
		}
		return true;
	}
	case SDL_FINGERUP: {
		auto it = g_fingers.find(ev.tfinger.fingerId);
		float x = ev.tfinger.x * g_lw, y = ev.tfinger.y * g_lh;
		if (it != g_fingers.end()) g_fingers.erase(it);
		if (g_mode == Mode::pending) {
			click(win, SDL_BUTTON_LEFT, g_x0, g_y0);  // a tap
			g_mode = Mode::none;
		} else if (g_mode == Mode::drag) {
			push_motion(win, x, y);
			push_button(win, SDL_BUTTON_LEFT, false, x, y);
			g_mode = Mode::none;
		} else if (g_mode == Mode::pan) {
			if (g_fingers.empty()) g_mode = Mode::none;
			else centroid(g_cx, g_cy);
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
		// Long press: right click (move / attack / gather with the selection).
		click(win, SDL_BUTTON_RIGHT, g_x0, g_y0);
		g_mode = Mode::held;
	}
}

void take_pan(float &dx, float &dy) {
	std::lock_guard<std::mutex> lk(g_pan_lock);
	dx = g_pan_x; dy = g_pan_y;
	g_pan_x = g_pan_y = 0;
}

void open_url(const char *url) {
	SDL_OpenURL(url);
}

} // namespace bb
