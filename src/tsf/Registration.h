// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_REGISTRATION_H_
#define NOADIME_TSF_REGISTRATION_H_

#include <windows.h>

namespace noadime {
namespace tsf {

/// 开发用注册入口（12.4）。
///
/// 正式安装**不**调用 `regsvr32`（D7 / 2.6）：注册由 `noadime-reg-*.exe` 完成，
/// NSIS 调用它。这里的 `DllRegisterServer` 只是把同一件事转调给同源的
/// `noadime-reg-<arch>.exe`，保证"写注册表"只有一份实现（避免两套逻辑漂移）。
HRESULT RegisterViaHelper(bool unregister) noexcept;

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_REGISTRATION_H_
