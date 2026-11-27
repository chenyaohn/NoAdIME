// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_DICTC_IMPORTCOMMAND_H_
#define NOADIME_TOOLS_DICTC_IMPORTCOMMAND_H_

#include <string>

#include "common/ErrorCode.h"

namespace noadime {
namespace tools {

/// `noadime-dict import <file> [--yes]`（6.3 / T02-S5）。
///
/// 流水线：预检 → 解析 → 校验 → 与既有 user.dict 去重合并 → 编译 → 预览 → 二次确认
/// → 自检 → 原子替换 → 通知重载。**整批拒绝**：任一非法条目都不写入（E-01/E-02）。
class ImportCommand {
 public:
  /// 返回进程退出码（见 `ErrorCode` 的整数映射）。
  [[nodiscard]] static int Run(const std::wstring& inputPath, bool assumeYes) noexcept;
};

}  // namespace tools
}  // namespace noadime

#endif  // NOADIME_TOOLS_DICTC_IMPORTCOMMAND_H_
