// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_HASH_H_
#define NOADIME_COMMON_HASH_H_

#include "common/Types.h"

namespace noadime {
namespace common {

/// FNV-1a 64（词典键、词条文本、用户词频 code/word 哈希的统一算法）。
[[nodiscard]] inline u64 Fnv1a64(StringView text) noexcept {
  u64 hash = 1469598103934665603ull;  // FNV offset basis
  for (const char ch : text) {
    hash ^= static_cast<u8>(ch);
    hash *= 1099511628211ull;  // FNV prime
  }
  return hash;
}

[[nodiscard]] inline u64 Fnv1a64(const void* data, std::size_t len) noexcept {
  const u8* bytes = static_cast<const u8*>(data);
  u64 hash = 1469598103934665603ull;
  for (std::size_t i = 0; i < len; ++i) {
    hash ^= bytes[i];
    hash *= 1099511628211ull;
  }
  return hash;
}

/// FNV-1a 32（词典哈希槽定位；与 reader 必须使用同一算法）。
[[nodiscard]] inline u32 Fnv1a32(StringView text) noexcept {
  u32 hash = 2166136261u;
  for (const char ch : text) {
    hash ^= static_cast<u8>(ch);
    hash *= 16777619u;
  }
  return hash;
}

}  // namespace common

using common::Fnv1a32;
using common::Fnv1a64;

}  // namespace noadime

#endif  // NOADIME_COMMON_HASH_H_
