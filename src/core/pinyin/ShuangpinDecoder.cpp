// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/pinyin/ShuangpinDecoder.h"

namespace noadime {
namespace core {

DecodeResult ShuangpinDecoder::Decode(StringView keys) const noexcept {
  DecodeResult result;
  if (keys.empty()) {
    result.status = DecodeStatus::Empty;
    return result;
  }
  if (!m_scheme.IsValid()) {
    result.status = DecodeStatus::NotShuangpin;
    return result;
  }

  std::size_t position = 0;
  while (position + 1 < keys.size()) {
    const u16 syllId = m_scheme.DecodeShuangpin(keys[position], keys[position + 1]);
    if (syllId == 0) {
      result.status = DecodeStatus::NotShuangpin;
      result.letters.clear();
      result.syllableCount = 0;
      return result;
    }
    const StringView syllable = m_scheme.Syllable(syllId);
    if (syllable.empty()) {
      result.status = DecodeStatus::NotShuangpin;
      result.letters.clear();
      result.syllableCount = 0;
      return result;
    }
    result.letters.append(syllable);
    ++result.syllableCount;
    position += 2;
  }

  if (position < keys.size()) {
    result.pendingKey = keys[position];
    result.status = DecodeStatus::Pending;
    return result;
  }
  result.status = DecodeStatus::Ok;
  return result;
}

int ShuangpinDecoder::CompletePending(const DecodeResult& result, std::string* out,
                                      int maxOut) const noexcept {
  if (out == nullptr || maxOut <= 0 || result.status != DecodeStatus::Pending ||
      !m_scheme.IsValid() || result.pendingKey == '\0') {
    return 0;
  }
  int written = 0;
  const int keyCount = m_scheme.ShuangpinKeyCount();
  for (int index = 0; index < keyCount && written < maxOut; ++index) {
    const char second = SchemeTables::KeyFromIndex(index);
    if (second == '\0') {
      continue;
    }
    const u16 syllId = m_scheme.DecodeShuangpin(result.pendingKey, second);
    if (syllId == 0) {
      continue;
    }
    const StringView syllable = m_scheme.Syllable(syllId);
    if (syllable.empty()) {
      continue;
    }
    out[written].assign(result.letters);
    out[written].append(syllable);
    ++written;
  }
  return written;
}

}  // namespace core
}  // namespace noadime
