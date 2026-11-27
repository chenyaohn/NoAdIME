// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_UI_THEME_H_
#define NOADIME_UI_THEME_H_

#include <windows.h>

#include "common/Types.h"

namespace noadime {
namespace ui {

/// 配色（0xAARRGGBB）。仅系统高对比度开启时替换为系统色（Q-5，无开关）。
struct ThemeColors {
  u32 background = 0;
  u32 border = 0;
  u32 text = 0;
  u32 indexText = 0;
  u32 badge = 0;
  u32 highlight = 0;
  u32 highlightText = 0;
  u32 shadow = 0;
};

/// 尺寸（@96 dpi 基准，其他 DPI 由 ScreenUtil::Scale 精确缩放）。
struct ThemeMetrics {
  int paddingX = 0;
  int paddingY = 0;
  int itemGap = 0;
  int numberGap = 0;
  int cornerRadius = 0;
  int shadowOffset = 0;
  int shadowBlur = 0;
  int fontPx = 0;
  int borderPx = 0;
  int pagerGap = 0;
  int badgeTopOffset = 0;
};

/// 固定主题（硬编码，P0-07 / 8.2）。
class Theme {
 public:
  [[nodiscard]] static ThemeColors Colors() noexcept;
  [[nodiscard]] static ThemeMetrics Metrics() noexcept;
  [[nodiscard]] static bool IsHighContrast() noexcept;
  /// 字体族：`Microsoft YaHei UI` → `Segoe UI` → 系统消息字体。
  [[nodiscard]] static const wchar_t* FontFamily() noexcept;
  /// 高对比度/主题变化后重新探测字体（一次性，开销可忽略）。
  static void Refresh() noexcept;
};

}  // namespace ui
}  // namespace noadime

#endif  // NOADIME_UI_THEME_H_
