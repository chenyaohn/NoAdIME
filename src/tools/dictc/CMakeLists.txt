# SPDX-License-Identifier: GPL-3.0-only
#
# NoAdIME - Windows 10/11 本地中英文输入法（TSF）
# Copyright (C) 2026 NoAdIME contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 3 only.
# See LICENSE for the full text.

# 词库工具（M5）：import / build / diag / version。
add_executable(noadime-dict
  AtomicReplace.cpp
  BuildCommand.cpp
  DiagCommand.cpp
  ImportCommand.cpp
  Preview.cpp
  main.cpp
  parsers/ParserRegistry.cpp
  parsers/PlainTextParser.cpp
  parsers/RimeYamlParser.cpp
)

target_include_directories(noadime-dict PRIVATE "${CMAKE_SOURCE_DIR}/src")

target_link_libraries(noadime-dict PRIVATE
  noadime::core
  noadime::common
)

target_compile_definitions(noadime-dict PRIVATE
  UNICODE
  _UNICODE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
)

# 控制台程序 + Unicode 入口（wmain 由 SUBSYSTEM:CONSOLE 自动选择 wmainCRTStartup）。
set_target_properties(noadime-dict PROPERTIES
  OUTPUT_NAME "noadime-dict-${NA_ARCH}"
  SUBSYSTEM CONSOLE
)
