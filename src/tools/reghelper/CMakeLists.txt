# SPDX-License-Identifier: GPL-3.0-only
#
# NoAdIME - Windows 10/11 本地中英文输入法（TSF）
# Copyright (C) 2026 NoAdIME contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 3 only.
# See LICENSE for the full text.

# 注册助手（M6）：register / unregister / verify。x86/x64 同源两套构建（2.6）。
add_executable(noadime-reg
  Registrar.cpp
  main.cpp
)

target_include_directories(noadime-reg PRIVATE "${CMAKE_SOURCE_DIR}/src")

target_link_libraries(noadime-reg PRIVATE
  noadime::common
  advapi32
  shell32
  ole32
  user32
)

target_compile_definitions(noadime-reg PRIVATE
  UNICODE
  _UNICODE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
)

set_target_properties(noadime-reg PROPERTIES
  OUTPUT_NAME "noadime-reg-${NA_ARCH}"
  SUBSYSTEM CONSOLE
)
