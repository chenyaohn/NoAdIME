// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/query/Candidate.h"

#include <algorithm>

namespace noadime {
namespace core {

void CandidateList::Clear() noexcept {
  count = 0;
  totalPages = 0;
}

void CandidateList::Add(const Candidate& candidate) noexcept {
  if (count >= kMax) {
    return;
  }
  items[count++] = candidate;
}

void CandidateList::RankAndTruncate() noexcept {
  if (count > kMax) {
    count = kMax;
  }
  // 稳定排序：tier 是第一关键字（P0-21 硬排序），effWeight 是真实信号，
  // origin 只在权重完全相等时决定次序，textHash 兜底保证可复现。
  std::stable_sort(items, items + count, [](const Candidate& left, const Candidate& right) noexcept {
    if (left.tier != right.tier) {
      return static_cast<int>(left.tier) < static_cast<int>(right.tier);
    }
    if (left.effWeight != right.effWeight) {
      return left.effWeight > right.effWeight;
    }
    if (left.origin != right.origin) {
      return static_cast<int>(left.origin) < static_cast<int>(right.origin);
    }
    return left.textHash < right.textHash;
  });
  totalPages = (count + kPageSize - 1) / kPageSize;
}

const char* TierName(Tier tier) noexcept {
  switch (tier) {
    case Tier::Exact:
      return "exact";
    case Tier::Fuzzy:
      return "fuzzy";
    case Tier::Typo:
      return "typo";
    default:
      return "exact";
  }
}

}  // namespace core
}  // namespace noadime
