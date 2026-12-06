// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_QUERYSERVICE_H_
#define NOADIME_CORE_QUERYSERVICE_H_

#include <string>
#include <unordered_map>
#include <vector>

#include "common/Settings.h"
#include "common/Types.h"
#include "core/query/Candidate.h"

namespace noadime {
namespace core {

class EngineHost;

/// 查询主流程（ARCHITECTURE 4.3 / D11）。
///
/// 默认双路解释：同一编码串同时按全拼与双拼解释，两路候选按 `effWeight`
/// 合并，`origin` 仅作同权重时的次序键。D24 设置可停用其中一路。
class QueryService {
 public:
  explicit QueryService(EngineHost& host) noexcept : m_host(host) {}

  /// 设置变更后由 TSF 线程调用；QueryService 不跨线程共享。
  void ApplySettings(const InputSettings& settings) noexcept;

  /// 契约方法：查询并返回排序截断后的候选列表。
  [[nodiscard]] CandidateList Query(StringView code) noexcept;

  /// 键生成（供单测断言双路解释与末音节补全）。
  struct KeyEntry {
    std::string letters;
    Origin origin = Origin::FullPinyin;
  };
  [[nodiscard]] int BuildKeysDual(StringView code, KeyEntry* out, int maxOut) noexcept;

  /// 上屏反馈（D5）：把选中的候选计入用户词频。
  ///
  /// 键用 `Candidate.codeHash`（= 产生该候选的整串字母），保证与查询侧一致；
  /// 短语与无 key 的候选不计数。
  void OnCandidateCommitted(const Candidate& candidate) noexcept;

 private:
  void PrunePool() noexcept;
  void RankPool() noexcept;
  void AddCandidate(const Candidate& candidate) noexcept;
  void LookupKeys(EngineHost& host, const KeyEntry* keys, int keyCount, Tier tier) noexcept;
  void MergeAndRank(CandidateList& out) noexcept;

  EngineHost& m_host;
  std::vector<Candidate> m_pool;
  std::unordered_map<u64, std::size_t> m_poolIndex;
  std::string m_normalized;
  std::string m_noApostrophe;
  InputSettings m_settings;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_QUERYSERVICE_H_
