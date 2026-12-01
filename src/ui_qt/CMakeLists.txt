# Optional / legacy: Qt UI is built by the ROOT CMakeLists.txt (PPSX33 + PPSX33Modify targets).
# This file is kept for IDE navigation only — do not treat as the primary build.
#
# Graphics backends (runtime, not UI): OpenGL 4.5 (default) + DirectX 11 (Modify.exe).

cmake_minimum_required(VERSION 3.20)
# When opened alone, point at repo root sources:
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  message(FATAL_ERROR "Build from repository root CMakeLists.txt (OpenGL 4.5 + DirectX 11).")
endif()
