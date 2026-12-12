cmake_minimum_required(VERSION 3.20)
project(openboardgames VERSION 2.0.1 LANGUAGES C CXX)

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
if(ANDROID)
  # raylib erkennt die NDK-Toolchain nicht von selbst und baute sonst fuer den Desktop
  set(PLATFORM Android CACHE STRING "" FORCE)
endif()
if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
  # 32-Bit-Windows ist fuer aeltere Rechner bis zurueck zu XP da, deren Grafik
  # oft kein OpenGL 3.3 kann
  set(OPENGL_VERSION "2.1" CACHE STRING "" FORCE)
endif()
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(raylib
  URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
FetchContent_MakeAvailable(raylib)
if(ANDROID)
  include(android/cmake/raylib_resize_fix.cmake)
  include(android/cmake/raylib_back_fix.cmake)
endif()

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
  src/shell/settings.cpp)
if(ANDROID)
  list(APPEND SHELL_SOURCES src/shell/platform_android.cpp)
elseif(WIN32)
  list(APPEND SHELL_SOURCES src/shell/platform_windows.cpp)
  if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    list(APPEND SHELL_SOURCES src/shell/platform_windows_xp.c)  # 32 Bit laeuft auch unter XP
  endif()
else()
  list(APPEND SHELL_SOURCES src/shell/platform_linux.cpp)
endif()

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

set(APP_SOURCES
  src/main.cpp
  src/games/games.cpp
  ${SHELL_SOURCES}
  ${CHESS_SOURCES}
  ${MILL_SOURCES}
  ${CHECKERS_SOURCES}
  ${MAUMAU_SOURCES})

if(ANDROID)
  # Bibliothek fuer die NativeActivity; gebaut wird ueber Gradle, siehe android/README.md
  add_library(openboardgames SHARED ${APP_SOURCES})
  target_link_libraries(openboardgames PRIVATE raylib log android)
  target_include_directories(openboardgames PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue)
  # Einstiegspunkt aus raylibs statischem Glue behalten, sonst verwirft ihn der
  # Linker und die App stuerzt beim Start ab
  target_link_options(openboardgames PRIVATE -uANativeActivity_onCreate)
elseif(WIN32)
  # Fensteranwendung ohne Konsole; gebaut wird mit MinGW, siehe packaging/build_windows.sh
  enable_language(RC)
  add_executable(openboardgames WIN32 ${APP_SOURCES} packaging/windows/openboardgames.rc)
  set_target_properties(openboardgames PROPERTIES OUTPUT_NAME OpenBoardgames)
  target_include_directories(openboardgames PRIVATE packaging/windows)  # Symbol und Manifest fuer windres
  if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    set_source_files_properties(packaging/windows/openboardgames.rc PROPERTIES COMPILE_DEFINITIONS OBG_XP)
  endif()
  target_link_libraries(openboardgames PRIVATE raylib Threads::Threads ws2_32 iphlpapi shell32 ole32 uuid)
  # Eine exe ohne Begleit-DLLs: Laufzeitbibliotheken statisch einbinden
  target_link_options(openboardgames PRIVATE -static)
  install(TARGETS openboardgames RUNTIME DESTINATION .)
  install(DIRECTORY assets DESTINATION .)
else()
  add_executable(openboardgames ${APP_SOURCES})
  target_link_libraries(openboardgames PRIVATE raylib Threads::Threads)
  # Portabler fuer das AppImage: C++-Runtime statisch einbinden
  target_link_options(openboardgames PRIVATE -static-libstdc++ -static-libgcc -Wl,--as-needed)
  install(TARGETS openboardgames RUNTIME DESTINATION bin)
  install(DIRECTORY assets/ DESTINATION share/openboardgames)
endif()
target_include_directories(openboardgames PRIVATE src)
target_compile_definitions(openboardgames PRIVATE OBG_VERSION="${PROJECT_VERSION}")
target_compile_options(openboardgames PRIVATE
  $<$<COMPILE_LANGUAGE:C,CXX>:-Wall;-Wextra;-Wno-missing-field-initializers>)

if(ANDROID OR CMAKE_CROSSCOMPILING)
  return()  # die Tests laufen auf dem Entwicklungsrechner
endif()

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

add_executable(i18n_test tests/i18n_test.cpp)
add_test(NAME i18n COMMAND i18n_test)
