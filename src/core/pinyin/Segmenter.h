// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_SEGMENTER_H_
#define NOADIME_CORE_SEGMENTER_H_

#include "common/Constants.h"
#include "common/Types.h"
#include "core/pinyin/SchemeTables.h"

namespace noadime {
namespace core {

/// 一次分段结果（最多 kMaxSegSyllables 个音节）。
struct SegResult {
  u16 syllIds[kMaxSegSyllables] = {};
  int count = 0;
  int consumed = 0;    // 已消费的字母数
  bool complete = false;  // 整个字母串被完全分段
};

/// 最大匹配分段器（ARCHITECTURE 4.3 / 13.2）。
///
/// 分段只用于：① 模糊变体生成；② 末音节部分输入的补全枚举。
/// 词典主索引是"无分隔符全拼字母串"，因此 `xian = xi+an / xian` 的分段歧义
/// 自动消解（D4）。
class Segmenter {
 public:
  explicit Segmenter(const SchemeTables& scheme) noexcept : m_scheme(scheme) {}

  /// 贪心最大匹配：从头尽可能取长音节。
  [[nodiscard]] SegResult Segment(StringView letters) const noexcept;

  /// 枚举最多 `maxOut` 种完整分段（DFS，节点数受限，避免病态输入爆炸）。
  [[nodiscard]] int SegmentAlternatives(StringView letters, SegResult* out,
                                        int maxOut) const noexcept;

  /// 拆成"已完全分段的头部 + 未完成的末音节残片"（末音节补全用）。
  struct PrefixPart {
    StringView complete;    // 已完整分段的字母（可能为空）
    StringView partialLast;  // 未完成的末音节残片（可能为空）
    bool ok = false;        // 输入非空且至少消费了 1 个字母
  };

  [[nodiscard]] PrefixPart SplitCompletePrefix(StringView letters) const noexcept;

 private:
  const SchemeTables& m_scheme;
};

/// 去掉拼音中的隔音符 `'`（词典键只含 a-z）。
inline void StripApostrophes(StringView input, std::string& out) noexcept {
  out.clear();
  out.reserve(input.size());
  for (const char ch : input) {
    if (ch != '\'') {
      out.push_back(ch);
    }
  }
}

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_SEGMENTER_H_
