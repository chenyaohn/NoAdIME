// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TOOLS_REGHELPER_REGISTRAR_H_
#define NOADIME_TOOLS_REGHELPER_REGISTRAR_H_

#include <string>

#include "common/ErrorCode.h"

namespace noadime {
namespace reghelper {

/// TIP 注册/注销/校验（2.6 / T05-S2）。
///
/// 三重约束：
///  1. **本位宽视图**：x86 进程写 32 位视图（`Classes` 被 WOW64 重定向）；
///     `CTF\TIP` 子树对 `KEY_WOW64_32KEY|KEY_WOW64_64KEY` **两侧都写**，保证
///     32/64 位宿主都能加载。
///  2. **完整 Profile**：由原生位宽助手调用 TSF Category/Profile API，并写入
///     当前用户 `InputMethodTips`，而不只是写 HKLM 后广播刷新。
///  3. **幂等**：逐项"先比较后写"，重复注册不累积差异。
///  4. **失败即回滚**：删除 TSF Profile、类别与注册表子树，返回 20~23 错误码。
class Registrar {
 public:
  /// 写入注册项。`installDir` 为 DLL 所在目录（绝对路径）。
  [[nodiscard]] static ErrorCode Register(const std::wstring& installDir) noexcept;

  /// 删除本 TIP 的当前用户 Profile、TSF 类别及全部注册项（两视图 + 两子树）。
  [[nodiscard]] static ErrorCode Unregister() noexcept;

  /// 校验：关键值存在、DLL 可加载、词库非空，且 Profile 已进入当前用户输入法集合。
  [[nodiscard]] static ErrorCode Verify(const std::wstring& installDir) noexcept;
};

}  // namespace reghelper
}  // namespace noadime

#endif  // NOADIME_TOOLS_REGHELPER_REGISTRAR_H_
