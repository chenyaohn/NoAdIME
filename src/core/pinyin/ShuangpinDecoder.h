// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_SHUANGPINDECODER_H_
#define NOADIME_CORE_SHUANGPINDECODER_H_

#include <string>

#include "common/Types.h"
#include "core/pinyin/SchemeTables.h"

namespace noadime {
namespace core {

enum class DecodeStatus {
  Ok = 0,          ///< 全部键对都能构成合法音节
  Pending = 1,     ///< 末键未配对（奇数长度），需要补全枚举
  NotShuangpin = 2,  ///< 存在非法键对：整路作废（该路贡献 0 个键，不报错）
  Empty = 3,
};

/// 双拼解码结果。
struct DecodeResult {
  DecodeStatus status = DecodeStatus::Empty;
  std::string letters;   ///< 已解码出的全拼字母串（不含 pendingKey）
  char pendingKey = '\0';  ///< status == Pending 时的末键
  int syllableCount = 0;
};

/// 双拼按键串 → 全拼字母串（ARCHITECTURE 4.6 / 5.4 / 13.2）。
///
/// 硬约束（A1）：键位只从 `SchemeTables`（即 scheme.bin）读取，
/// 本类不含任何键位字面量。解码产物只含 `a-z`（`;` 被消费）。
class ShuangpinDecoder {
 public:
  explicit ShuangpinDecoder(const SchemeTables& scheme) noexcept : m_scheme(scheme) {}

  [[nodiscard]] DecodeResult Decode(StringView keys) const noexcept;

  /// 末键补全枚举：把 pendingKey 与表内每个合法第二键组合，产出完整字母串。
  /// 返回写入 `out` 的条数（≤ 合法键数，通常 27）。
  [[nodiscard]] int CompletePending(const DecodeResult& result, std::string* out,
                                    int maxOut) const noexcept;

 private:
  const SchemeTables& m_scheme;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_SHUANGPINDECODER_H_
