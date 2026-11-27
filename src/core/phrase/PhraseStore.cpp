// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/phrase/PhraseStore.h"

#include <algorithm>

#include "common/Constants.h"
#include "common/FileUtil.h"
#include "common/Log.h"
#include "common/Utf.h"

namespace noadime {
namespace core {
namespace {

// 首次安装时写入的空模板（UTF-8；文件本身是注释，不产生任何短语）。
constexpr char kTemplateText[] =
    "# NoAdIME 自定义短语\n"
    "# 每行：短语<TAB>编码<TAB>权重\n"
    "# 编码为全拼字母（a-z），可用 ' 分隔音节\n"
    "# 修改本文件后无需重启即可生效（热重载）\n";

bool IsBlankOrComment(StringView line) noexcept {
  std::size_t begin = 0;
  while (begin < line.size() && (line[begin] == ' ' || line[begin] == '\t')) {
    ++begin;
  }
  if (begin >= line.size()) {
    return true;
  }
  if (line[begin] == '#') {
    return true;
  }
  return line.size() >= begin + 2 && line[begin] == '/' && line[begin + 1] == '/';
}

bool IsValidCode(StringView code) noexcept {
  if (code.empty()) {
    return false;
  }
  for (const char ch : code) {
    const bool ok = (ch >= 'a' && ch <= 'z') || ch == '\'';
    if (!ok) {
      return false;
    }
  }
  return true;
}

bool ParseWeight(StringView text, u32& out) noexcept {
  if (text.empty()) {
    return false;
  }
  u64 value = 0;
  for (const char ch : text) {
    if (ch < '0' || ch > '9') {
      return false;
    }
    value = value * 10u + static_cast<u64>(ch - '0');
    if (value > kMaxWeight) {
      return false;
    }
  }
  out = static_cast<u32>(value);
  return true;
}

}  // namespace

PhraseSpan PhraseTable::Lookup(StringView code) const noexcept {
  if (code.empty()) {
    return PhraseSpan{};
  }
  const auto found = m_byCode.find(std::string(code));
  if (found == m_byCode.end() || found->second.empty()) {
    return PhraseSpan{};
  }
  PhraseSpan span{};
  span.data = found->second.data();
  span.count = static_cast<u32>(found->second.size());
  return span;
}

PhraseLoadResult PhraseStore::Load(const std::wstring& path) noexcept {
  PhraseLoadResult result;
  if (!FileExists(path)) {
    result.code = ErrorCode::FileNotFound;
    result.detail = "phrase file not found";
    return result;
  }
  std::string bytes;
  if (!ReadFileAtMost(path, 4ull * 1024ull * 1024ull, bytes, nullptr)) {
    result.code = ErrorCode::FileNotFound;
    result.detail = "cannot read phrase file";
    return result;
  }
  const StringView text = StripUtf8Bom(StringView(bytes.data(), bytes.size()));
  const Utf8Check check = Utf8Validate(text);
  if (!check.ok) {
    result.code = ErrorCode::BadEncoding;
    result.detail = "invalid UTF-8";
    return result;
  }

  auto table = std::make_shared<PhraseTable>();
  // 同一 (短语, 编码) 重复出现时 last-wins（7.1 第 5 条），用 map 记录位置。
  std::unordered_map<std::string, std::size_t> index;

  u32 lineNumber = 0;
  std::size_t position = 0;
  while (position <= text.size()) {
    const std::size_t end = text.find('\n', position);
    const StringView raw =
        end == StringView::npos ? text.substr(position) : text.substr(position, end - position);
    position = (end == StringView::npos) ? text.size() + 1 : end + 1;
    ++lineNumber;

    StringView line = raw;
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    if (IsBlankOrComment(line)) {
      continue;
    }

    // 严格 TAB 分隔（连续多个 TAB 视为一个分隔符）
    std::vector<StringView> columns;
    std::size_t cursor = 0;
    while (cursor <= line.size()) {
      const std::size_t tab = line.find('\t', cursor);
      if (tab == StringView::npos) {
        columns.push_back(line.substr(cursor));
        break;
      }
      if (tab > cursor) {
        columns.push_back(line.substr(cursor, tab - cursor));
      }
      cursor = tab + 1;
    }
    if (columns.size() != 3) {
      result.code = ErrorCode::BadEncoding;
      result.line = lineNumber;
      result.detail = "expected 3 TAB separated columns";
      return result;
    }
    if (!IsValidCode(columns[1])) {
      result.code = ErrorCode::BadPinyin;
      result.line = lineNumber;
      result.detail = "code must be a-z or apostrophe";
      return result;
    }
    u32 weight = 0;
    if (!ParseWeight(columns[2], weight)) {
      result.code = ErrorCode::BadWeight;
      result.line = lineNumber;
      result.detail = "weight out of range";
      return result;
    }
    if (columns[0].empty()) {
      result.code = ErrorCode::BadEncoding;
      result.line = lineNumber;
      result.detail = "empty phrase text";
      return result;
    }

    PhraseItem item;
    item.text.assign(columns[0].data(), columns[0].size());
    item.weight = weight;
    const std::string code(columns[1]);
    const std::string key = code + '\n' + item.text;
    const auto existing = index.find(key);
    if (existing != index.end()) {
      auto& bucket = table->m_byCode[code];
      if (existing->second < bucket.size()) {
        bucket[existing->second] = item;  // last-wins
      }
      continue;
    }
    auto& bucket = table->m_byCode[code];
    index.emplace(key, bucket.size());
    bucket.push_back(item);
    ++table->m_count;
    if (table->m_count > static_cast<u32>(kMaxPhraseEntries)) {
      result.code = ErrorCode::TooManyEntries;
      result.line = lineNumber;
      result.detail = "phrase count exceeds limit";
      return result;
    }
  }

  // 每个编码块按权重降序（稳定），保证候选次序可复现。
  for (auto& [code, bucket] : table->m_byCode) {
    std::stable_sort(bucket.begin(), bucket.end(),
                     [](const PhraseItem& left, const PhraseItem& right) noexcept {
                       return left.weight > right.weight;
                     });
  }

  result.code = ErrorCode::Ok;
  result.table = std::move(table);
  return result;
}

bool PhraseStore::WriteTemplate(const std::wstring& path) noexcept {
  if (FileExists(path)) {
    return true;
  }
  (void)EnsureDirectory(ParentDirectory(path));
  const ByteSpan bytes(reinterpret_cast<const u8*>(kTemplateText),
                       sizeof(kTemplateText) - 1);
  return WriteFileAll(path, bytes);
}

}  // namespace core
}  // namespace noadime
