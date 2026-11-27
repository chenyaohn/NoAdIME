// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "ui/Theme.h"

#include <windows.h>

#include "common/Constants.h"

namespace noadime {
namespace ui {
namespace {

constexpr wchar_t kFontPrimary[] = L"Microsoft YaHei UI";
constexpr wchar_t kFontFallback[] = L"Segoe UI";

bool g_fontProbed = false;
bool g_hasPrimaryFont = false;

/// 用 GDI 实际选入字体并回读字面名，判断该字体族是否存在。
bool ProbeFontFamily(const wchar_t* family) noexcept {
  HDC dc = CreateCompatibleDC(nullptr);
  if (dc == nullptr) {
    return false;
  }
  LOGFONTW logFont{};
  logFont.lfHeight = -12;
  logFont.lfCharSet = DEFAULT_CHARSET;
  wcscpy_s(logFont.lfFaceName, LF_FACESIZE, family);
  HFONT font = CreateFontIndirectW(&logFont);
  if (font == nullptr) {
    DeleteDC(dc);
    return false;
  }
  HGDIOBJ previous = SelectObject(dc, font);
  wchar_t actual[LF_FACESIZE]{};
  const int length = GetTextFaceW(dc, LF_FACESIZE, actual);
  SelectObject(dc, previous);
  DeleteObject(font);
  DeleteDC(dc);
  return length > 0 && _wcsicmp(actual, family) == 0;
}

u32 FromColorRef(COLORREF color) noexcept {
  // COLORREF 为 0x00BBGGRR → 转 0xAARRGGBB
  const u32 red = GetRValue(color);
  const u32 green = GetGValue(color);
  const u32 blue = GetBValue(color);
  return 0xFF000000u | (red << 16) | (green << 8) | blue;
}

}  // namespace

bool Theme::IsHighContrast() noexcept {
  HIGHCONTRASTW info{};
  info.cbSize = sizeof(info);
  if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(info), &info, 0) == FALSE) {
    return false;
  }
  return (info.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

ThemeColors Theme::Colors() noexcept {
  ThemeColors colors;
  if (IsHighContrast()) {
    colors.background = FromColorRef(GetSysColor(COLOR_WINDOW));
    colors.border = FromColorRef(GetSysColor(COLOR_WINDOWTEXT));
    colors.text = FromColorRef(GetSysColor(COLOR_WINDOWTEXT));
    colors.indexText = FromColorRef(GetSysColor(COLOR_WINDOWTEXT));
    colors.badge = FromColorRef(GetSysColor(COLOR_WINDOWTEXT));
    colors.highlight = FromColorRef(GetSysColor(COLOR_HIGHLIGHT));
    colors.highlightText = FromColorRef(GetSysColor(COLOR_HIGHLIGHTTEXT));
    colors.shadow = 0x00000000u;
    return colors;
  }
  colors.background = kUiColorBackground;
  colors.border = kUiColorBorder;
  colors.text = kUiColorText;
  colors.indexText = kUiColorIndexText;
  colors.badge = kUiColorBadge;
  colors.highlight = kUiColorHighlight;
  colors.highlightText = kUiColorText;
  colors.shadow = kUiColorShadow;
  return colors;
}

ThemeMetrics Theme::Metrics() noexcept {
  ThemeMetrics metrics;
  metrics.paddingX = kUiPaddingX;
  metrics.paddingY = kUiPaddingY;
  metrics.itemGap = kUiItemGap;
  metrics.numberGap = kUiNumberGap;
  metrics.cornerRadius = kUiCornerRadius;
  metrics.shadowOffset = kUiShadowOffset;
  metrics.shadowBlur = kUiShadowBlur;
  metrics.fontPx = kUiFontPx;
  metrics.borderPx = kUiBorderPx;
  metrics.pagerGap = kUiPagerGapPx;
  metrics.badgeTopOffset = kUiBadgeTopOffsetPx;
  return metrics;
}

const wchar_t* Theme::FontFamily() noexcept {
  if (!g_fontProbed) {
    g_hasPrimaryFont = ProbeFontFamily(kFontPrimary);
    g_fontProbed = true;
  }
  return g_hasPrimaryFont ? kFontPrimary : kFontFallback;
}

void Theme::Refresh() noexcept { g_fontProbed = false; }

}  // namespace ui
}  // namespace noadime
