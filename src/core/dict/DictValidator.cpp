// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/dict/DictValidator.h"

#include "common/Constants.h"
#include "common/Utf.h"

namespace noadime {
namespace core {

bool DictValidator::NormalizePinyin(StringView raw, std::string& out) noexcept {
  out.clear();
  out.reserve(raw.size());
  for (std::size_t i = 0; i < raw.size(); ++i) {
    char ch = raw[i];
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
    if (ch == ' ' || ch == '\t' || ch == '\'') {
      continue;  // 分隔符：等价音节边界，全部剥离
    }
    if (ch >= '0' && ch <= '5') {
      // 声调数字：只允许出现在音节末尾，且必须在剥离后仍保持合法
      const bool nextIsSeparator = (i + 1 >= raw.size()) || raw[i + 1] == ' ' ||
                                   raw[i + 1] == '\t' || raw[i + 1] == '\'';
      if (!nextIsSeparator) {
        out.clear();
        return false;
      }
      continue;
    }
    if (ch < 'a' || ch > 'z') {
      out.clear();
      return false;
    }
    out.push_back(ch);
  }
  return !out.empty();
}

bool DictValidator::IsValidWord(StringView word) noexcept {
  if (word.empty() || word.size() > static_cast<std::size_t>(kMaxWordBytes)) {
    return false;
  }
  for (const char ch : word) {
    const auto byte = static_cast<u8>(ch);
    if (byte < 0x20u || byte == 0x7Fu) {
      return false;  // 控制字符（含 TAB/CR/LF）
    }
  }
  return Utf8Validate(word).ok;
}

ErrorCode DictValidator::Validate(const RawEntry& entry, ParseError* error) noexcept {
  const auto fail = [error](ErrorCode code, u32 line, const char* detail) noexcept {
    if (error != nullptr) {
      error->code = code;
      error->line = line;
      error->detail = detail;
    }
    return code;
  };

  // ① 编码层
  if (!IsValidWord(entry.word)) {
    return fail(ErrorCode::BadEncoding, entry.sourceLine, "invalid word text");
  }
  // ② 格式层：拼音字符集
  if (entry.pinyin.empty()) {
    return fail(ErrorCode::BadPinyin, entry.sourceLine, "empty pinyin");
  }
  if (entry.pinyin.size() > static_cast<std::size_t>(kMaxPinyinKeyLen)) {
    return fail(ErrorCode::BadPinyin, entry.sourceLine, "pinyin too long");
  }
  for (const char ch : entry.pinyin) {
    if (ch < 'a' || ch > 'z') {
      return fail(ErrorCode::BadPinyin, entry.sourceLine, "pinyin must be a-z");
    }
  }
  // ③ 拼音层：必须能被音节表完全分段
  if (m_scheme != nullptr && m_scheme->IsValid() && !m_scheme->Segmentable(entry.pinyin)) {
    return fail(ErrorCode::BadPinyin, entry.sourceLine, "pinyin not segmentable");
  }
  // ④ 权重层
  if (entry.weight > kMaxWeight) {
    return fail(ErrorCode::BadWeight, entry.sourceLine, "weight out of range");
  }
  return ErrorCode::Ok;
}

ErrorCode DictValidator::ValidateBatch(const std::vector<RawEntry>& entries,
                                       ParseError* firstError) noexcept {
  Reset();
  for (const RawEntry& entry : entries) {
    ParseError error;
    const ErrorCode code = Validate(entry, &error);
    if (code != ErrorCode::Ok) {
      m_firstError = error;
      if (firstError != nullptr) {
        *firstError = error;
      }
      return code;
    }
  }
  if (firstError != nullptr) {
    *firstError = ParseError{};
  }
  return ErrorCode::Ok;
}

}  // namespace core
}  // namespace noadime
