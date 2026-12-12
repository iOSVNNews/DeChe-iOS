cmake_minimum_required(VERSION 3.20)

# Đế Chế (Age of Empires remake by Folkert van Verseveld) for iOS.
#   iOS:   cmake -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DPATCHED=... -DSDL2_SRC=... -DSDL2_MIXER_SRC=...
#   Linux: cmake -DPATCHED=...   (OpenGL ES 3 + poll() test build, uses system SDL2)

project(DeChe VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT PATCHED)
	message(FATAL_ERROR "set -DPATCHED=<dir made by patch_upstream.py>")
endif()

set(COMPAT ${CMAKE_CURRENT_SOURCE_DIR}/compat)
set(GAME ${PATCHED}/game)
set(IMGUI ${PATCHED}/imgui)

file(GLOB_RECURSE GAME_SOURCES ${GAME}/src/*.cpp ${GAME}/src/*.c)
list(FILTER GAME_SOURCES EXCLUDE REGEX ".*/external/gl3w\\.c$")

set(SOURCES
	${GAME}/main.cpp
	${GAME_SOURCES}
	${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp
	${IMGUI}/imgui_widgets.cpp ${IMGUI}/imgui_demo.cpp
	${IMGUI}/backends/imgui_impl_sdl2.cpp ${IMGUI}/backends/imgui_impl_opengl3.cpp
	${COMPAT}/bb_epoll.cpp ${COMPAT}/bb_ios.cpp
)

set(DEFINES BB_IOS BB_GLES BB_POLL_EPOLL IMGUI_IMPL_OPENGL_ES3)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
	set(BB_SDL_FROM_SOURCE ON)
endif()

if(BB_SDL_FROM_SOURCE)
	# ------------------------------------------------------------ SDL from source
	set(SDL_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL_STATIC ON CACHE BOOL "" FORCE)
	set(SDL_TEST OFF CACHE BOOL "" FORCE)
	set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
	add_subdirectory(${SDL2_SRC} sdl2 EXCLUDE_FROM_ALL)

	set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_INSTALL OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_SAMPLES OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_VENDORED OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_DEPS_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_FLAC OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_MOD OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_MIDI OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_OPUS OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_WAVPACK OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_GME OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_VORBIS "STB" CACHE STRING "" FORCE)
	set(SDL2MIXER_MP3 ON CACHE BOOL "" FORCE)
	set(SDL2MIXER_MP3_MINIMP3 ON CACHE BOOL "" FORCE)
	set(SDL2MIXER_MP3_MPG123 OFF CACHE BOOL "" FORCE)
	add_subdirectory(${SDL2_MIXER_SRC} sdl2_mixer EXCLUDE_FROM_ALL)
	set(SDL_LIBS SDL2::SDL2main SDL2::SDL2-static SDL2_mixer::SDL2_mixer-static)
	# The game includes <SDL2/SDL.h> and <SDL2/SDL_mixer.h>.
	file(COPY ${SDL2_MIXER_SRC}/include/SDL_mixer.h DESTINATION ${CMAKE_BINARY_DIR}/mixinc/SDL2)
	set(SDL_INCLUDES ${CMAKE_BINARY_DIR}/sdl2/include ${CMAKE_BINARY_DIR}/mixinc)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
	set(FONTS
		${CMAKE_CURRENT_SOURCE_DIR}/fonts/DejaVuSans.ttf
		${CMAKE_CURRENT_SOURCE_DIR}/fonts/DejaVuSerif.ttf
		${CMAKE_CURRENT_SOURCE_DIR}/fonts/DejaVuSerif-Bold.ttf)
	set(ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/Assets.xcassets)
	set_source_files_properties(${FONTS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/fonts)
	set_source_files_properties(${ASSETS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

	add_executable(DeChe MACOSX_BUNDLE ${SOURCES} ${FONTS} ${ASSETS})
	list(APPEND DEFINES BB_IOS_WINDOW)
	target_link_libraries(DeChe PRIVATE ${SDL_LIBS}
		"-framework OpenGLES" "-framework QuartzCore" "-framework UIKit" "-framework Foundation"
		"-framework AVFoundation" "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreMotion"
		"-framework CoreGraphics" "-framework GameController" "-framework Metal" "-framework CoreHaptics"
		"-framework CoreBluetooth")
	target_include_directories(DeChe PRIVATE ${SDL_INCLUDES})

	set_target_properties(DeChe PROPERTIES
		OUTPUT_NAME "DeChe"
		MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in
		MACOSX_BUNDLE_GUI_IDENTIFIER "com.iosvn.deche"
		MACOSX_BUNDLE_BUNDLE_NAME "Đế Chế"
		MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0"
		MACOSX_BUNDLE_BUNDLE_VERSION "${BB_BUILD_NUMBER}"
		XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.iosvn.deche"
		XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
		XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "15.0"
		XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
		XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
		XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
		XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
		XCODE_ATTRIBUTE_ENABLE_BITCODE "NO"
		XCODE_ATTRIBUTE_GCC_PREPROCESSOR_DEFINITIONS "$(inherited)"
	)
else()
	# ------------------------------------------------------------ Linux test build
	find_package(PkgConfig REQUIRED)
	pkg_check_modules(GLES REQUIRED glesv2)
	add_executable(DeChe ${SOURCES})
	if(BB_SDL_FROM_SOURCE)
		target_include_directories(DeChe PRIVATE ${SDL_INCLUDES})
		target_link_libraries(DeChe PRIVATE ${SDL_LIBS})
	else()
		find_package(SDL2 REQUIRED)
		pkg_check_modules(SDL2_MIXER REQUIRED SDL2_mixer)
		target_include_directories(DeChe PRIVATE ${SDL2_INCLUDE_DIRS} ${SDL2_MIXER_INCLUDE_DIRS})
		target_link_libraries(DeChe PRIVATE ${SDL2_LIBRARIES} ${SDL2_MIXER_LIBRARIES})
	endif()
	target_link_libraries(DeChe PRIVATE ${GLES_LIBRARIES} pthread)
	file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/fonts DESTINATION ${CMAKE_BINARY_DIR})
endif()

target_compile_definitions(DeChe PRIVATE ${DEFINES})
target_include_directories(DeChe PRIVATE
	${COMPAT}
	${GAME}/src/core ${GAME}/src/external
	${IMGUI} ${IMGUI}/backends
	${PATCHED}/miniz ${PATCHED}/tracy/public)
if(NOT MSVC)
	target_compile_options(DeChe PRIVATE -Wno-c++11-narrowing -Wno-deprecated-declarations)
endif()
