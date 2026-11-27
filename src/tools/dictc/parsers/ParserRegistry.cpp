// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tools/dictc/parsers/ParserRegistry.h"

#include <new>

#include "common/FileUtil.h"
#include "tools/dictc/parsers/PlainTextParser.h"
#include "tools/dictc/parsers/RimeYamlParser.h"

namespace noadime {
namespace tools {

ParserRegistry::ParserRegistry() noexcept {
  Register(std::make_unique<PlainTextParser>());
  Register(std::make_unique<RimeYamlParser>());
}

ParserRegistry& ParserRegistry::Instance() noexcept {
  static ParserRegistry registry;
  return registry;
}

void ParserRegistry::Register(std::unique_ptr<IDictParser> parser) {
  if (parser == nullptr) {
    return;
  }
  m_parsers.push_back(std::move(parser));
}

const IDictParser* ParserRegistry::Pick(const std::wstring& path, StringView head,
                                       ErrorCode* reason) const noexcept {
  if (reason != nullptr) {
    *reason = ErrorCode::Ok;
  }
  const std::wstring extension = LowerExtension(path);
  if (extension == L".scel") {
    // 刻意不支持：需要解析搜狗私有二进制格式，且涉及词库版权（F-21 范围）。
    if (reason != nullptr) {
      *reason = ErrorCode::UnsupportedFormat;
    }
    return nullptr;
  }
  for (const auto& parser : m_parsers) {
    if (parser != nullptr && parser->CanHandle(path, head)) {
      return parser.get();
    }
  }
  if (reason != nullptr) {
    *reason = ErrorCode::UnsupportedFormat;
  }
  return nullptr;
}

}  // namespace tools
}  // namespace noadime
