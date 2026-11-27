// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_DICTC_PARSERS_RIMEYAMLPARSER_H_
#define NOADIME_TOOLS_DICTC_PARSERS_RIMEYAMLPARSER_H_

#include "tools/dictc/parsers/IParser.h"

namespace noadime {
namespace tools {

/// Rime 词典 YAML 解析（6.2）。
///
/// 只取文档结束标记 `...` **之后**的词条区（`词<TAB>拼音<TAB>权重`），
/// 头部元信息（`name` / `version` / `columns` / `import_tables`）一律忽略：
/// 本版本不解析 YAML 结构（零第三方依赖，N-23），只做"定位 + 逐行切分"。
class RimeYamlParser final : public IDictParser {
 public:
  [[nodiscard]] const char* Name() const noexcept override { return "rime-yaml"; }

  [[nodiscard]] bool CanHandle(const std::wstring& path, StringView head) const noexcept override;

  [[nodiscard]] ParseOutcome Parse(const ParseContext& context) const override;
};

}  // namespace tools
}  // namespace noadime

#endif  // NOADIME_TOOLS_DICTC_PARSERS_RIMEYAMLPARSER_H_
