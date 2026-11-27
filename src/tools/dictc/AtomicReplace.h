// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_DICTC_ATOMICREPLACE_H_
#define NOADIME_TOOLS_DICTC_ATOMICREPLACE_H_

#include <string>

#include "common/ErrorCode.h"
#include "common/Types.h"

namespace noadime {
namespace tools {

/// 导入的事务提交（6.3 第 [5]~[7] 步 / E-03）。
///
/// 顺序：写临时文件 → 用 `DictFile` 自检（头 CRC + 尾 CRC + 抽样回读）→
/// 同卷 `MoveFileEx(REPLACE_EXISTING)` 原子替换 → 通知已运行的 TSF 重载。
/// 任何一步失败都删除临时文件，**目标文件保持原样**（不留半成品）。
class AtomicReplace {
 public:
  /// 提交 `bytes` 到 `targetPath`。`tempDir` 为空时用目标文件所在目录。
  [[nodiscard]] static ErrorCode Commit(const std::wstring& targetPath, ByteSpan bytes,
                                        const std::wstring& tempDir) noexcept;

  /// 通知正在运行的输入法重载（命名事件 `Global\NoAdIME.Reload`，失败回退 `Local\`）。
  static void NotifyReload() noexcept;
};

}  // namespace tools
}  // namespace noadime

#endif  // NOADIME_TOOLS_DICTC_ATOMICREPLACE_H_
