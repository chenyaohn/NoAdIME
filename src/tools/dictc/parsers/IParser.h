// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_DICTC_PARSERS_IPARSER_H_
#define NOADIME_TOOLS_DICTC_PARSERS_IPARSER_H_

#include <memory>
#include <string>
#include <vector>

#include "common/Constants.h"
#include "common/ErrorCode.h"
#include "common/Types.h"
#include "core/dict/DictValidator.h"
#include "core/pinyin/SchemeTables.h"

namespace noadime {
namespace tools {

/// 解析上下文（6.1）。流式读取由调用方完成，解析器只处理内存视图。
struct ParseContext {
  StringView content;
  const core::SchemeTables* scheme = nullptr;
  /// 条目上限（Q-6：超过即整批拒绝，不分块导入）。
  u32 maxEntries = kImportMaxEntries;
};

/// 解析产物（6.1）。
struct ParseOutcome {
  ErrorCode code = ErrorCode::Ok;
  std::vector<core::RawEntry> entries;
  std::vector<core::ParseError> errors;
  bool truncatedByLimit = false;
  u32 skippedLines = 0;
  /// 只有词、没有拼音编码的行数（上游 rime-ice 的"叠字/号码"段落有这类行）。
  /// 这类词无法被输入法索引，只能跳过；**必须计数并打印**，不许静默丢弃。
  u32 wordOnlyLines = 0;

  [[nodiscard]] bool Ok() const noexcept { return code == ErrorCode::Ok; }
};

/// 词典解析器接口（F-21 / P2-01 扩展点）。
///
/// **本版本只有两个内置实现**（纯文本、Rime YAML）；`.scel` 显式拒绝。
/// 新增格式只需实现本接口并 `ParserRegistry::Register`，不改导入流水线。
class IDictParser {
 public:
  virtual ~IDictParser() = default;

  [[nodiscard]] virtual const char* Name() const noexcept = 0;

  /// 扩展名 + 头部嗅探（6.1）。
  [[nodiscard]] virtual bool CanHandle(const std::wstring& path,
                                       StringView head) const noexcept = 0;

  [[nodiscard]] virtual ParseOutcome Parse(const ParseContext& context) const = 0;
};

// ---------------------------------------------------------------------------
// 共用的逐行切分工具（两个内置解析器共用，避免第二份实现）
// ---------------------------------------------------------------------------

/// 字段分隔符模式。
///
/// **契约（ARCHITECTURE 4.7）**：Rime 词典的字段边界是 **TAB**，不是空白；
/// 拼音列内部的空格表示音节边界，必须留在字段内。
/// 因此无论哪种模式，**一行里只要出现 `\t`，本行就只用 `\t` 当分隔符**，
/// 绝不把空格与 TAB 混用作分隔符（混用会把 `a a` 切成两个字段，权重列被顶掉）。
enum class FieldSeparator {
  /// 只认 `\t`；本行没有 TAB 就报错（Rime 词典用这个）。
  kTabOnly,
  /// 本行有 TAB → 等价 `kTabOnly`；没有 TAB → 回退空白分隔 + 权重右置启发（纯文本导入用这个）。
  kTabOrWhitespace,
};

/// 是否为空白分隔符（半角空格 / 制表 / 全角空格 U+3000 的 UTF-8 三字节）。
[[nodiscard]] bool IsFieldSeparatorAt(StringView line, std::size_t index,
                                      std::size_t* advance) noexcept;

/// 把一行按 `词 拼音 权重` 切成最多 `maxFields` 个字段。返回字段数（0 表示空行/注释）。
///
/// `#` 与 `//` 开头的行视为注释。切分规则见 `FieldSeparator` 的契约说明；
/// `maxFields` 到顶后若仍有非空白、非注释内容 → 返回 -1 并在 `error` 里写清剩余片段
/// （**不许静默丢弃**：静默丢弃会让权重列消失却零告警）。
[[nodiscard]] int SplitEntryLine(StringView line, FieldSeparator mode, StringView* fields,
                                 int maxFields, u32 lineNumber,
                                 core::ParseError* error) noexcept;

/// 十进制权重（纯数字，0 … kMaxWeight）。非法返回 false 并填 `error`。
[[nodiscard]] bool ParseWeight(StringView text, u32 lineNumber, u32* weight,
                               core::ParseError* error) noexcept;

}  // namespace tools
}  // namespace noadime

#endif  // NOADIME_TOOLS_DICTC_PARSERS_IPARSER_H_
