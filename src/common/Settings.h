// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_SETTINGS_H_
#define NOADIME_COMMON_SETTINGS_H_

#include <string>

namespace noadime {
namespace common {

/// 用户可配置项。所有值在 Load/Normalize 中收敛到安全范围。
struct InputSettings {
  int fontPx = 15;
  bool fullPinyin = true;
  bool shuangpin = true;
  bool fuzzy = true;
  bool typo = true;
  bool chinesePunctuation = true;
  bool shiftToggle = true;
  bool startChinese = true;

  [[nodiscard]] bool HasValidRange() const noexcept;
  void Normalize() noexcept;
};

class SettingsStore {
 public:
  /// 文件不存在/不可读时返回默认值；单字段非法时只收敛该字段。
  [[nodiscard]] static InputSettings Load(const std::wstring& path) noexcept;

  /// 同卷临时文件 + 原子替换；失败时旧设置保持不变。
  [[nodiscard]] static bool Save(const std::wstring& path,
                                 const InputSettings& settings) noexcept;
};

}  // namespace common

using common::InputSettings;
using common::SettingsStore;

}  // namespace noadime

#endif  // NOADIME_COMMON_SETTINGS_H_
