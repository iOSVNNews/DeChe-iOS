#!/usr/bin/env python3
"""Copy the upstream AoE remake and apply the iOS changes.

usage: patch_upstream.py <upstream_dir> <out_dir>

Every change is an exact text replacement; if an anchor is missing (upstream
changed), the script stops with an error instead of building something broken.
"""
import shutil
import sys
from pathlib import Path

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
     '\t{\n\t\tfloat pdx = 0, pdy = 0;\n\t\tbb::take_pan(pdx, pdy);\n'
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
