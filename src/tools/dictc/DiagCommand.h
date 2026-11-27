// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_DICTC_DIAGCOMMAND_H_
#define NOADIME_TOOLS_DICTC_DIAGCOMMAND_H_

#include <string>

namespace noadime {
namespace tools {

/// `noadime-dict diag <dict>`（P1-02 同源诊断）。
///
/// 打印：头字段（版本/条目数/键数/来源标志/构建时间）、体积、抽样词条、
/// 以及"未能被音节表完全分段"的编码列表（导入时的同一个判定函数）。
class DiagCommand {
 public:
  /// 返回进程退出码。
  [[nodiscard]] static int Run(const std::wstring& dictPath,
                               const std::wstring& schemePath) noexcept;
};

}  // namespace tools
}  // namespace noadime

#endif  // NOADIME_TOOLS_DICTC_DIAGCOMMAND_H_
