// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_DICTVALIDATOR_H_
#define NOADIME_CORE_DICTVALIDATOR_H_

#include <string>
#include <vector>

#include "common/ErrorCode.h"
#include "common/Types.h"
#include "core/pinyin/SchemeTables.h"

namespace noadime {
namespace core {

/// 解析产物（尚未校验）。来源行号 1-based，用于错误定位。
struct RawEntry {
  std::string word;      ///< UTF-8，已去首尾空白
  std::string pinyin;    ///< 已去声调数字、已折叠空格与隔音符（仅 a-z）
  u32 weight = 0;
  u32 sourceLine = 0;
};

/// 解析/校验错误定位。`detail` 只允许文件:行:静态原因（N-30）。
struct ParseError {
  u32 line = 0;
  u32 column = 0;
  ErrorCode code = ErrorCode::Ok;
  std::string detail;
};

/// 三层校验 + 定位（ARCHITECTURE 6.2）。
///
/// 任何一条非法 → **整批拒绝**，不部分写入（E-01/E-02）。
class DictValidator {
 public:
  DictValidator() noexcept = default;

  /// 设置音节表（必须在使用前设置；未设置时拼音层校验退化为"仅字符集 + 可分段"跳过）。
  void SetScheme(const SchemeTables* scheme) noexcept { m_scheme = scheme; }

  [[nodiscard]] ErrorCode Validate(const RawEntry& entry, ParseError* error) noexcept;

  /// 校验整批；遇到首个错误即停止并返回该错误码。
  [[nodiscard]] ErrorCode ValidateBatch(const std::vector<RawEntry>& entries,
                                        ParseError* firstError) noexcept;

  [[nodiscard]] const ParseError& FirstError() const noexcept { return m_firstError; }
  void Reset() noexcept { m_firstError = ParseError{}; }

  /// 拼音规范化：剥离 `0-5` 声调数字、空格与 `'`，其余必须为 a-z。
  [[nodiscard]] static bool NormalizePinyin(StringView raw, std::string& out) noexcept;

  /// 词条文本合法性：非空、合法 UTF-8、≤255 字节、不含控制字符。
  [[nodiscard]] static bool IsValidWord(StringView word) noexcept;

 private:
  const SchemeTables* m_scheme = nullptr;
  ParseError m_firstError;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_DICTVALIDATOR_H_
