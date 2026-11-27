// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_GUIDS_H_
#define NOADIME_TSF_GUIDS_H_

#include <windows.h>
#include <guiddef.h>

namespace noadime {
namespace tsf {

// {B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}
// x86 / x64 共用同一个 CLSID：不同视图的 InprocServer32 指向不同 DLL，
// 系统语言列表里因此只出现一个 NoAdIME 条目（ARCHITECTURE 2.6）。
extern const CLSID CLSID_NoadimeTip;

// {C7D2B4A5-1E3F-4A6B-8C9D-0E1F2A3B4C5D}
// 语言配置文件 GUID（zh-CN 下唯一）。
extern const GUID GUID_NoadimeProfile;

// {D8E3C5B6-2F4A-4B7C-9DAE-1F2B3C4D5E6F}
// 显示属性（编码下划线）。
extern const GUID GUID_NoadimeDisplayAttribute;

// {4F9EBB76-2B4A-4BCC-9F7F-B1A61E2B2C0D}
// 中英态 compartment（每线程一个，Q-4：不做跨应用全局记忆）。
extern const GUID GUID_NoadimeModeCompartment;

// {E9F4D6C7-3A5B-4C8D-AEBF-2C3D4E5F6A70}
// 中文态开启；关闭表示英文态（compartment 用 DWORD 表达）。
inline constexpr DWORD kNoadimeModeChinese = 1;
inline constexpr DWORD kNoadimeModeEnglish = 0;

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_GUIDS_H_
