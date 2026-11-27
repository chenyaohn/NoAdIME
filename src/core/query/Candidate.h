// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_CANDIDATE_H_
#define NOADIME_CORE_CANDIDATE_H_

#include "common/Constants.h"
#include "common/Types.h"

namespace noadime {
namespace core {

/// 候选层（5.1）：tier 是排序第一关键字，词频不能跨越层级。
enum class Tier : u8 {
  Exact = 0,
  Fuzzy = 1,
  Typo = 2,
};

/// 候选来源：**只作 effWeight 完全相等时的次序键**（Phrase > FullPinyin > Shuangpin）。
enum class Origin : u8 {
  Phrase = 0,
  FullPinyin = 1,
  Shuangpin = 2,
};

/// 单个候选（13.2）。
///
/// `text` 指向词典 mmap 或短语表，生命周期与产生它的快照绑定。
struct Candidate {
  const char* text = nullptr;
  u32 textLen = 0;
  u64 textHash = 0;    ///< FNV1a64，跨源去重与用户词频比对
  i64 effWeight = 0;   ///< 词库权重 + 用户增量（饱和到 int64）
  Tier tier = Tier::Exact;
  Origin origin = Origin::FullPinyin;
  u32 wordId = kInvalidId;  ///< 0xFFFFFFFF 表示短语 / 用户词频注入
  bool isPhrase = false;
  /// 追加字段（向后兼容的扩展）：产生该候选的查询键哈希（全拼字母串）。
  /// 上屏时用它做用户词频 bump，保证与查询侧使用同一个键。
  u64 codeHash = 0;
};

/// 候选列表（定长，无堆分配，45 条 = 5 页 × 9）。
struct CandidateList {
  static constexpr int kMax = kMaxCandidates;

  Candidate items[kMax];
  int count = 0;
  int totalPages = 0;

  void Clear() noexcept;
  void Add(const Candidate& candidate) noexcept;
  [[nodiscard]] bool Empty() const noexcept { return count == 0; }
  /// 稳定排序 `(tier, -effWeight, origin, textHash)` 后截断到 kMax 并计算页数。
  void RankAndTruncate() noexcept;
};

[[nodiscard]] const char* TierName(Tier tier) noexcept;

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_CANDIDATE_H_
