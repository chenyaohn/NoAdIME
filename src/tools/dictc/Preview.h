// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_DICTC_PREVIEW_H_
#define NOADIME_TOOLS_DICTC_PREVIEW_H_

#include <cstdio>
#include <string>

#include "common/ErrorCode.h"
#include "common/Types.h"

namespace noadime {
namespace tools {

/// 导入统计与预览（P1-01：四类计数 + 首条错误 + 二次确认）。
struct ImportStats {
  u32 parsedEntries = 0;      ///< 解析出的条目
  u32 acceptedEntries = 0;    ///< 通过校验的条目
  u32 newEntries = 0;         ///< 相对既有 user.dict 的新增
  u32 updatedEntries = 0;     ///< 权重被抬高的既有条目
  u32 skippedDuplicates = 0;  ///< 完全重复（词 + 编码 + 权重不变）
  u32 rejectedEntries = 0;    ///< 被校验拒绝的条目（整批拒绝时 = 全部）
  u32 totalAfterMerge = 0;    ///< 合并后的词条总数
  u32 firstErrorLine = 0;
  ErrorCode firstErrorCode = ErrorCode::Ok;
  std::string firstErrorDetail;
};

/// 预览打印与确认交互。
class Preview {
 public:
  /// 打印四类计数 + 首条错误（`out` 为控制台或重定向文件）。
  static void Print(const ImportStats& stats, std::FILE* out) noexcept;

  /// 二次确认。`assumeYes` 为 true（`--yes`）时直接通过并打印跳过提示。
  /// 非交互输入（EOF）视为取消，避免脚本环境下静默写入。
  [[nodiscard]] static bool Confirm(bool assumeYes) noexcept;
};

}  // namespace tools
}  // namespace noadime

#endif  // NOADIME_TOOLS_DICTC_PREVIEW_H_
