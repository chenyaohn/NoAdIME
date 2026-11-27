// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_UI_SCREENUTIL_H_
#define NOADIME_UI_SCREENUTIL_H_

#include <windows.h>

#include "common/Types.h"

namespace noadime {
namespace ui {

/// DPI 与多屏定位（ARCHITECTURE 8.4 / 裁决 U6：统一精确缩放）。
class ScreenUtil {
 public:
  /// `MulDiv(px, dpi, 96)` 并向下取整到整数像素（避免半像素模糊）。
  [[nodiscard]] static int Scale(int px, UINT dpi) noexcept;

  /// 字号：返回**正数**像素高度（GDI+ 使用 `-fontPx` 表示字符高度）。
  [[nodiscard]] static int FontPx(UINT dpi) noexcept;

  /// 宿主窗口 DPI（Win10 1607+ 用 GetDpiForWindow，低版本回退系统 DPI）。
  [[nodiscard]] static UINT DpiForWindow(HWND hwnd) noexcept;

  /// 某屏幕点所在显示器的 DPI。
  [[nodiscard]] static UINT DpiForPoint(POINT point) noexcept;

  /// 工作区夹紧：超界则水平左移、垂直翻转到光标上方（8.4）。
  /// `caret` 与 `size` 为屏幕坐标；返回最终窗口左上角。
  [[nodiscard]] static POINT ClampToWorkArea(const RECT& caret, SIZE size, bool* flipped) noexcept;

  /// 取点所在显示器工作区。
  [[nodiscard]] static RECT WorkAreaForPoint(POINT point) noexcept;
};

}  // namespace ui
}  // namespace noadime

#endif  // NOADIME_UI_SCREENUTIL_H_
