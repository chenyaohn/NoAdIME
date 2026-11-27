// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "ui/ScreenUtil.h"

#include "common/Constants.h"
#include "ui/Theme.h"

namespace noadime {
namespace ui {
namespace {

constexpr int kBaseDpi = 96;
constexpr int kCaretGapPx = 2;
constexpr int kSafeMarginPx = 16;

}  // namespace

int ScreenUtil::Scale(int px, UINT dpi) noexcept {
  const UINT effective = dpi == 0 ? static_cast<UINT>(kBaseDpi) : dpi;
  // MulDiv 对负数向下取整；布局尺寸恒为正，故结果为"设备像素取整"。
  return MulDiv(px, static_cast<int>(effective), kBaseDpi);
}

int ScreenUtil::FontPx(UINT dpi) noexcept { return Scale(Theme::Metrics().fontPx, dpi); }

UINT ScreenUtil::DpiForWindow(HWND hwnd) noexcept {
  if (hwnd != nullptr) {
    // GetDpiForWindow 在 Win10 1607+ 可用；动态解析以兼容更早系统。
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    static GetDpiForWindowFn getDpi = nullptr;
    static bool resolved = false;
    if (!resolved) {
      HMODULE user32 = GetModuleHandleW(L"user32.dll");
      if (user32 != nullptr) {
        getDpi = reinterpret_cast<GetDpiForWindowFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "GetDpiForWindow")));
      }
      resolved = true;
    }
    if (getDpi != nullptr) {
      const UINT dpi = getDpi(hwnd);
      if (dpi != 0) {
        return dpi;
      }
    }
  }
  HDC dc = GetDC(nullptr);
  if (dc == nullptr) {
    return static_cast<UINT>(kBaseDpi);
  }
  const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
  ReleaseDC(nullptr, dc);
  return dpi > 0 ? static_cast<UINT>(dpi) : static_cast<UINT>(kBaseDpi);
}

UINT ScreenUtil::DpiForPoint(POINT point) noexcept {
  RECT probe{point.x, point.y, point.x + 1, point.y + 1};
  HMONITOR monitor = MonitorFromRect(&probe, MONITOR_DEFAULTTONEAREST);
  // GetDpiForMonitor（shcore.dll，Win8.1+）运行时解析：不新增导入表依赖。
  using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
  static GetDpiForMonitorFn getDpiForMonitor = nullptr;
  static bool resolved = false;
  if (!resolved) {
    HMODULE shcore = LoadLibraryW(L"shcore.dll");
    if (shcore != nullptr) {
      getDpiForMonitor = reinterpret_cast<GetDpiForMonitorFn>(
          reinterpret_cast<void*>(GetProcAddress(shcore, "GetDpiForMonitor")));
    }
    resolved = true;
  }
  if (getDpiForMonitor != nullptr && monitor != nullptr) {
    UINT dpiX = 0;
    UINT dpiY = 0;
    constexpr int kMdtEffectiveDpi = 0;
    if (SUCCEEDED(getDpiForMonitor(monitor, kMdtEffectiveDpi, &dpiX, &dpiY)) && dpiX != 0) {
      return dpiX;
    }
  }
  HDC dc = GetDC(nullptr);
  if (dc == nullptr) {
    return static_cast<UINT>(kBaseDpi);
  }
  const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
  ReleaseDC(nullptr, dc);
  return dpi > 0 ? static_cast<UINT>(dpi) : static_cast<UINT>(kBaseDpi);
}

RECT ScreenUtil::WorkAreaForPoint(POINT point) noexcept {
  RECT probe{point.x, point.y, point.x + 1, point.y + 1};
  HMONITOR monitor = MonitorFromRect(&probe, MONITOR_DEFAULTTONEAREST);
  MONITORINFO info{};
  info.cbSize = sizeof(info);
  if (monitor != nullptr && GetMonitorInfoW(monitor, &info) != FALSE) {
    return info.rcWork;
  }
  RECT fallback{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
  return fallback;
}

POINT ScreenUtil::ClampToWorkArea(const RECT& caret, SIZE size, bool* flipped) noexcept {
  if (flipped != nullptr) {
    *flipped = false;
  }
  const RECT work = WorkAreaForPoint(POINT{caret.left, caret.bottom});
  const int width = size.cx;
  const int height = size.cy;
  const int gap = MulDiv(kCaretGapPx, kBaseDpi, kBaseDpi);

  int x = caret.left;
  int y = caret.bottom + gap;

  // 右边界夹紧
  if (x + width > work.right - kSafeMarginPx) {
    x = work.right - kSafeMarginPx - width;
  }
  if (x < work.left + kSafeMarginPx) {
    x = work.left + kSafeMarginPx;
  }
  // 下方越界 → 翻转到光标上方
  if (y + height > work.bottom - kSafeMarginPx) {
    const int above = caret.top - height - gap;
    if (above >= work.top + kSafeMarginPx) {
      y = above;
      if (flipped != nullptr) {
        *flipped = true;
      }
    } else {
      y = work.bottom - kSafeMarginPx - height;
    }
  }
  if (y < work.top + kSafeMarginPx) {
    y = work.top + kSafeMarginPx;
  }
  return POINT{x, y};
}

}  // namespace ui
}  // namespace noadime
