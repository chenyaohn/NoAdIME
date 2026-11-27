# SPDX-License-Identifier: GPL-3.0-only
#
# NoAdIME - Windows 10/11 本地中英文输入法（TSF）
# Copyright (C) 2026 NoAdIME contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 3 only.
# See LICENSE for the full text.

# 候选窗与绘制（M4）。静态库：被 TSF DLL 与单测共同链接。
add_library(noadime-ui STATIC
  CandidateWindow.cpp
  LayeredSurface.cpp
  ScreenUtil.cpp
  Theme.cpp
)

target_include_directories(noadime-ui PUBLIC "${CMAKE_SOURCE_DIR}/src")

target_link_libraries(noadime-ui PUBLIC
  noadime::core
  noadime::common
  gdiplus
  user32
  gdi32
  shcore
)

target_compile_definitions(noadime-ui PUBLIC
  UNICODE
  _UNICODE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
)

add_library(noadime::ui ALIAS noadime-ui)
