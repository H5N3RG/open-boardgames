cmake_minimum_required(VERSION 3.20)
project(chess3d VERSION 1.0.0 LANGUAGES C CXX)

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

set(CHESS3D_SOURCES
  src/main.cpp
  src/chess.cpp
  src/ai.cpp
  src/net.cpp
  src/gui.cpp
  src/settings.cpp
  src/render.cpp
  src/audio.cpp)

# Android-Port (siehe android/): NativeActivity-Lib statt Desktop-Programm.
# Wird aus android/app/src/main/cpp/CMakeLists.txt mit -DCHESS3D_ANDROID_LIB=ON eingebunden.
option(CHESS3D_ANDROID_LIB "Als Android-NativeActivity-Lib bauen (kein Desktop-Programm, keine Tests)" OFF)

if(CHESS3D_ANDROID_LIB)
  add_library(chess3d SHARED ${CHESS3D_SOURCES})
  target_compile_definitions(chess3d PRIVATE CHESS3D_VERSION="${PROJECT_VERSION}")
  target_link_libraries(chess3d PRIVATE raylib log android)
  target_compile_options(chess3d PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
  # Das NativeActivity-Entrypoint-Symbol aus raylibs nativem Glue erzwingen:
  # raylib wird statisch gelinkt, sonst wuerde der Linker ANativeActivity_onCreate
  # verwerfen und die App stuerzt beim Start sofort ab.
  target_link_options(chess3d PRIVATE "-uANativeActivity_onCreate")
  # NDK-Header fuer android_native_app_glue.h (Settings-Pfad im internen Speicher)
  target_include_directories(chess3d PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue)
else()
add_executable(chess3d ${CHESS3D_SOURCES})
target_compile_definitions(chess3d PRIVATE CHESS3D_VERSION="${PROJECT_VERSION}")
target_link_libraries(chess3d PRIVATE raylib Threads::Threads)
target_compile_options(chess3d PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
# Portabler fuer das AppImage: C++-Runtime statisch einbinden
target_link_options(chess3d PRIVATE -static-libstdc++ -static-libgcc -Wl,--as-needed)

install(TARGETS chess3d RUNTIME DESTINATION bin)
install(DIRECTORY assets/ DESTINATION share/chess3d)

# Tests: ctest --test-dir build
enable_testing()
add_executable(perft_test tests/perft.cpp src/chess.cpp)
add_executable(ai_test tests/ai_test.cpp src/ai.cpp src/chess.cpp)
target_link_libraries(ai_test PRIVATE Threads::Threads)
add_test(NAME perft COMMAND perft_test)
add_test(NAME ai COMMAND ai_test)
endif()
