// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_DICTC_PARSERS_PARSERREGISTRY_H_
#define NOADIME_TOOLS_DICTC_PARSERS_PARSERREGISTRY_H_

#include <memory>
#include <string>
#include <vector>

#include "common/ErrorCode.h"
#include "tools/dictc/parsers/IParser.h"

namespace noadime {
namespace tools {

/// 解析器注册表（6.1 / P2-01）。
///
/// 扩展点：新增格式 = 实现 `IDictParser` + `Register`，导入流水线不动。
/// `.scel` **显式拒绝**（返回 `UnsupportedFormat` 并提示"暂不支持"），
/// 不做"猜格式"，避免把二进制当文本读成乱码词条。
class ParserRegistry {
 public:
  [[nodiscard]] static ParserRegistry& Instance() noexcept;

  void Register(std::unique_ptr<IDictParser> parser);

  /// 按扩展名 + 头部嗅探选择解析器。
  ///
  /// 返回 nullptr 时 `reason` 给出原因：
  ///  - `.scel` → `UnsupportedFormat`
  ///  - 其他未知扩展 → `UnsupportedFormat`
  [[nodiscard]] const IDictParser* Pick(const std::wstring& path, StringView head,
                                        ErrorCode* reason) const noexcept;

  [[nodiscard]] std::size_t Count() const noexcept { return m_parsers.size(); }

 private:
  ParserRegistry() noexcept;
  std::vector<std::unique_ptr<IDictParser>> m_parsers;
};

}  // namespace tools
}  // namespace noadime

#endif  // NOADIME_TOOLS_DICTC_PARSERS_PARSERREGISTRY_H_
