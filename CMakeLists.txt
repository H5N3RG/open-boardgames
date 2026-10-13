cmake_minimum_required(VERSION 3.20)
project(openboardgames VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET ON)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
set(SUPPORT_FILEFORMAT_GLTF ON CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_X11 ON CACHE BOOL "" FORCE)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(raylib
  URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
FetchContent_MakeAvailable(raylib)

find_package(Threads REQUIRED)

# Anwendung: Fenster, Spielauswahl, gemeinsame Oberflaeche und Dienste
set(SHELL_SOURCES
  src/shell/shell.cpp
  src/shell/gui.cpp
  src/shell/audio.cpp
  src/shell/render3d.cpp
  src/shell/hud.cpp
  src/shell/lobby.cpp
  src/shell/net.cpp
  src/shell/ini.cpp
  src/shell/settings.cpp
  src/shell/platform_linux.cpp)

# Spiele: je ein eigenstaendiges Modul unter src/games/<id>/
set(CHESS_SOURCES
  src/games/chess/module.cpp
  src/games/chess/chess.cpp
  src/games/chess/ai.cpp
  src/games/chess/render.cpp
  src/games/chess/settings.cpp)

set(MILL_SOURCES
  src/games/mill/module.cpp
  src/games/mill/mill.cpp
  src/games/mill/ai.cpp
  src/games/mill/view.cpp
  src/games/mill/settings.cpp)

set(CHECKERS_SOURCES
  src/games/checkers/module.cpp
  src/games/checkers/checkers.cpp
  src/games/checkers/ai.cpp
  src/games/checkers/view.cpp
  src/games/checkers/settings.cpp)

set(MAUMAU_SOURCES
  src/games/maumau/module.cpp
  src/games/maumau/maumau.cpp
  src/games/maumau/ai.cpp
  src/games/maumau/view.cpp
  src/games/maumau/settings.cpp)

add_executable(openboardgames
  src/main.cpp
  src/games/games.cpp
  ${SHELL_SOURCES}
  ${CHESS_SOURCES}
  ${MILL_SOURCES}
  ${CHECKERS_SOURCES}
  ${MAUMAU_SOURCES})
target_include_directories(openboardgames PRIVATE src)
target_compile_definitions(openboardgames PRIVATE OBG_VERSION="${PROJECT_VERSION}")
target_link_libraries(openboardgames PRIVATE raylib Threads::Threads)
target_compile_options(openboardgames PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
# Portabler fuer das AppImage: C++-Runtime statisch einbinden
target_link_options(openboardgames PRIVATE -static-libstdc++ -static-libgcc -Wl,--as-needed)

install(TARGETS openboardgames RUNTIME DESTINATION bin)
install(DIRECTORY assets/ DESTINATION share/openboardgames)

# Tests: ctest --test-dir build
enable_testing()
add_executable(perft_test tests/perft.cpp src/games/chess/chess.cpp)
add_executable(ai_test tests/ai_test.cpp src/games/chess/ai.cpp src/games/chess/chess.cpp)
target_link_libraries(ai_test PRIVATE Threads::Threads)
add_executable(mill_test tests/mill_test.cpp src/games/mill/mill.cpp src/games/mill/ai.cpp)
target_link_libraries(mill_test PRIVATE Threads::Threads)
add_executable(checkers_test tests/checkers_test.cpp src/games/checkers/checkers.cpp src/games/checkers/ai.cpp)
target_link_libraries(checkers_test PRIVATE Threads::Threads)
add_executable(maumau_test tests/maumau_test.cpp src/games/maumau/maumau.cpp src/games/maumau/ai.cpp)
add_test(NAME perft COMMAND perft_test)
add_test(NAME ai COMMAND ai_test)
add_test(NAME mill COMMAND mill_test)
add_test(NAME checkers COMMAND checkers_test)
add_test(NAME maumau COMMAND maumau_test)
