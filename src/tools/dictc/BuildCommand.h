// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_DICTC_BUILDCOMMAND_H_
#define NOADIME_TOOLS_DICTC_BUILDCOMMAND_H_

#include <string>

namespace noadime {
namespace tools {

/// `noadime-dict build`（4.1 / 11.3 / T02-S6）。
///
/// 职责：把 `data/dict/sources.txt` 列出的三源（rime-ice `base` / `8105` / `others`）
/// 合并成 `main.dict`，同时把 `data/scheme/*.txt` 编译成 `scheme.bin`。
///
/// 体积口径（A2）：`--no-trim` 为**默认行为**且不裁任何条目；体积只作为 W 级诊断输出，
/// 超 `kDictTargetBytes` 不判失败，而是写进 `BUILD-NOTES.txt` 的豁免段。
class BuildCommand {
 public:
  struct Options {
    std::wstring schemeDir;   ///< `data/scheme`
    std::wstring sourcesFile; ///< `data/dict/sources.txt`
    std::wstring outDir;      ///< `build/dict`
    bool noTrim = true;       ///< A2：默认不裁
  };

  /// 返回进程退出码。
  [[nodiscard]] static int Run(const Options& options) noexcept;
};

}  // namespace tools
}  // namespace noadime

#endif  // NOADIME_TOOLS_DICTC_BUILDCOMMAND_H_
