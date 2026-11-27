# SPDX-License-Identifier: GPL-3.0-only
#
# NoAdIME - Windows 10/11 本地中英文输入法（TSF）
# Copyright (C) 2026 NoAdIME contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 3 only.
# See LICENSE for the full text.

# 文本服务 DLL（M3）。产物名带位宽后缀：noadime-tsf-x64.dll / noadime-tsf-x86.dll（2.6）。
set(NA_TSF_TARGET "noadime-tsf")

add_library(${NA_TSF_TARGET} SHARED
  ClassFactory.cpp
  CompositionSession.cpp
  ContextEdit.cpp
  DisplayAttribute.cpp
  Guids.cpp
  KeyHandler.cpp
  Registration.cpp
  TextService.cpp
  TsfUtil.cpp
  dllmain.cpp
  noadime-tsf.def
)

target_include_directories(${NA_TSF_TARGET} PRIVATE "${CMAKE_SOURCE_DIR}/src")

# 不链接 msctf.lib：本项目只通过 COM 使用 TSF（CoCreateInstance 取 ITfThreadMgr /
# CLSID_TF_CategoryMgr 等），从不调用 TF_CreateThreadMgr 之类导出函数，因此无需导入库。
# 另外 Windows SDK 10.0.26100.0 的 um 目录并不提供 msctf.lib（只有 MsCtfMonitor.lib），
# 链接它必然 LNK1181。
target_link_libraries(${NA_TSF_TARGET} PRIVATE
  noadime::core
  noadime::common
  noadime::ui
  ole32
  oleaut32
  uuid
  gdiplus
  shlwapi
  user32
  gdi32
  advapi32
  shell32
)

target_compile_definitions(${NA_TSF_TARGET} PRIVATE
  UNICODE
  _UNICODE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
)

set_target_properties(${NA_TSF_TARGET} PROPERTIES
  OUTPUT_NAME "${NA_TSF_TARGET}-${NA_ARCH}"
  PREFIX ""
)

add_library(noadime::tsf ALIAS ${NA_TSF_TARGET})
