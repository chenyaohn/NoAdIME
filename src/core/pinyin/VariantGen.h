// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_VARIANTGEN_H_
#define NOADIME_CORE_VARIANTGEN_H_

#include <string>

#include "common/Constants.h"
#include "common/Types.h"
#include "core/pinyin/SchemeTables.h"
#include "core/pinyin/Segmenter.h"

namespace noadime {
namespace core {

/// 纠错变体生成（ARCHITECTURE 5.2 / 5.3）。
///
/// 只生成**键**（全拼字母串），命中后由 QueryService 归入 Tier 1 / Tier 2。
/// 三重误纠控制：总变体硬上限 / 长度差 ≤ 1 / 必须可被音节表完全分段。
class VariantGen {
 public:
  explicit VariantGen(const SchemeTables& scheme) noexcept : m_scheme(scheme) {}

  /// 模糊音变体（≤ kMaxFuzzyVariants 个键，不含原始键）。
  [[nodiscard]] int FuzzyVariants(const SegResult& segmentation, std::string* out,
                                  int maxOut) const noexcept;

  /// 错拼变体（≤ kMaxTypoVariants 个键）：相邻颠倒 / 漏字母 / 多字母。
  [[nodiscard]] int TypoVariants(StringView letters, std::string* out, int maxOut) const noexcept;

 private:
  [[nodiscard]] bool Accept(const std::string& candidate, int originalLength,
                            std::string* out, int written, int maxOut) const noexcept;

  const SchemeTables& m_scheme;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_VARIANTGEN_H_
