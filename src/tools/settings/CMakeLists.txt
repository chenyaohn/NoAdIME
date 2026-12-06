# SPDX-License-Identifier: GPL-3.0-only
#
# NoAdIME - Windows 10/11 本地中英文输入法（TSF）
# Copyright (C) 2026 NoAdIME contributors

add_executable(noadime-settings WIN32
    main.cpp
)

target_include_directories(noadime-settings PRIVATE "${CMAKE_SOURCE_DIR}/src")

target_link_libraries(noadime-settings PRIVATE
    noadime::common
    user32
    gdi32
    shell32
    comctl32
)

target_compile_definitions(noadime-settings PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

set_target_properties(noadime-settings PROPERTIES
    OUTPUT_NAME "noadime-settings"
)
