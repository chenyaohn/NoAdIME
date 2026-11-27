// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_DICTC_PARSERS_PLAINTEXTPARSER_H_
#define NOADIME_TOOLS_DICTC_PARSERS_PLAINTEXTPARSER_H_

#include "tools/dictc/parsers/IParser.h"

namespace noadime {
namespace tools {

/// 纯文本词典解析（6.2）：`词 拼音 权重`，分隔符为空格 / 制表 / 全角空格。
///
/// 规则：
///  - `#` 与 `//` 开头为注释，空行跳过；
///  - 权重可省略（默认 1），省略时按 2 列解析；
///  - 容忍 UTF-8 BOM。
class PlainTextParser final : public IDictParser {
 public:
  [[nodiscard]] const char* Name() const noexcept override { return "plain-text"; }

  [[nodiscard]] bool CanHandle(const std::wstring& path, StringView head) const noexcept override;

  [[nodiscard]] ParseOutcome Parse(const ParseContext& context) const override;
};

}  // namespace tools
}  // namespace noadime

#endif  // NOADIME_TOOLS_DICTC_PARSERS_PLAINTEXTPARSER_H_
