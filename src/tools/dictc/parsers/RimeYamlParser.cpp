// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tools/dictc/parsers/RimeYamlParser.h"

#include "common/FileUtil.h"
#include "common/Utf.h"

namespace noadime {
namespace tools {

// 说明：列数改为**纯按字段数**判定（见 `Parse` 里的 `columnCount`）。
// 原先的 `DeclaresTwoColumnsOnly` 靠"这一行含 columns 且不含 weight"猜列数，
// 遇到 `columns:` 单独成行、列表项在下一行的常见写法就误判，已删除。

bool RimeYamlParser::CanHandle(const std::wstring& path, StringView head) const noexcept {
  const std::wstring extension = LowerExtension(path);
  if (extension == L".yaml" || extension == L".yml") {
    return true;
  }
  // 头部嗅探：Rime 词典一定有 `---` 与 `name:`。
  return head.find("---") != StringView::npos && head.find("name:") != StringView::npos;
}

ParseOutcome RimeYamlParser::Parse(const ParseContext& context) const {
  ParseOutcome outcome;
  const StringView content = StripUtf8Bom(context.content);

  const Utf8Check check = Utf8Validate(content);
  if (!check.ok) {
    core::ParseError error;
    error.code = ErrorCode::BadEncoding;
    error.detail = "invalid UTF-8 sequence";
    u32 line = 1;
    for (std::size_t i = 0; i < check.badOffset && i < content.size(); ++i) {
      if (content[i] == '\n') {
        ++line;
      }
    }
    error.line = line;
    outcome.errors.push_back(error);
    outcome.code = ErrorCode::BadEncoding;
    return outcome;
  }

  std::size_t position = 0;
  u32 lineNumber = 0;
  bool inEntries = false;

  while (position <= content.size()) {
    const std::size_t lineEnd = content.find('\n', position);
    const std::size_t end = (lineEnd == StringView::npos) ? content.size() : lineEnd;
    StringView line = content.substr(position, end - position);
    ++lineNumber;
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }

    if (!inEntries) {
      // 文档头结束：Rime 词典在 `...` 之后才是词条区。
      if (line == "..." || line == "...\r") {
        inEntries = true;
        position = (lineEnd == StringView::npos) ? content.size() + 1 : lineEnd + 1;
        continue;
      }
      position = (lineEnd == StringView::npos) ? content.size() + 1 : lineEnd + 1;
      continue;
    }

    StringView fields[3] = {};
    core::ParseError error;
    const int count = SplitEntryLine(line, FieldSeparator::kTabOnly, fields, 3, lineNumber, &error);
    if (count < 0) {
      outcome.errors.push_back(error);
      outcome.code = error.code;
      return outcome;
    }
    if (count == 0) {
      ++outcome.skippedLines;
    } else if (count == 1) {
      // 只有词、没有拼音编码（上游「叠字 / 号码」段落的常见形态）：无法索引，计数后跳过。
      ++outcome.wordOnlyLines;
    } else {
      // 权重列是**逐行可选**的：`others.dict.yaml` 里绝大多数行是两列，
      // 少数行（如 348 行的 `关卡<TAB>guan ka<TAB>1000`）带第三列权重。
      // 所以只能按本行字段数判定，不能按文件级列数或表头 `columns:` 猜。
      core::RawEntry entry;
      entry.word.assign(fields[0]);
      if (!core::DictValidator::NormalizePinyin(fields[1], entry.pinyin) || entry.pinyin.empty()) {
        core::ParseError pinyinError;
        pinyinError.line = lineNumber;
        pinyinError.code = ErrorCode::BadPinyin;
        pinyinError.detail = "pinyin must be a-z with optional tone digits";
        outcome.errors.push_back(pinyinError);
        outcome.code = ErrorCode::BadPinyin;
        return outcome;
      }
      entry.weight = 1;
      if (count >= 3) {
        u32 weight = 0;
        if (!ParseWeight(fields[2], lineNumber, &weight, &error)) {
          outcome.errors.push_back(error);
          outcome.code = error.code;
          return outcome;
        }
        entry.weight = weight;
      }
      entry.sourceLine = lineNumber;
      outcome.entries.push_back(std::move(entry));
      if (outcome.entries.size() > context.maxEntries) {
        outcome.truncatedByLimit = true;
        outcome.code = ErrorCode::TooManyEntries;
        return outcome;
      }
    }

    if (lineEnd == StringView::npos) {
      break;
    }
    position = lineEnd + 1;
  }

  if (!inEntries) {
    core::ParseError error;
    error.line = lineNumber;
    error.code = ErrorCode::UnsupportedFormat;
    error.detail = "missing '...' entry-section marker";
    outcome.errors.push_back(error);
    outcome.code = ErrorCode::UnsupportedFormat;
    return outcome;
  }
  return outcome;
}

}  // namespace tools
}  // namespace noadime
