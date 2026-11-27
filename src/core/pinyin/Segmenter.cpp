// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/pinyin/Segmenter.h"

#include <string>

namespace noadime {
namespace core {
namespace {

/// DFS 节点上限：防止 `aaaaaaaa...` 这类输入导致指数级枚举。
constexpr int kMaxSearchNodes = 512;

struct SearchState {
  const SchemeTables& scheme;
  StringView letters;
  SegResult* out;
  int maxOut;
  int found;
  int nodes;
};

void CollectSegmentations(SearchState& state, SegResult& current, std::size_t position) noexcept {
  if (state.found >= state.maxOut || state.nodes >= kMaxSearchNodes) {
    return;
  }
  ++state.nodes;
  if (position == state.letters.size()) {
    state.out[state.found] = current;
    state.out[state.found].complete = true;
    state.out[state.found].consumed = static_cast<int>(position);
    ++state.found;
    return;
  }
  const int maxLength = state.scheme.MaxSyllableLength();
  for (int len = maxLength; len >= 1; --len) {
    const std::size_t end = position + static_cast<std::size_t>(len);
    if (end > state.letters.size()) {
      continue;
    }
    if (current.count >= kMaxSegSyllables) {
      return;
    }
    const u16 syllId =
        state.scheme.FindSyllable(state.letters.substr(position, static_cast<std::size_t>(len)));
    if (syllId == 0) {
      continue;
    }
    current.syllIds[current.count] = syllId;
    ++current.count;
    CollectSegmentations(state, current, end);
    --current.count;
    if (state.found >= state.maxOut || state.nodes >= kMaxSearchNodes) {
      return;
    }
  }
}

}  // namespace

SegResult Segmenter::Segment(StringView letters) const noexcept {
  SegResult result;
  if (letters.empty() || !m_scheme.IsValid()) {
    return result;
  }
  std::size_t position = 0;
  const int maxLength = m_scheme.MaxSyllableLength();
  while (position < letters.size()) {
    bool matched = false;
    for (int len = maxLength; len >= 1; --len) {
      const std::size_t end = position + static_cast<std::size_t>(len);
      if (end > letters.size()) {
        continue;
      }
      const u16 syllId =
          m_scheme.FindSyllable(letters.substr(position, static_cast<std::size_t>(len)));
      if (syllId == 0) {
        continue;
      }
      if (result.count >= kMaxSegSyllables) {
        break;
      }
      result.syllIds[result.count] = syllId;
      ++result.count;
      position = end;
      matched = true;
      break;
    }
    if (!matched) {
      break;  // 末音节不完整
    }
  }
  result.consumed = static_cast<int>(position);
  result.complete = (position == letters.size()) && result.count > 0;
  return result;
}

int Segmenter::SegmentAlternatives(StringView letters, SegResult* out, int maxOut) const noexcept {
  if (out == nullptr || maxOut <= 0 || letters.empty() || !m_scheme.IsValid()) {
    return 0;
  }
  SearchState state{m_scheme, letters, out, maxOut, 0, 0};
  SegResult current;
  CollectSegmentations(state, current, 0);
  return state.found;
}

Segmenter::PrefixPart Segmenter::SplitCompletePrefix(StringView letters) const noexcept {
  PrefixPart part;
  if (letters.empty() || !m_scheme.IsValid()) {
    return part;
  }
  const SegResult seg = Segment(letters);
  part.complete = letters.substr(0, static_cast<std::size_t>(seg.consumed));
  part.partialLast = letters.substr(static_cast<std::size_t>(seg.consumed));
  part.ok = seg.consumed > 0 || !letters.empty();
  return part;
}

}  // namespace core
}  // namespace noadime
