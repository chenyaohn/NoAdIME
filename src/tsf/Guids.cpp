// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tsf/Guids.h"

namespace noadime {
namespace tsf {

// 显式初始化（不依赖 uuid.lib / DEFINE_GUID）：值与 2.6 节、reghelper 完全一致。
const CLSID CLSID_NoadimeTip = {0xB5F7A3E1,
                                0x6C2D,
                                0x4E8F,
                                {0x9A, 0x1B, 0x2C, 0x3D, 0x4E, 0x5F, 0x6A, 0x7B}};

const GUID GUID_NoadimeProfile = {0xC7D2B4A5,
                                  0x1E3F,
                                  0x4A6B,
                                  {0x8C, 0x9D, 0x0E, 0x1F, 0x2A, 0x3B, 0x4C, 0x5D}};

const GUID GUID_NoadimeDisplayAttribute = {0xD8E3C5B6,
                                           0x2F4A,
                                           0x4B7C,
                                           {0x9D, 0xAE, 0x1F, 0x2B, 0x3C, 0x4D, 0x5E, 0x6F}};

const GUID GUID_NoadimeModeCompartment = {0x4F9EBB76,
                                          0x2B4A,
                                          0x4BCC,
                                          {0x9F, 0x7F, 0xB1, 0xA6, 0x1E, 0x2B, 0x2C, 0x0D}};

}  // namespace tsf
}  // namespace noadime
