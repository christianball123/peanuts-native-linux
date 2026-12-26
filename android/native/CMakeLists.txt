# The Android app's native code: the same launcher, engine and bottom screen window as the Linux port, built with the NDK for arm64.
#   libpnl_launcher.so   the launcher (launcher/src), an SDL activity
#   libpnl_game.so       peanuts-run and the engine in one library, an SDL activity in a process of its own (:game)
#   libpnl_bottom.so     peanuts-bottom, an SDL activity on the second display (:bottom)
# with SDL3, the GPU driver loader (libadrenotools) and the mod libraries beside them.
#   cmake -S android/native -B <build> -G Ninja -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=33 \
#     -DPN_SRC=<tree patched by scripts/patch_upstream.py and android/patch_android.py> -DSDL_DIR=<SDL source> -DIMGUI_DIR=<Dear ImGui> -DSTB_DIR=<stb>
cmake_minimum_required(VERSION 3.22)
project(peanuts_android C CXX ASM)
set(PN_SRC "" CACHE PATH "the patched peanuts-native tree")
set(SDL_DIR "" CACHE PATH "SDL3's source")
set(IMGUI_DIR "" CACHE PATH "Dear ImGui sources")
set(STB_DIR "" CACHE PATH "stb (stb_image.h)")
option(PNL_ENGINE "Build the engine too (arm64 only; off for the launcher alone, on an x86_64 emulator)" ON)
get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(PNL ${REPO}/runtime/src)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
add_subdirectory(${SDL_DIR} ${CMAKE_CURRENT_BINARY_DIR}/sdl EXCLUDE_FROM_ALL)

# ---- The launcher ----
file(GLOB LAUNCHER_SRC CONFIGURE_DEPENDS ${REPO}/launcher/src/*.cpp)
add_library(pnl_launcher SHARED ${LAUNCHER_SRC} pnl_droid.cpp
  ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp
  ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
target_include_directories(pnl_launcher PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${REPO}/launcher/src ${IMGUI_DIR} ${STB_DIR})
target_compile_definitions(pnl_launcher PRIVATE IMGUI_DISABLE_OBSOLETE_FUNCTIONS _GNU_SOURCE PNL_ANDROID=1)
target_compile_options(pnl_launcher PRIVATE -O2 -g -Wall -Wno-unused-function)
target_link_libraries(pnl_launcher PRIVATE SDL3::SDL3 android log dl)

# ---- The bottom screen window ----
add_library(pnl_bottom SHARED ${PNL}/peanuts_bottom.c)
target_include_directories(pnl_bottom PRIVATE ${PNL})
target_compile_definitions(pnl_bottom PRIVATE _GNU_SOURCE PNL_ANDROID=1)
target_compile_options(pnl_bottom PRIVATE -O2 -g -Wall)
target_link_libraries(pnl_bottom PRIVATE SDL3::SDL3 android log dl m)

# ---- Stands for the game in the launcher's process list (pnl_wait.c) ----
add_executable(pnl-wait pnl_wait.c)
target_compile_options(pnl-wait PRIVATE -O2 -Wall)

if(PNL_ENGINE)
  include(engine.cmake)
endif()
