// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_SCHEMETABLES_H_
#define NOADIME_CORE_SCHEMETABLES_H_

#include <span>
#include <string>

#include "common/Constants.h"
#include "common/MappedFile.h"
#include "common/Types.h"
#include "core/dict/DictFormat.h"

namespace noadime {
namespace core {

/// `scheme.bin` 只读访问（ARCHITECTURE 13.3）。
///
/// 提供：音节表 / 音节哈希 / 音节拆解 / 模糊映射 / 前缀索引 / 双拼 32×32 表。
/// **代码中不含任何键位字面量**（A1）：所有键位映射只从本文件读取。
class SchemeTables {
 public:
  SchemeTables() noexcept = default;

  [[nodiscard]] bool Open(const std::wstring& path) noexcept;
  void Close() noexcept;
  [[nodiscard]] bool IsValid() const noexcept { return m_valid; }
  [[nodiscard]] const std::wstring& Path() const noexcept { return m_map.path(); }

  // --- 音节 ---

  [[nodiscard]] u16 SyllableCount() const noexcept { return m_syllableCount; }
  /// syllId ∈ [1, SyllableCount()]；越界返回空视图。
  [[nodiscard]] StringView Syllable(u16 syllId) const noexcept;
  /// 字母串 → syllId（0 = 不存在）。
  [[nodiscard]] u16 FindSyllable(StringView letters) const noexcept;
  /// 按首字母的音节列表（前缀索引，错拼变体生成用）。
  [[nodiscard]] std::span<const u16> SyllableByPrefix(char first) const noexcept;
  /// 音节拆解（initial / final）；ID 越界返回 false。
  [[nodiscard]] bool SplitSyllable(u16 syllId, StringView& initial, StringView& final) const noexcept;
  /// 可被音节表完全分段的字母串（导入校验、错拼变体过滤用）。
  [[nodiscard]] bool Segmentable(StringView letters) const noexcept;
  [[nodiscard]] int MaxSyllableLength() const noexcept { return m_maxSyllableLength; }

  // --- 模糊音 ---

  /// 该音节按 7 组固定规则生成的备选音节（≤3，不含自身）。
  [[nodiscard]] std::span<const u16> FuzzyAlternatives(u16 syllId) const noexcept;

  // --- 双拼 ---

  [[nodiscard]] u16 DecodeShuangpin(char key1, char key2) const noexcept;
  [[nodiscard]] bool IsValidSyllable(char key1, char key2) const noexcept {
    return DecodeShuangpin(key1, key2) != 0;
  }
  /// **A6 分支 1 的 O(1) 判定**：`(key, ';')` 是否构成合法音节。
  ///
  /// 直接读 `ShuangpinTable` 的单个格（`DecodeShuangpin` 就是一次矩阵下标），
  /// **不拼串、不分配、不走解码器**（2.4 第 5 条 / 3.4 性能预算）。
  /// 典型结果：`m/n/j/b/p/q/x/y` → true（可接 `;` 成 `ing`）；`v`（`zh`）→ false。
  [[nodiscard]] bool ShuangpinFinalOk(char key) const noexcept {
    return DecodeShuangpin(key, kSemicolonInputKey) != 0;
  }

  [[nodiscard]] int ShuangpinKeyCount() const noexcept { return m_maxKeyIndex + 1; }
  [[nodiscard]] u8 ZeroInitialKey() const noexcept { return m_zeroInitialKey; }

  /// 键字符 → 表索引（a-z → 0..25，';' → 26，其余 → -1）。
  /// 注意：这只是**字符索引**，不是键位映射。
  [[nodiscard]] static int KeyIndex(char key) noexcept;
  [[nodiscard]] static char KeyFromIndex(int index) noexcept;

 private:
  struct Section {
    u32 off = 0;
    u32 bytes = 0;
    bool present = false;
  };

  [[nodiscard]] bool ParseSections() noexcept;
  void ComputeDerived() noexcept;

  MappedFile m_map;
  Section m_syllableList;
  Section m_syllableHash;
  Section m_syllableSplit;
  Section m_fuzzyMap;
  Section m_prefixIndex;
  Section m_shuangpinTable;
  Section m_shuangpinMeta;

  u16 m_syllableCount = 0;
  u32 m_hashSlots = 0;
  u16 m_fuzzyCount = 0;
  int m_maxSyllableLength = 0;
  int m_maxKeyIndex = 0;
  u8 m_zeroInitialKey = 0;
  bool m_valid = false;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_SCHEMETABLES_H_
