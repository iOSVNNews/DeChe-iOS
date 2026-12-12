#!/usr/bin/env python3
"""Copy the upstream AoE remake and apply the iOS changes.

usage: patch_upstream.py <upstream_dir> <out_dir>

Every change is an exact text replacement; if an anchor is missing (upstream
changed), the script stops with an error instead of building something broken.
"""
import shutil
import sys
from pathlib import Path

HELPER = '#ifdef BB_IOS\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n/* Simple, fd-safe case-insensitive open (the upstream version closes some\n * descriptors twice, which crashes when assets load on several threads). */\nstatic int bb_ci_open(struct ci_file *f, const char *path, unsigned options, int flags, mode_t mode)\n{\n\tif ((options & CI_AUTO_CASE) && str_is_mixed_case(path))\n\t\treturn CI_EXACT_PATH;\n\tsize_t n = strlen(path);\n\tchar *cur = malloc(n + 3), *rest = strdup(path);\n\tif (!cur || !rest) { free(cur); free(rest); return CI_NOMEM; }\n\tstrcpy(cur, path[0] == \'/\' ? "/" : "");\n\tchar *save = NULL;\n\tfor (char *comp = strtok_r(rest, "/", &save); comp; comp = strtok_r(NULL, "/", &save)) {\n\t\tsize_t len = strlen(cur);\n\t\tconst char *sep = (len && cur[len - 1] != \'/\') ? "/" : "";\n\t\tchar *probe = malloc(len + strlen(comp) + 3);\n\t\tif (!probe) { free(cur); free(rest); return CI_NOMEM; }\n\t\tsprintf(probe, "%s%s%s", cur, sep, comp);\n\t\tstruct stat st;\n\t\tif (stat(probe, &st) != 0) {\n\t\t\tint found = 0;\n\t\t\tDIR *d = opendir(len ? cur : ".");\n\t\t\tif (d) {\n\t\t\t\tstruct dirent *dp;\n\t\t\t\twhile ((dp = readdir(d)) != NULL) {\n\t\t\t\t\tif (!strcasecmp(comp, dp->d_name)) {\n\t\t\t\t\t\tsprintf(probe, "%s%s%s", cur, sep, dp->d_name);\n\t\t\t\t\t\tfound = 1;\n\t\t\t\t\t\tbreak;\n\t\t\t\t\t}\n\t\t\t\t}\n\t\t\t\tclosedir(d);\n\t\t\t}\n\t\t\tif (!found) { free(probe); free(cur); free(rest); return CI_NO_FILE; }\n\t\t}\n\t\tstrcpy(cur, probe);\n\t\tfree(probe);\n\t}\n\tfree(rest);\n\tint fd = open(cur, flags, mode);\n\tif (fd == -1) { int e = errno; free(cur); return e == ENOENT ? CI_NO_FILE : CI_ERRNO; }\n\tf->fd = fd;\n\tf->flags = flags;\n\tf->mode = mode;\n\tmstr_init0(&f->path, cur);\n\tfree(cur);\n\treturn CI_OK;\n}\n#endif\n\nint ci_open(struct ci_file *f, const char *path, unsigned options, int flags, mode_t mode)\n'

PATCHES = [
    # ---------------------------------------------------------------- OpenGL ES 3
    ('game/src/engine/gl.hpp',
     '#include <gl3w.h>\n',
     '#ifdef BB_GLES\n#include "bb_gl.h"\n#else\n#include <gl3w.h>\n#endif\n'),
    ('game/src/engine.cpp',
     '#if _WIN32 || defined(AOE_SDL_NO_PREFIX)\n#if defined(IMGUI_IMPL_OPENGL_ES2)',
     '#if defined(BB_GLES)\n/* OpenGL ES 3 comes from bb_gl.h */\n#elif _WIN32 || defined(AOE_SDL_NO_PREFIX)\n#if defined(IMGUI_IMPL_OPENGL_ES2)'),
    ('game/src/engine/sdl.cpp',
     'SDLguard::SDLguard(Uint32 flags) : flags(flags)\n#if defined(IMGUI_IMPL_OPENGL_ES2)',
     'SDLguard::SDLguard(Uint32 flags) : flags(flags)\n#if defined(IMGUI_IMPL_OPENGL_ES3)\n\t, glsl_version("#version 300 es")\n#elif defined(IMGUI_IMPL_OPENGL_ES2)'),
    ('game/src/engine/sdl.cpp',
     '\t// Decide GL+GLSL versions\n#if defined(IMGUI_IMPL_OPENGL_ES2)',
     '\t// Decide GL+GLSL versions\n#if defined(IMGUI_IMPL_OPENGL_ES3)\n'
     '\tSDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);\n'
     '\tSDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);\n'
     '\tSDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);\n'
     '\tSDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);\n'
     '#elif defined(IMGUI_IMPL_OPENGL_ES2)'),
    ('game/src/shaders/shader.vs', '#version 330 core\n', '#version 300 es\nprecision highp float;\n'),
    ('game/src/shaders/shader.fs', '#version 330 core\n', '#version 300 es\nprecision highp float;\n'),

    # ---------------------------------------------------------------- full screen window
    ('game/src/engine/sdl.cpp',
     ': flags((SDL_WindowFlags)(SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE))',
     '#ifdef BB_IOS_WINDOW\n'
     '\t: flags((SDL_WindowFlags)(SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_BORDERLESS))\n'
     '#else\n'
     '\t: flags((SDL_WindowFlags)(SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE))\n'
     '#endif'),

    # ---------------------------------------------------------------- epoll on iOS
    ('game/src/net/net.hpp',
     '#include <sys/epoll.h>\n',
     '#ifdef BB_POLL_EPOLL\n#include "bb_epoll.h"\n#else\n#include <sys/epoll.h>\n#endif\n'),

    # ---------------------------------------------------------------- entry point
    ('game/main.cpp',
     '#include "src/engine.hpp"\n',
     '#include "src/engine.hpp"\n#ifdef BB_IOS\n#include "bb_ios.h"\n#endif\n'),
    ('game/main.cpp',
     'int main(int argc, char **argv)\n{\n',
     'int main(int argc, char **argv)\n{\n#ifdef BB_IOS\n\tbb::init();\n#endif\n'),

    # ---------------------------------------------------------------- game folder in Documents
    ('game/src/engine.cpp',
     '\t\tverify_game_data(cfg.game_dir);\n',
     '#ifdef BB_IOS\n'
     '\t\tif (cfg.game_dir.empty() || access(cfg.game_dir.c_str(), F_OK) != 0)\n'
     '\t\t\tcfg.game_dir = bb::find_game_dir();\n'
     '\t\tgame_dir = cfg.game_dir;\n'
     '#endif\n'
     '\t\tverify_game_data(cfg.game_dir);\n'),
    ('game/src/engine.cpp',
     '#include "ui/imgui_user.hpp"\n',
     '#include "ui/imgui_user.hpp"\n#ifdef BB_IOS\n#include "bb_ios.h"\n#include <unistd.h>\n#endif\n'),

    # ---------------------------------------------------------------- touch + UI scale
    ('game/src/engine.cpp',
     '\t\twhile (SDL_PollEvent(&event)) {\n\t\t\tswitch (event.type) {\n',
     '#ifdef BB_IOS\n\t\tbb::tick(sdl.window);\n#endif\n'
     '\t\twhile (SDL_PollEvent(&event)) {\n'
     '#ifdef BB_IOS\n\t\t\tif (bb::event(event, sdl.window))\n\t\t\t\tcontinue;\n#endif\n'
     '\t\t\tswitch (event.type) {\n'),
    ('game/src/engine.cpp',
     '\t\tImGui_ImplSDL2_NewFrame();\n\t\tImGui::NewFrame();\n',
     '\t\tImGui_ImplSDL2_NewFrame();\n#ifdef BB_IOS\n\t\tbb::frame(sdl.window);\n#endif\n\t\tImGui::NewFrame();\n'),
    ('game/src/engine.cpp',
     '\tbool cam_move = dx || dy;\n',
     '\tbool cam_move = dx || dy;\n'
     '#ifdef BB_IOS\n'
     '\t{\n\t\tbb::game_frame();\n\t\tfloat pdx = 0, pdy = 0;\n\t\tbb::take_pan(pdx, pdy);\n'
     '\t\tif (pdx != 0 || pdy != 0) {\n\t\t\tcam_x -= pdx;\n\t\t\tcam_y -= pdy;\n\t\t\tcam_move = true;\n\t\t}\n\t}\n'
     '#endif\n'),

    # ---------------------------------------------------------------- fonts
    ('game/src/engine/font.cpp',
     '#elif defined(__APPLE__)\n\t#define FONT_DIR "/System/Library/Fonts/"\n',
     '#elif defined(BB_IOS)\n'
     '\tarial.load(io.Fonts, bb::font("OpenSans-SemiBold.ttf", "OpenSans-SemiBold.ttf").c_str());\n'
     '\tcopper.load(io.Fonts, bb::font("OpenSans-Bold.ttf", "OpenSans-Bold.ttf").c_str());\n'
     '\tcopper2.load(io.Fonts, bb::font("OpenSans-SemiBold.ttf", "OpenSans-SemiBold.ttf").c_str());\n'
     '#elif defined(__APPLE__)\n\t#define FONT_DIR "/System/Library/Fonts/"\n'),
    ('game/src/engine/font.cpp',
     'namespace aoe {\n\nFontCache fnt;\n',
     '#ifdef BB_IOS\n#include "bb_ios.h"\n#endif\n\nnamespace aoe {\n\nFontCache fnt;\n'),

    # ---------------------------------------------------------------- links
    ('game/src/os.cpp',
     '#elif defined(__APPLE__)\n// macOS: let LaunchServices open the URL in the user\'s default browser\n',
     '#elif defined(BB_IOS)\n'
     'void open_url(const char *url) {\n\tbb::open_url(url);\n}\n'
     '#elif defined(__APPLE__)\n// macOS: let LaunchServices open the URL in the user\'s default browser\n'),
    ('game/src/os.cpp',
     '#include "engine.hpp"\n',
     '#include "engine.hpp"\n#ifdef BB_IOS\n#include "bb_ios.h"\n#endif\n'),
    # ---------------------------------------------------------------- DRS names (EGOPlay / merged installs)
    ('game/src/engine/assets.cpp', '#include "assets.hpp"\n',
     '#include "assets.hpp"\n#ifdef BB_IOS\n#include "bb_ios.h"\n#define BB_DRS(dir, name, alt) bb::drs_path(dir, name, alt)\n'
     '#else\n#define BB_DRS(dir, name, alt) ((dir) + "/data/" name)\n#endif\n'),
    ('game/src/engine/assets.cpp', 'DRS drs_border(path + "/data/Border.drs");',
     'DRS drs_border(BB_DRS(path, "Border.drs", "graphic.drs"));'),
    ('game/src/engine/assets.cpp', 'DRS drs_terrain(path + "/data/Terrain.drs");',
     'DRS drs_terrain(BB_DRS(path, "Terrain.drs", "graphic.drs"));'),
    ('game/src/engine/assets.cpp', 'DRS drs_graphics(path + "/data/graphics.drs");',
     'DRS drs_graphics(BB_DRS(path, "graphics.drs", "graphic.drs"));'),
    ('game/src/engine/assets.cpp', 'DRS drs_sounds(path + "/data/sounds.drs");',
     'DRS drs_sounds(BB_DRS(path, "sounds.drs", "sound.drs"));'),
    # EGOPlay's interfac.drs also has an unused 'shp ' table with the same IDs as its SLPs.
    ('game/src/legacy/drs.cpp',
     '\t\t// find list start\n',
     '#ifdef BB_IOS\n\t\tif (l.type == 0x73687020u) // "shp " table, not used by the engine\n\t\t\tcontinue;\n#endif\n\t\t// find list start\n'),
    ('game/src/legacy/drs.cpp',
     '\t\t\tif (!ins.second)\n\t\t\t\tthrow std::runtime_error(std::string("duplicate ID: ") + std::to_string(item.id));\n',
     '\t\t\tif (!ins.second) {\n#ifdef BB_IOS\n\t\t\t\tfprintf(stderr, "DRS %s: duplicate ID %u ignored\\n", path.c_str(), (unsigned)item.id);\n\t\t\t\tcontinue;\n#else\n'
     '\t\t\t\tthrow std::runtime_error(std::string("duplicate ID: ") + std::to_string(item.id));\n#endif\n\t\t\t}\n'),
    # EGOPlay's interfac.drs has no scenario-editor background: reuse the dialog one.
    ('game/src/engine/assets.cpp',
     '\t\tslp = drs_ui.open_slp(DrsId::img_editor);\n\t\timg_dialog_editor.load(pal.get(), slp, 0, 0, DrsId::img_editor);\n',
     '#ifdef BB_IOS\n\t\ttry {\n\t\t\tslp = drs_ui.open_slp(DrsId::img_editor);\n\t\t} catch (std::exception&) {\n'
     '\t\t\tslp = drs_ui.open_slp(DrsId::img_dialog0);\n\t\t}\n#else\n'
     '\t\tslp = drs_ui.open_slp(DrsId::img_editor);\n#endif\n\t\timg_dialog_editor.load(pal.get(), slp, 0, 0, DrsId::img_editor);\n'),
    # EGOPlay ships 1920x1080 backgrounds: they do not fit the single texture
    # atlas. Use 8192 px where the GPU allows it, and shrink only the large
    # images just enough (they are still drawn at their full size).
    ('game/src/engine/assets.cpp',
     'GLint size = std::min(5120, eng.gl().max_texture_size);',
     '#ifdef BB_IOS\n\t\tGLint size = std::min(8192, eng.gl().max_texture_size);\n#else\n\t\tGLint size = std::min(5120, eng.gl().max_texture_size);\n#endif'),
    ('game/src/engine/pack.cpp',
     '\t\tid_to_ref.emplace_back(kv.first);\n\t}\n',
     '\t\tid_to_ref.emplace_back(kv.first);\n\t}\n'
     '#ifdef BB_IOS\n'
     '\tstd::map<SDL_Surface*, std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>> bb_scaled;\n'
     '\t{\n'
     '\t\tlong long total = 0, big = 0;\n'
     '\t\tauto is_big = [](const stbrp_rect &r) { return r.w >= 600 || r.h >= 400; };\n'
     '\t\tfor (auto &r : rects) { long long a = (long long)r.w * r.h; total += a; if (is_big(r)) big += a; }\n'
     '\t\tlong long budget = (long long)(0.7 * (double)w * (double)h);\n'
     '\t\tif (total > budget && big > 0) {\n'
     '\t\t\tdouble f = std::sqrt(std::max(0.02, (double)(budget - (total - big)) / (double)big));\n'
     '\t\t\tf = std::min(1.0, std::max(0.2, f));\n'
     '\t\t\tfprintf(stderr, "[ios] atlas %dx%d: %lld px > %lld, large images scaled by %.2f\\n", w, h, total, budget, f);\n'
     '\t\t\tfor (auto &r : rects) {\n'
     '\t\t\t\tif (!is_big(r)) continue;\n'
     '\t\t\t\tSDL_Surface *src = images.at(id_to_ref[r.id]).surf;\n'
     '\t\t\t\tint nw = std::max(1, (int)(src->w * f)), nh = std::max(1, (int)(src->h * f));\n'
     '\t\t\t\tstd::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> conv(SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface);\n'
     '\t\t\t\tstd::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> dst(SDL_CreateRGBSurfaceWithFormat(0, nw, nh, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);\n'
     '\t\t\t\tif (!conv || !dst) continue;\n'
     '\t\t\t\tSDL_SetSurfaceBlendMode(conv.get(), SDL_BLENDMODE_NONE);\n'
     '\t\t\t\tSDL_BlitScaled(conv.get(), nullptr, dst.get(), nullptr);\n'
     '\t\t\t\tr.w = nw; r.h = nh;\n'
     '\t\t\t\tbb_scaled.emplace(src, std::move(dst));\n'
     '\t\t\t}\n'
     '\t\t}\n'
     '\t}\n'
     '#endif\n'),
    ('game/src/engine/pack.cpp',
     'ts.imgs.emplace(id_to_ref[i], SDL_Rect{ r.x, r.y, r.w, r.h }, nullptr,',
     '#ifdef BB_IOS\n\t\t\tts.imgs.emplace(id_to_ref[i], SDL_Rect{ r.x, r.y, ref.surf->w, ref.surf->h }, nullptr,\n#else\n'
     '\t\t\tts.imgs.emplace(id_to_ref[i], SDL_Rect{ r.x, r.y, r.w, r.h }, nullptr,\n#endif\n\t\t\t\t'),
    ('game/src/engine/pack.cpp',
     '\t\t\tSDL_Surface *surf = images.at(r.ref).surf;\n',
     '\t\t\tSDL_Surface *surf = images.at(r.ref).surf;\n'
     '#ifdef BB_IOS\n\t\t\tauto bb_it = bb_scaled.find(surf);\n\t\t\tif (bb_it != bb_scaled.end())\n\t\t\t\tsurf = bb_it->second.get();\n#endif\n'),
    ('game/src/engine/pack.cpp',
     '#include "gfx.hpp"\n',
     '#include "gfx.hpp"\n#ifdef BB_IOS\n#include <algorithm>\n#include <cmath>\n#include <cstdio>\n#include <map>\n#include <memory>\n#endif\n'),
    # EGOPlay keeps the interface sounds in sound.drs instead of interfac.drs.
    ('game/src/engine/assets.cpp',
     '#define sfx(id) eng.sfx.load_sfx(SfxId:: id, drs_ui.open_wav(DrsId:: sfx_ ## id))\n\tsfx(ui_click);',
     '#ifdef BB_IOS\n'
     '\tDRS bb_drs_snd(BB_DRS(path, "sounds.drs", "sound.drs"));\n'
     '\tauto bb_ui_wav = [&](DrsId id) { try { return drs_ui.open_wav(id); } catch (std::exception&) { return bb_drs_snd.open_wav(id); } };\n'
     '#define sfx(id) eng.sfx.load_sfx(SfxId:: id, bb_ui_wav(DrsId:: sfx_ ## id))\n'
     '#else\n'
     '#define sfx(id) eng.sfx.load_sfx(SfxId:: id, drs_ui.open_wav(DrsId:: sfx_ ## id))\n'
     '#endif\n\tsfx(ui_click);'),
    ('game/src/engine/ci_file.c',
     'int ci_open(struct ci_file *f, const char *path, unsigned options, int flags, mode_t mode)\n',
     HELPER),
    ('game/src/engine/ci_file.c',
     '#else\n\tif ((options & CI_AUTO_CASE) && str_is_mixed_case(path)) {\n',
     '#else\n#ifdef BB_IOS\n\treturn bb_ci_open(f, path, options, flags, mode);\n#endif\n\tif ((options & CI_AUTO_CASE) && str_is_mixed_case(path)) {\n'),
    # ---------------------------------------------------------------- mobile game feel
    # Single Player > Start Game really starts a local game (upstream: TODO).
    ('game/src/engine.hpp',
     '\tvoid start_singleplayer_game();\n',
     '\tvoid start_singleplayer_game();\npublic:\n\tvoid bb_quick_game();\n\tvoid bb_quick_tick();\nprivate:\n\tint bb_quick_stage = 0;\n\tunsigned bb_quick_frames = 0;\n'),
    ('game/src/engine/menu.cpp',
     '\tcase SingleplayerHostButtonIdx::settings:\n\tcase SingleplayerHostButtonIdx::start_game:\n\t\tbreak;\n',
     '\tcase SingleplayerHostButtonIdx::settings:\n\t\tbreak;\n'
     '\tcase SingleplayerHostButtonIdx::start_game:\n'
     '#ifdef BB_IOS\n\t\tsp_player_count = sp_player_ui_count + 1;\n\t\teng->bb_quick_game();\n#endif\n'
     '\t\tbreak;\n'),
    # Smart tap: with own units selected, tapping the ground / an enemy / a
    # resource / own building gives an order (like a right click) instead of
    # changing the selection. Tapping one of your own units selects it.
    ('game/src/ui.hpp',
     '\tvoid mouse_right_process();\n',
     '\tvoid mouse_right_process();\n\tvoid command_at(float mx, float my);\n'),
    ('game/src/ui/cache.cpp',
     '\t} else {\n\t\tcollect(this->selected, io.MousePos.x, io.MousePos.y);\n\t}\n',
     '\t} else {\n'
     '#ifdef BB_IOS\n'
     '\t\t{\n'
     '\t\t\tstd::vector<IdPoolRef> hit;\n'
     '\t\t\tcollect(hit, io.MousePos.x, io.MousePos.y);\n'
     '\t\t\tEntity *he = hit.empty() ? nullptr : e->gv.try_get(hit.front());\n'
     '\t\t\tbool own_unit_hit = he && he->playerid == player_index() && !is_building(he->type) && !is_resource(he->type);\n'
     '\t\t\tbool own_units_selected = false;\n'
     '\t\t\tfor (IdPoolRef r : this->selected) {\n'
     '\t\t\t\tEntity *se = e->gv.try_get(r);\n'
     '\t\t\t\tif (se && se->playerid == player_index() && !is_building(se->type) && !is_resource(se->type)) { own_units_selected = true; break; }\n'
     '\t\t\t}\n'
     '\t\t\tif (own_units_selected && !own_unit_hit) {\n'
     '\t\t\t\tcommand_at(io.MousePos.x, io.MousePos.y);\n'
     '\t\t\t\treturn;\n'
     '\t\t\t}\n'
     '\t\t}\n'
     '#endif\n'
     '\t\tcollect(this->selected, io.MousePos.x, io.MousePos.y);\n\t}\n'),
    ('game/src/ui/cache.cpp',
     '\tif (!(io.MouseDown[1] && io.MouseDownDuration[1] <= 0.0f))\n\t\treturn;\n\n\tif (selected.empty())\n\t\treturn;\n',
     '\tif (!(io.MouseDown[1] && io.MouseDownDuration[1] <= 0.0f))\n\t\treturn;\n\n'
     '\tcommand_at(io.MousePos.x, io.MousePos.y);\n}\n\n'
     'void UICache::command_at(float mx, float my) {\n'
     '\tif (selected.empty())\n\t\treturn;\n'),
    ('game/src/ui/cache.cpp',
     '\tfloat mx = io.MousePos.x, my = io.MousePos.y;\n\n\t//printf("right click at',
     '\t//printf("right click at'),
    # On-screen touch buttons during a game.
    ('game/src/engine.cpp',
     '\t\tui.show_world();\n\t\tui.show_multiplayer_game();\n\t\tbreak;\n',
     '\t\tui.show_world();\n\t\tui.show_multiplayer_game();\n#ifdef BB_IOS\n\t\tbb::overlay();\n#endif\n\t\tbreak;\n'),
    ('game/src/ui/game.cpp',
     '#include "../engine.hpp"\n\nnamespace aoe {\n',
     '#include "../engine.hpp"\n#ifdef BB_IOS\n#include "bb_ios.h"\n#endif\n\nnamespace aoe {\n'),
    ('game/src/ui/game.cpp',
     '\tgmb_bottom.h = menubar_h;\n',
     '\tgmb_bottom.h = menubar_h;\n'
     '#ifdef BB_IOS\n\tbb::hud_rects(gmb_top.x, gmb_top.y, gmb_top.w, gmb_top.h, gmb_bottom.x, gmb_bottom.y, gmb_bottom.w, gmb_bottom.h);\n#endif\n'),
    # Button actions: idle villagers, town center, army, deselect (+ camera focus).
    ('game/src/ui.hpp',
     '\tbool find_idle_villager(unsigned playerid);\n',
     '\tbool find_idle_villager(unsigned playerid);\n\tbool bb_action(int action);\n'),
    ('game/src/ui/cache.cpp',
     'void UICache::mouse_right_process() {\n',
     '#ifdef BB_IOS\n'
     'bool UICache::bb_action(int action) {\n'
     '\tif (action == 4) { selected.clear(); build_menu = -1; return true; }\n'
     '\tstd::vector<IdPoolRef> pick;\n'
     '\tconst Entity *focus = nullptr;\n'
     '\tfor (const Entity &ent : e->gv.entities) {\n'
     '\t\tif (ent.playerid != player_index() || !ent.is_alive() || is_resource(ent.type))\n\t\t\tcontinue;\n'
     '\t\tbool take = false;\n'
     '\t\tswitch (action) {\n'
     '\t\tcase 1: take = is_worker(ent.type) && ent.state == EntityState::alive; break;\n'
     '\t\tcase 2: case 7: take = ent.is_type(EntityType::town_center); break;\n'
     '\t\tcase 3: take = !is_building(ent.type) && !is_worker(ent.type); break;\n'
     '\t\t}\n'
     '\t\tif (!take)\n\t\t\tcontinue;\n'
     '\t\tif (!focus)\n\t\t\tfocus = &ent;\n'
     '\t\tpick.emplace_back(ent.ref);\n'
     '\t\tif (action == 2 || action == 7)\n\t\t\tbreak;\n'
     '\t}\n'
     '\tif (!focus) {\n\t\tif (action != 7)\n\t\t\te->sfx.play_sfx(SfxId::invalid_select);\n\t\treturn false;\n\t}\n'
     '\tif (action != 7) {\n'
     '\t\tselected = pick;\n'
     '\t\tbuild_menu = -1;\n'
     '\t\te->sfx.play_sfx(action == 2 ? SfxId::towncenter : SfxId::villager_random);\n'
     '\t}\n'
     '\t// centre the camera on it\n'
     '\tImGuiViewport *vp = ImGui::GetMainViewport();\n'
     '\tint h = e->gv.t.h_at((int)focus->x, (int)focus->y);\n'
     '\tImVec2 p(e->tilepos(focus->x, focus->y, left, top, h));\n'
     '\te->cam_x += p.x - (vp->WorkPos.x + vp->WorkSize.x / 2);\n'
     '\te->cam_y += p.y - (vp->WorkPos.y + vp->WorkSize.y / 2);\n'
     '\treturn true;\n'
     '}\n'
     '#endif\n\n'
     'void UICache::mouse_right_process() {\n'),
    ('game/src/engine.cpp',
     '\t{\n\t\tbb::game_frame();\n',
     '\t{\n\t\tbb::game_frame();\n'
     '\t\tint act = bb::take_action();\n'
     '\t\tif (act == 5)\n\t\t\tkbp_game(GameKey::toggle_pause);\n'
     '\t\telse if (act == 6)\n\t\t\tkbp_game(GameKey::open_buildmenu);\n'
     '\t\telse if (act)\n\t\t\tbb::action_done(act, ui.bb_action(act));\n'),
    # Vietnamese letters in the UI font.
    ('game/src/engine/font.cpp',
     '\t\tfnt = a->AddFontFromMemoryTTF(blob, fsize, size, &cfg);\n',
     '#ifdef BB_IOS\n\t\tfnt = a->AddFontFromMemoryTTF(blob, fsize, size, &cfg, a->GetGlyphRangesVietnamese());\n#else\n'
     '\t\tfnt = a->AddFontFromMemoryTTF(blob, fsize, size, &cfg);\n#endif\n'),
    # Skip the setup screen once the game data is found.
    ('game/src/engine.cpp',
     '\t\t\tset_game_data();\n\t\t\tif (cfg.autostart)\n',
     '\t\t\tset_game_data();\n#ifdef BB_IOS\n\t\t\tcfg.autostart = true;\n#endif\n\t\t\tif (cfg.autostart)\n'),
    # The local single-player client upstream is a stub (no world updates), so
    # "Start Game" hosts a private game on this phone and fills it with
    # computer players automatically: claim slot 1, ready, start.
    ('game/src/engine.cpp',
     'void Engine::start_singleplayer_game() {\n',
     '#ifdef BB_IOS\n'
     'void Engine::bb_quick_game() {\n'
     '\tif (bb_quick_stage)\n\t\treturn;\n'
     '\tif (username.find_first_not_of(" \\t") == std::string::npos)\n\t\tusername = "Player";\n'
     '\tconnection_mode = 0;\n'
     '\tstart_server(connection_port);\n'
     '\tbb_quick_stage = 1;\n'
     '\tbb_quick_frames = 0;\n'
     '}\n\n'
     'void Engine::bb_quick_tick() {\n'
     '\tif (!bb_quick_stage)\n\t\treturn;\n'
     '\tif (menu_state == MenuState::multiplayer_game || ++bb_quick_frames > 900) {\n'
     '\t\tbb_quick_stage = 0;\n\t\treturn;\n\t}\n'
     '\tIClient *c = client.get();\n'
     '\tif (menu_state != MenuState::multiplayer_host || !c || !c->connected() || !server.get())\n\t\treturn;\n'
     '\tScenarioSettings &scn = cv.scn;\n'
     '\tswitch (bb_quick_stage) {\n'
     '\tcase 1: {\n'
     '\t\tunsigned n = std::max(2u, std::min<unsigned>(sp_player_ui_count, MAX_PLAYERS - 1)) + 1;\n'
     '\t\tc->send_players_resize(n);\n'
     '\t\tscn.players.resize(n);\n'
     '\t\tc->claim_player(1);\n'
     '\t\tbb_quick_stage = 2;\n'
     '\t\tbb_quick_frames = 0;\n'
     '\t\tbreak;\n'
     '\t}\n'
     '\tcase 2: {\n'
     '\t\tauto it = scn.owners.find(cv.me);\n'
     '\t\tif ((it == scn.owners.end() || it->second != 1) && bb_quick_frames < 120)\n\t\t\tbreak;\n'
     '\t\tmultiplayer_ready = true;\n'
     '\t\tc->send_ready(true);\n'
     '\t\tbb_quick_stage = 3;\n'
     '\t\tbb_quick_frames = 0;\n'
     '\t\tbreak;\n'
     '\t}\n'
     '\tcase 3:\n'
     '\t\tif (bb_quick_frames < 15)\n\t\t\tbreak;\n'
     '\t\tc->send_start_game();\n'
     '\t\tbb_quick_stage = 4;\n'
     '\t\tbb_quick_frames = 0;\n'
     '\t\tbreak;\n'
     '\tcase 4:\n'
     '\t\t// retry once if nothing happened\n'
     '\t\tif (bb_quick_frames == 180)\n\t\t\tc->send_start_game();\n'
     '\t\tbreak;\n'
     '\t}\n'
     '}\n'
     '#endif\n\n'
     'void Engine::start_singleplayer_game() {\n'),
    ('game/src/engine.cpp',
     '\tif (menu_state != next_menu_state)\n\t\tgoto_menu(next_menu_state);\n\n\tIClient *c = client.get();\n',
     '\tif (menu_state != next_menu_state)\n\t\tgoto_menu(next_menu_state);\n\n'
     '#ifdef BB_IOS\n\tbb_quick_tick();\n#endif\n'
     '\tIClient *c = client.get();\n'),
    # Pixel-exact sprites: linear filtering blends tile edges with the
    # transparent pixels around them, which shows up as a dark grid on the map.
    ('game/src/engine/tileset.cpp',
     '\t\tglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);\n\t\tglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);\n',
     '#ifdef BB_IOS\n'
     '\t\tglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);\n\t\tglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);\n'
     '#else\n'
     '\t\tglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);\n\t\tglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);\n'
     '#endif\n'),
    # Hosting again right after a game must not fail with "address in use".
    ('game/src/net/net.hpp',
     '\tvoid bind(uint16_t port) { bind("0.0.0.0", port); }\n',
     '#ifdef BB_IOS\n\tvoid bind(uint16_t port) { bind("0.0.0.0", port, true); }\n#else\n'
     '\tvoid bind(uint16_t port) { bind("0.0.0.0", port); }\n#endif\n'),
    # Backgrounds: use the largest picture the data has (trimmed data keeps one).
    ('game/src/engine/assets.cpp',
     '\tauto slp = drs.open_slp((DrsId)this->drs.bkg_id[2]);\n\timg.load(pal.get(), slp, 0, 0, id);\n',
     '#ifdef BB_IOS\n'
     '\tSlp slp;\n'
     '\tfor (int k = 2; k >= 0; --k) {\n'
     '\t\ttry {\n\t\t\tslp = drs.open_slp((DrsId)this->drs.bkg_id[k]);\n\t\t\tbreak;\n'
     '\t\t} catch (std::exception&) {\n\t\t\tif (k == 0)\n\t\t\t\tthrow;\n\t\t}\n'
     '\t}\n'
     '#else\n'
     '\tauto slp = drs.open_slp((DrsId)this->drs.bkg_id[2]);\n'
     '#endif\n'
     '\timg.load(pal.get(), slp, 0, 0, id);\n'),
    # Chat taunts (sound/Taunt*.wav) are optional: trimmed data leaves them out.
    ('game/src/engine/assets.cpp',
     '\t\teng.sfx.load_taunt((TauntId)i, fname.c_str());\n',
     '#ifdef BB_IOS\n'
     '\t\ttry {\n\t\t\teng.sfx.load_taunt((TauntId)i, fname.c_str());\n\t\t} catch (std::exception&) {}\n'
     '#else\n'
     '\t\teng.sfx.load_taunt((TauntId)i, fname.c_str());\n'
     '#endif\n'),
]


def main():
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    if out.exists():
        shutil.rmtree(out)
    for part in ('game', 'imgui', 'miniz', 'tracy/public'):
        if not (src / part).exists():
            sys.exit(f'missing {src / part} (did you fetch the submodules?)')
        shutil.copytree(src / part, out / part, ignore=shutil.ignore_patterns('.git', 'tests'))
    shutil.copy2(src / 'LICENSE', out / 'LICENSE')
    for rel, old, new in PATCHES:
        path = out / rel
        text = path.read_text(encoding='utf-8')
        count = text.count(old)
        if count != 1:
            sys.exit(f'patch anchor found {count}x in {rel}:\n{old}')
        path.write_text(text.replace(old, new), encoding='utf-8')
    print(f'patched {len(PATCHES)} places into {out}')


if __name__ == '__main__':
    main()
