cmake_minimum_required(VERSION 3.20)

# Eigenstaendiger Android-Nativ-Build: NUR android/src + raylib.
# Kein Verweis auf die Repo-Wurzel, kein Desktop-Code.
project(chess3d-android LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(FETCHCONTENT_QUIET ON)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
set(SUPPORT_FILEFORMAT_GLTF ON CACHE BOOL "" FORCE)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(raylib
  URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
FetchContent_MakeAvailable(raylib)

# Resize-Fix (Rotation/Portrait), wirkt nur auf rcore_android.c
include("${CMAKE_CURRENT_SOURCE_DIR}/../../../../cmake/raylib_resize_fix.cmake")
# Back-Taste als ESC (Pause-Menue), wirkt nur auf rcore_android.c
include("${CMAKE_CURRENT_SOURCE_DIR}/../../../../cmake/raylib_back_fix.cmake")

find_package(Threads REQUIRED)

set(CHESS3D_ANDROID_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../")
set(CHESS3D_SOURCES
  "${CHESS3D_ANDROID_DIR}/src/main.cpp"
  "${CHESS3D_ANDROID_DIR}/src/chess.cpp"
  "${CHESS3D_ANDROID_DIR}/src/ai.cpp"
  "${CHESS3D_ANDROID_DIR}/src/net.cpp"
  "${CHESS3D_ANDROID_DIR}/src/gui.cpp"
  "${CHESS3D_ANDROID_DIR}/src/settings.cpp"
  "${CHESS3D_ANDROID_DIR}/src/render.cpp"
  "${CHESS3D_ANDROID_DIR}/src/audio.cpp"
  "${CHESS3D_ANDROID_DIR}/src/syskb.cpp"
  "${CHESS3D_ANDROID_DIR}/src/bgservice.cpp")

add_library(chess3d SHARED ${CHESS3D_SOURCES})
target_compile_definitions(chess3d PRIVATE CHESS3D_VERSION="1.0.0")
target_link_libraries(chess3d PRIVATE raylib log android)
target_compile_options(chess3d PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
# NativeActivity-Entrypoint aus raylibs statischem Glue erzwingen,
# sonst verwerfen und die App stuerzt beim Start sofort ab.
target_link_options(chess3d PRIVATE "-uANativeActivity_onCreate")
target_include_directories(chess3d PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue)
