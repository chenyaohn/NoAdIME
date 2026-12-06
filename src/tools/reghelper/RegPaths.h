// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_REGHELPER_REGPATHS_H_
#define NOADIME_TOOLS_REGHELPER_REGPATHS_H_

#include <windows.h>

namespace noadime {
namespace reghelper {

// ---------------------------------------------------------------------------
// GUID 与语言常量（唯一来源，禁止在别处再写一份）
// ---------------------------------------------------------------------------

/// {B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}（与 src/tsf/Guids.cpp 一致）
inline constexpr wchar_t kTipClsid[] = L"{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}";
inline constexpr CLSID kTipClsidValue = {
    0xB5F7A3E1, 0x6C2D, 0x4E8F, {0x9A, 0x1B, 0x2C, 0x3D, 0x4E, 0x5F, 0x6A, 0x7B}};

/// {C7D2B4A5-1E3F-4A6B-8C9D-0E1F2A3B4C5D}
inline constexpr wchar_t kProfileGuid[] = L"{C7D2B4A5-1E3F-4A6B-8C9D-0E1F2A3B4C5D}";
inline constexpr GUID kProfileGuidValue = {
    0xC7D2B4A5, 0x1E3F, 0x4A6B, {0x8C, 0x9D, 0x0E, 0x1F, 0x2A, 0x3B, 0x4C, 0x5D}};

/// {D8E3C5B6-2F4A-4B7C-9DAE-1F2B3C4D5E6F}
inline constexpr wchar_t kDisplayAttributeGuid[] = L"{D8E3C5B6-2F4A-4B7C-9DAE-1F2B3C4D5E6F}";
inline constexpr GUID kDisplayAttributeGuidValue = {
    0xD8E3C5B6, 0x2F4A, 0x4B7C, {0x9D, 0xAE, 0x1F, 0x2B, 0x3C, 0x4D, 0x5E, 0x6F}};

/// {34745C63-B2F0-4784-8B67-5E12C8701A31} = GUID_TFCAT_TIP_KEYBOARD
inline constexpr wchar_t kCatTipKeyboard[] = L"{34745C63-B2F0-4784-8B67-5E12C8701A31}";
inline constexpr GUID kCatTipKeyboardValue = {
    0x34745C63, 0xB2F0, 0x4784, {0x8B, 0x67, 0x5E, 0x12, 0xC8, 0x70, 0x1A, 0x31}};

/// {1D17DEA6-2E5B-4F9C-8D3F-0C2B7A9E4C61} 之外的官方值：
/// GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER = {046B8C80-1647-40F7-9B21-B93B81AABC1B}
inline constexpr wchar_t kCatDisplayAttributeProvider[] = L"{046B8C80-1647-40F7-9B21-B93B81AABC1B}";
inline constexpr GUID kCatDisplayAttributeProviderValue = {
    0x046B8C80, 0x1647, 0x40F7, {0x9B, 0x21, 0xB9, 0x3B, 0x81, 0xAA, 0xBC, 0x1B}};

/// zh-CN LANGID 的注册表子键名（2.6 写作 `{LANG}=0x00000804`）。
inline constexpr wchar_t kLangIdSubKey[] = L"0x00000804";
inline constexpr LANGID kChineseLangId = 0x0804;

/// Win10/11 当前用户的语言配置（`Get-WinUserLanguageList` 的数据源）。
inline constexpr wchar_t kUserLanguageProfileKey[] =
    L"Control Panel\\International\\User Profile\\zh-Hans-CN";
inline constexpr wchar_t kUserInputMethodTip[] =
    L"0804:{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}"
    L"{C7D2B4A5-1E3F-4A6B-8C9D-0E1F2A3B4C5D}";

inline constexpr wchar_t kTextServiceName[] = L"NoAdIME Text Service";
inline constexpr wchar_t kProfileDescription[] = L"NoAdIME";
inline constexpr wchar_t kThreadingModel[] = L"Apartment";
inline constexpr wchar_t kIconFileName[] = L"noadime.ico";

// ---------------------------------------------------------------------------
// 键路径模板（相对 HKLM）
// ---------------------------------------------------------------------------

/// `SOFTWARE\Classes\CLSID\{TIP}`
inline constexpr wchar_t kClsidKey[] =
    L"SOFTWARE\\Classes\\CLSID\\{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}";

/// `SOFTWARE\Classes\CLSID\{TIP}\InprocServer32`
inline constexpr wchar_t kInprocServer32Key[] =
    L"SOFTWARE\\Classes\\CLSID\\{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}\\InprocServer32";

/// `SOFTWARE\Microsoft\CTF\TIP\{TIP}`
inline constexpr wchar_t kCtfTipKey[] =
    L"SOFTWARE\\Microsoft\\CTF\\TIP\\{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}";

/// `…\CTF\TIP\{TIP}\Category\Item\{GUID_TFCAT_TIP_KEYBOARD}`
inline constexpr wchar_t kCtfCategoryKeyboardKey[] =
    L"SOFTWARE\\Microsoft\\CTF\\TIP\\{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}"
    L"\\Category\\Item\\{34745C63-B2F0-4784-8B67-5E12C8701A31}";

/// `…\CTF\TIP\{TIP}\Category\Item\{GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER}`
inline constexpr wchar_t kCtfCategoryDisplayAttributeKey[] =
    L"SOFTWARE\\Microsoft\\CTF\\TIP\\{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}"
    L"\\Category\\Item\\{046B8C80-1647-40F7-9B21-B93B81AABC1B}";

/// `…\CTF\TIP\{TIP}\LanguageProfile\0x00000804\{PROF}`
inline constexpr wchar_t kCtfLanguageProfileKey[] =
    L"SOFTWARE\\Microsoft\\CTF\\TIP\\{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}"
    L"\\LanguageProfile\\0x00000804"
    L"\\{C7D2B4A5-1E3F-4A6B-8C9D-0E1F2A3B4C5D}";

/// `…\CTF\TIP\{TIP}\LanguageProfile\0x00000804`
inline constexpr wchar_t kCtfLanguageRootKey[] =
    L"SOFTWARE\\Microsoft\\CTF\\TIP\\{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}"
    L"\\LanguageProfile\\0x00000804";

}  // namespace reghelper
}  // namespace noadime

#endif  // NOADIME_TOOLS_REGHELPER_REGPATHS_H_
