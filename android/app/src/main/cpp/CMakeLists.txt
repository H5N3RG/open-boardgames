cmake_minimum_required(VERSION 3.20)

# Duenner Wrapper: Der eigentliche Build (Sourcen, raylib per FetchContent)
# steht in der Repo-Wurzel, damit es nur EINE Sourcen-Liste gibt.
# Gradle ruft diese Datei mit der NDK-Toolchain auf; alles wird vererbt.
project(chess3d-android-wrapper NONE)

set(CHESS3D_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." CACHE PATH "chess3d Repo-Wurzel")
set(CHESS3D_ANDROID_LIB ON CACHE BOOL "" FORCE)

add_subdirectory("${CHESS3D_ROOT}" "${CMAKE_BINARY_DIR}/chess3d-root")
