# SPDX-License-Identifier: GPL-3.0-only
# NoAdIME - Windows 10/11 本地中英文输入法（TSF）
# 顶层构建脚本。仅依赖 Windows SDK + MSVC + CMake + Ninja，零第三方运行时依赖。

cmake_minimum_required(VERSION 3.21)

project(NoAdIME
        VERSION 1.1.3
        DESCRIPTION "NoAdIME TSF Chinese/English input method"
        LANGUAGES CXX)

# ---------------------------------------------------------------------------
# 全局配置
# ---------------------------------------------------------------------------

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(NA_ENABLE_TESTS "Build the self-hosted unit test runner" ON)
option(NA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)

# 架构判定：架构必须由 vcvarsall.bat x86|x64 决定（见 ARCHITECTURE 11.1 / A4）
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(NA_ARCH "x64")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
  set(NA_ARCH "x86")
else()
  message(FATAL_ERROR "NoAdIME: unsupported pointer size, only x86/x64 are supported")
endif()
message(STATUS "NoAdIME: target architecture = ${NA_ARCH}")

# 输出目录：build/<arch>/Release|Debug（见 ARCHITECTURE 16.8）
string(TOLOWER "${CMAKE_BUILD_TYPE}" NA_CFG_LC)
if(NA_CFG_LC STREQUAL "debug")
  set(NA_OUT_SUBDIR "Debug")
else()
  set(NA_OUT_SUBDIR "Release")
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${NA_OUT_SUBDIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${NA_OUT_SUBDIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# 静态 CRT（N-24：不依赖 VC++ Redistributable）
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
  add_compile_options(
      /W4
      /permissive-
      /utf-8
      /Zc:__cplusplus
      /Zc:preprocessor
      /EHsc
      /GS
      /guard:cf
      /MP)
  if(NA_WARNINGS_AS_ERRORS)
    add_compile_options(/WX)
  endif()
  # 缓解措施（ARCHITECTURE 11.1）
  # /HIGHENTROPYVA 只对 64 位有效；x86 目标加它会直接 LNK1246。
  add_link_options(/DYNAMICBASE /NXCOMPAT /guard:cf)
  if(NA_ARCH STREQUAL "x64")
    add_link_options(/HIGHENTROPYVA)
  endif()
  if(NA_CFG_LC STREQUAL "debug")
    add_compile_options(/Od /RTC1)
  else()
    add_compile_options(/O2 /Oi /Gy /GL)
    add_link_options(/LTCG)
  endif()
  # 统一宏：避免 windows.h 拉入 min/max 宏与 GDI+ 冲突
  add_compile_definitions(
      WIN32_LEAN_AND_MEAN
      NOMINMAX
      UNICODE
      _UNICODE
      _CRT_SECURE_NO_WARNINGS)
endif()

# 公共包含目录（各模块统一从 src/ 根开始引用，如 "common/Types.h"）
set(NA_SRC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/src")
include_directories("${NA_SRC_ROOT}")

# 版本宏（各命令行工具与 config/build.ver 共用）
add_compile_definitions(
    NA_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    NA_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    NA_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    NA_VERSION_STRING="${PROJECT_VERSION}")

# ---------------------------------------------------------------------------
# 子目录
# ---------------------------------------------------------------------------
add_subdirectory(src/common)
add_subdirectory(src/core)
add_subdirectory(src/ui)
add_subdirectory(src/tsf)
add_subdirectory(src/tools/dictc)
add_subdirectory(src/tools/reghelper)
add_subdirectory(src/tools/settings)

if(NA_ENABLE_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
# 汇总信息
# ---------------------------------------------------------------------------
message(STATUS "NoAdIME: build type      = ${CMAKE_BUILD_TYPE}")
message(STATUS "NoAdIME: output dir      = ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
message(STATUS "NoAdIME: tests           = ${NA_ENABLE_TESTS}")
