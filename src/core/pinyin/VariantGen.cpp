// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/pinyin/VariantGen.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace noadime {
namespace core {
namespace {

/// 错拼变体的位置窗口（5.3：只对最后 1~2 个音节区域操作）。
constexpr int kSwapWindow = 8;
constexpr int kSwapMax = 7;
constexpr int kDeleteWindow = 6;
constexpr int kDeleteMax = 6;
constexpr int kInsertMax = 12;

bool Contains(const std::string* list, int count, const std::string& value) noexcept {
  for (int i = 0; i < count; ++i) {
    if (list[i] == value) {
      return true;
    }
  }
  return false;
}

}  // namespace

int VariantGen::FuzzyVariants(const SegResult& segmentation, std::string* out,
                             int maxOut) const noexcept {
  if (out == nullptr || maxOut <= 0 || !m_scheme.IsValid() || segmentation.count <= 0) {
    return 0;
  }

  // 笛卡尔积：每个音节取"自身 + ≤3 个模糊备选"，逐步展开并裁剪到 maxOut。
  std::vector<std::string> accumulated;
  accumulated.reserve(static_cast<std::size_t>(maxOut) * 2u);
  accumulated.emplace_back();

  for (int index = 0; index < segmentation.count; ++index) {
    const u16 syllId = segmentation.syllIds[index];
    const StringView syllable = m_scheme.Syllable(syllId);
    if (syllable.empty()) {
      return 0;
    }

    std::vector<std::string> options;
    options.emplace_back(syllable);
    const std::span<const u16> alternatives = m_scheme.FuzzyAlternatives(syllId);
    for (const u16 alternativeId : alternatives) {
      const StringView alternative = m_scheme.Syllable(alternativeId);
      if (!alternative.empty()) {
        options.emplace_back(alternative);
      }
    }

    std::vector<std::string> next;
    next.reserve(accumulated.size() * options.size());
    for (const std::string& prefix : accumulated) {
      for (const std::string& option : options) {
        if (next.size() >= static_cast<std::size_t>(maxOut)) {
          break;
        }
        next.push_back(prefix + option);
      }
    }
    accumulated.swap(next);
    if (accumulated.empty()) {
      return 0;
    }
  }

  const std::string original = [&segmentation, this]() {
    std::string text;
    for (int i = 0; i < segmentation.count; ++i) {
      text.append(m_scheme.Syllable(segmentation.syllIds[i]));
    }
    return text;
  }();

  int written = 0;
  for (const std::string& candidate : accumulated) {
    if (written >= maxOut) {
      break;
    }
    if (candidate == original) {
      continue;  // 原样组合属于 Tier 0，不重复生成
    }
    if (Contains(out, written, candidate)) {
      continue;
    }
    out[written++] = candidate;
  }
  return written;
}

bool VariantGen::Accept(const std::string& candidate, int originalLength, std::string* out,
                       int written, int maxOut) const noexcept {
  if (written >= maxOut) {
    return false;
  }
  const int lengthDelta = std::abs(static_cast<int>(candidate.size()) - originalLength);
  if (lengthDelta > 1) {
    return false;  // 三重误纠控制 (b)
  }
  if (!m_scheme.Segmentable(candidate)) {
    return false;  // 三重误纠控制 (c)：必须可完全分段，避免死键
  }
  if (Contains(out, written, candidate)) {
    return false;
  }
  return true;
}

int VariantGen::TypoVariants(StringView letters, std::string* out, int maxOut) const noexcept {
  if (out == nullptr || maxOut <= 0 || !m_scheme.IsValid() || letters.size() < 2) {
    return 0;
  }
  maxOut = std::min(maxOut, kMaxTypoVariants);

  const std::string text(letters);
  const int length = static_cast<int>(text.size());
  int written = 0;

  // ① 相邻颠倒（末 8 个字符内）
  int swaps = 0;
  for (int i = std::max(0, length - kSwapWindow); i + 1 < length && swaps < kSwapMax; ++i) {
    std::string candidate = text;
    std::swap(candidate[static_cast<std::size_t>(i)], candidate[static_cast<std::size_t>(i) + 1]);
    if (candidate == text) {
      continue;
    }
    if (!Accept(candidate, length, out, written, maxOut)) {
      continue;
    }
    out[written++] = candidate;
    ++swaps;
  }

  // ② 漏字母（末 6 个字符中删除任一，结果长度 ≥ 2）
  int deletions = 0;
  for (int i = std::max(0, length - kDeleteWindow); i < length && deletions < kDeleteMax; ++i) {
    if (length - 1 < 2) {
      break;
    }
    std::string candidate = text;
    candidate.erase(static_cast<std::size_t>(i), 1);
    if (!Accept(candidate, length, out, written, maxOut)) {
      continue;
    }
    out[written++] = candidate;
    ++deletions;
  }

  // ③ 多字母（末位插入一个合法音节首字母，避免 26 倍爆炸）
  int insertions = 0;
  for (int letter = 0; letter < kAlphaKeyCount && insertions < kInsertMax; ++letter) {
    const char ch = static_cast<char>('a' + letter);
    if (m_scheme.SyllableByPrefix(ch).empty()) {
      continue;  // 该字母不能作为任何音节首字母
    }
    std::string candidate = text;
    candidate.push_back(ch);
    if (!Accept(candidate, length, out, written, maxOut)) {
      continue;
    }
    out[written++] = candidate;
    ++insertions;
  }

  return written;
}

}  // namespace core
}  // namespace noadime
