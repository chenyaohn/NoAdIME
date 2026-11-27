// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "common/Utf.h"

#include <windows.h>

namespace noadime {
namespace common {
namespace {

constexpr u8 kBom0 = 0xEFu;
constexpr u8 kBom1 = 0xBBu;
constexpr u8 kBom2 = 0xBFu;

/// 校验单个多字节序列，返回该序列长度；非法返回 0。
std::size_t ValidateSequence(const u8* bytes, std::size_t remaining) noexcept {
  const u8 lead = bytes[0];
  if (lead < 0x80u) {
    return 1;
  }
  std::size_t length = 0;
  u32 codePoint = 0;
  if ((lead & 0xE0u) == 0xC0u) {
    length = 2;
    codePoint = lead & 0x1Fu;
  } else if ((lead & 0xF0u) == 0xE0u) {
    length = 3;
    codePoint = lead & 0x0Fu;
  } else if ((lead & 0xF8u) == 0xF0u) {
    length = 4;
    codePoint = lead & 0x07u;
  } else {
    return 0;  // 0x80..0xBF（孤立续字节）或 0xF8..0xFF（非法首字节）
  }
  if (remaining < length) {
    return 0;
  }
  for (std::size_t i = 1; i < length; ++i) {
    if ((bytes[i] & 0xC0u) != 0x80u) {
      return 0;
    }
    codePoint = (codePoint << 6) | (bytes[i] & 0x3Fu);
  }
  // 过长编码
  if (length == 2 && codePoint < 0x80u) {
    return 0;
  }
  if (length == 3 && codePoint < 0x800u) {
    return 0;
  }
  if (length == 4 && codePoint < 0x10000u) {
    return 0;
  }
  // 代理区与上界
  if (codePoint >= 0xD800u && codePoint <= 0xDFFFu) {
    return 0;
  }
  if (codePoint > 0x10FFFFu) {
    return 0;
  }
  return length;
}

}  // namespace

Utf8Check Utf8Validate(StringView text) noexcept {
  Utf8Check result{};
  const auto* bytes = reinterpret_cast<const u8*>(text.data());
  const std::size_t size = text.size();
  std::size_t offset = 0;
  bool first = true;
  while (offset < size) {
    const std::size_t length = ValidateSequence(bytes + offset, size - offset);
    if (length == 0) {
      result.ok = false;
      result.badOffset = offset;
      return result;
    }
    if (first && length == 3 && bytes[0] == kBom0 && bytes[1] == kBom1 && bytes[2] == kBom2) {
      // BOM 不计入码点数
    } else {
      ++result.codePoints;
    }
    first = false;
    offset += length;
  }
  return result;
}

std::size_t Utf8CodePointCount(StringView text) noexcept {
  const auto* bytes = reinterpret_cast<const u8*>(text.data());
  const std::size_t size = text.size();
  std::size_t offset = 0;
  std::size_t count = 0;
  while (offset < size) {
    const std::size_t length = ValidateSequence(bytes + offset, size - offset);
    if (length == 0) {
      ++count;  // 非法字节按 1 个码点计，保证不越界
      ++offset;
      continue;
    }
    ++count;
    offset += length;
  }
  return count;
}

StringView StripUtf8Bom(StringView text) noexcept {
  if (text.size() >= 3 && static_cast<u8>(text[0]) == kBom0 &&
      static_cast<u8>(text[1]) == kBom1 && static_cast<u8>(text[2]) == kBom2) {
    return text.substr(3);
  }
  return text;
}

bool Utf8ToUtf16(StringView text, std::wstring& out) noexcept {
  out.clear();
  if (text.empty()) {
    return true;
  }
  const int size = static_cast<int>(text.size());
  const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
  if (needed <= 0) {
    return false;
  }
  std::wstring buffer;
  buffer.resize(static_cast<std::size_t>(needed));
  const int written =
      MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, buffer.data(), needed);
  if (written != needed) {
    return false;
  }
  out.swap(buffer);
  return true;
}

bool Utf16ToUtf8(WStringView text, std::string& out) noexcept {
  out.clear();
  if (text.empty()) {
    return true;
  }
  const int size = static_cast<int>(text.size());
  const int needed =
      WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size, nullptr, 0, nullptr, nullptr);
  if (needed <= 0) {
    return false;
  }
  std::string buffer;
  buffer.resize(static_cast<std::size_t>(needed));
  const int written = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size,
                                          buffer.data(), needed, nullptr, nullptr);
  if (written != needed) {
    return false;
  }
  out.swap(buffer);
  return true;
}

}  // namespace common
}  // namespace noadime
