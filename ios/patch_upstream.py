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
     '\tarial.load(io.Fonts, bb::font("ARIAL.TTF", "DejaVuSans.ttf").c_str());\n'
     '\tcopper.load(io.Fonts, bb::font("COPRGTB.TTF", "DejaVuSerif-Bold.ttf").c_str());\n'
     '\tcopper2.load(io.Fonts, bb::font("COPRGTL.TTF", "DejaVuSerif.ttf").c_str());\n'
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
