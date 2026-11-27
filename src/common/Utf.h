// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_UTF_H_
#define NOADIME_COMMON_UTF_H_

#include <string>

#include "common/Types.h"

namespace noadime {
namespace common {

/// UTF-8 校验结果。`badOffset` 指向首个非法序列的起始字节。
struct Utf8Check {
  bool ok = true;
  std::size_t badOffset = 0;
  std::size_t codePoints = 0;
};

/// 严格校验 UTF-8（拒绝过长编码、代理区码点、> U+10FFFF）。
/// 容忍 BOM：`EF BB BF` 只被计为 0 个码点（是否跳过由调用方决定）。
[[nodiscard]] Utf8Check Utf8Validate(StringView text) noexcept;

/// UTF-8 → UTF-16。非法序列返回 false（不产生半成品）。
[[nodiscard]] bool Utf8ToUtf16(StringView text, std::wstring& out) noexcept;

/// UTF-16 → UTF-8。非法序列返回 false。
[[nodiscard]] bool Utf16ToUtf8(WStringView text, std::string& out) noexcept;

/// UTF-8 码点数量（调用方需先确认 Utf8Validate 通过）。
[[nodiscard]] std::size_t Utf8CodePointCount(StringView text) noexcept;

/// 若 `text` 以 UTF-8 BOM 开头，返回去掉 BOM 的视图，否则原样返回。
[[nodiscard]] StringView StripUtf8Bom(StringView text) noexcept;

}  // namespace common

using common::StripUtf8Bom;
using common::Utf8Check;
using common::Utf8CodePointCount;
using common::Utf8ToUtf16;
using common::Utf8Validate;
using common::Utf16ToUtf8;

}  // namespace noadime

#endif  // NOADIME_COMMON_UTF_H_
