// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_ERRORCODE_H_
#define NOADIME_COMMON_ERRORCODE_H_

#include "common/Types.h"

namespace noadime {
namespace common {

/// 统一错误码（ARCHITECTURE 16.3）。1~23 为可见错误；30~34 为静默降级。
enum class ErrorCode : int {
  Ok = 0,
  Usage = 1,
  FileNotFound = 2,
  UnsupportedFormat = 3,
  ConfirmRequired = 4,
  FileTooLarge = 5,
  TooManyEntries = 6,
  BadEncoding = 7,
  BadPinyin = 8,
  BadWeight = 9,
  CompileFailed = 10,
  AtomicReplaceFailed = 11,
  PermissionDenied = 12,

  InstallBadPath = 20,
  InstallRegisterFailed = 21,
  InstallNoAdmin = 22,
  InstallFileOpFailed = 23,

  DictCorrupt = 30,
  PhraseCorrupt = 31,
  UserFreqCorrupt = 32,
  Oom = 33,
  CompositionFailed = 34,
};

/// 是否为"用户可见"错误（可打印/弹窗提示）。
[[nodiscard]] bool IsVisibleError(ErrorCode code) noexcept;

/// 是否为"静默降级"错误（只写日志）。
[[nodiscard]] bool IsSilentError(ErrorCode code) noexcept;

/// 错误码的英文静态描述（日志与 CLI 共用的唯一文案来源）。
[[nodiscard]] const wchar_t* ErrorCodeText(ErrorCode code) noexcept;

/// 错误码的 ASCII 名称（日志 `msg=` 字段使用，保证日志永远不含用户数据）。
[[nodiscard]] const char* ErrorCodeName(ErrorCode code) noexcept;

}  // namespace common

using common::ErrorCode;
using common::ErrorCodeName;
using common::ErrorCodeText;
using common::IsSilentError;
using common::IsVisibleError;

}  // namespace noadime

#endif  // NOADIME_COMMON_ERRORCODE_H_
