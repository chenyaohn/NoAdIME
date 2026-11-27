// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_DICTCOMPILER_H_
#define NOADIME_CORE_DICTCOMPILER_H_

#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/ErrorCode.h"
#include "common/Types.h"
#include "core/dict/DictValidator.h"
#include "core/pinyin/SchemeCompiler.h"

namespace noadime {
namespace core {

/// 内存词条集合 → 紧凑二进制（构建期与导入共用，**唯一写入实现**）。
///
/// 不变量（4.2）：
///   - 词条池按首次出现顺序去重（同词多拼音共享同一 word_id）；
///   - posting 内按权重降序；
///   - 槽值 = posting 块的相对偏移，0 = 空槽，首块从 16 开始。
class DictCompiler {
 public:
  DictCompiler() noexcept = default;

  /// 加入一条已通过 `DictValidator` 校验的词条。
  void AddEntry(const RawEntry& entry) noexcept;

  /// 登记方案源（构建 scheme.bin 时使用；不参与 dict 写入）。
  [[nodiscard]] bool AddScheme(const SchemeSource& source) noexcept;

  void SetSourceFlags(u32 flags, StringView note) noexcept;
  void SetBuildTime(u32 unixSeconds) noexcept { m_buildTimeUnix = unixSeconds; }

  /// 写 `main.dict` / `user.dict`。无词条时返回 `CompileFailed`。
  [[nodiscard]] ErrorCode WriteFile(const std::wstring& path) noexcept;

  /// 写 `scheme.bin`（需先 `AddScheme`）。
  [[nodiscard]] ErrorCode WriteSchemeFile(const std::wstring& path) noexcept;

  [[nodiscard]] u32 EntryCount() const noexcept { return static_cast<u32>(m_words.size()); }
  [[nodiscard]] u32 PostingCount() const noexcept;
  [[nodiscard]] u32 KeyCount() const noexcept { return static_cast<u32>(m_postings.size()); }

  /// 把当前集合编码为字节流（导入自检与单测使用）。
  [[nodiscard]] ErrorCode Build(std::string& out) noexcept;

 private:
  struct WordRec {
    std::string text;
    u32 weight = 0;
  };

  std::vector<WordRec> m_words;
  std::unordered_map<std::string, u32> m_wordIds;
  std::map<std::string, std::vector<u32>> m_postings;  // 有序：构建可复现
  bool m_hasScheme = false;
  SchemeSource m_schemeSource;
  u32 m_sourceFlags = 0;
  char m_sourceNote[16] = {};
  u32 m_buildTimeUnix = 0;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_DICTCOMPILER_H_
