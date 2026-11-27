// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "ui/LayeredSurface.h"

#include <objidl.h>
#include <gdiplus.h>

#include "common/Log.h"

namespace noadime {
namespace ui {
namespace {

/// GDI+ 进程级初始化（OS 自带组件，不违反 N-23/N-26）。
/// 故意不在 DllMain 调用、也不在卸载时 Shutdown（避免与宿主退出顺序竞争）。
bool EnsureGdiplus() noexcept {
  static ULONG_PTR token = 0;
  static bool started = false;
  static bool failed = false;
  if (started) {
    return true;
  }
  if (failed) {
    return false;
  }
  Gdiplus::GdiplusStartupInput input;
  if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
    failed = true;
    NA_LOG_E(ErrorCode::Oom, "gdiplus startup failed");
    return false;
  }
  started = true;
  return true;
}

}  // namespace

LayeredSurface::LayeredSurface() noexcept = default;

LayeredSurface::~LayeredSurface() { Destroy(); }

void LayeredSurface::Destroy() noexcept {
  m_graphics.reset();
  if (m_memoryDc != nullptr && m_oldBitmap != nullptr) {
    SelectObject(m_memoryDc, static_cast<HBITMAP>(m_oldBitmap));
    m_oldBitmap = nullptr;
  }
  if (m_bitmap != nullptr) {
    DeleteObject(m_bitmap);
    m_bitmap = nullptr;
  }
  if (m_memoryDc != nullptr) {
    DeleteDC(m_memoryDc);
    m_memoryDc = nullptr;
  }
  m_pixels = nullptr;
  m_width = 0;
  m_height = 0;
}

bool LayeredSurface::Resize(int width, int height, UINT dpi) noexcept {
  if (width <= 0 || height <= 0) {
    Destroy();
    return false;
  }
  if (m_bitmap != nullptr && width == m_width && height == m_height) {
    m_dpi = dpi;
    return true;
  }
  Destroy();
  if (!EnsureGdiplus()) {
    return false;
  }

  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth = width;
  info.bmiHeader.biHeight = -height;  // 自上而下
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;

  HDC screenDc = GetDC(nullptr);
  if (screenDc == nullptr) {
    return false;
  }
  void* pixels = nullptr;
  HBITMAP bitmap = CreateDIBSection(screenDc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
  ReleaseDC(nullptr, screenDc);
  if (bitmap == nullptr || pixels == nullptr) {
    return false;
  }
  HDC memoryDc = CreateCompatibleDC(nullptr);
  if (memoryDc == nullptr) {
    DeleteObject(bitmap);
    return false;
  }
  HGDIOBJ oldBitmap = SelectObject(memoryDc, bitmap);
  if (oldBitmap == nullptr || oldBitmap == HGDI_ERROR) {
    DeleteDC(memoryDc);
    DeleteObject(bitmap);
    return false;
  }

  m_bitmap = bitmap;
  m_memoryDc = memoryDc;
  m_oldBitmap = oldBitmap;
  m_pixels = pixels;
  m_width = width;
  m_height = height;
  m_dpi = dpi;
  return true;
}

Gdiplus::Graphics* LayeredSurface::BeginDraw() noexcept {
  if (m_bitmap == nullptr || m_memoryDc == nullptr) {
    return nullptr;
  }
  if (!m_graphics) {
    m_graphics = std::make_unique<Gdiplus::Graphics>(m_memoryDc);
    if (!m_graphics || m_graphics->GetLastStatus() != Gdiplus::Ok) {
      m_graphics.reset();
      return nullptr;
    }
    // 灰度抗锯齿：分层窗口的 alpha 与 ClearType 子像素混色冲突（8.3 / R5）。
    m_graphics->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    m_graphics->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    m_graphics->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
  }
  // 整幅清为全透明（premultiplied ARGB 的 0 即"完全透明黑"）。
  m_graphics->Clear(Gdiplus::Color(0, 0, 0, 0));
  return m_graphics.get();
}

void LayeredSurface::EndDraw() noexcept {
  if (m_graphics) {
    // Gdiplus 无 FlushIntentionSync 之外的提交点；同步刷新保证 Present 前像素已落盘。
    m_graphics->Flush(Gdiplus::FlushIntentionSync);
  }
}

bool LayeredSurface::Present(HWND hwnd, POINT dest) noexcept {
  if (hwnd == nullptr || m_memoryDc == nullptr || m_bitmap == nullptr) {
    return false;
  }
  HDC screenDc = GetDC(nullptr);
  if (screenDc == nullptr) {
    return false;
  }
  POINT source{0, 0};
  // UpdateLayeredWindow 的 psize / pptSrc 形参不是 const 限定，传局部副本。
  SIZE size{m_width, m_height};
  BLENDFUNCTION blend{};
  blend.BlendOp = AC_SRC_OVER;
  blend.SourceConstantAlpha = 255;
  blend.AlphaFormat = AC_SRC_ALPHA;  // 每像素 alpha

  const BOOL ok = UpdateLayeredWindow(hwnd, screenDc, &dest, &size, m_memoryDc, &source, 0, &blend,
                                     ULW_ALPHA);
  ReleaseDC(nullptr, screenDc);
  if (ok == FALSE) {
    NA_LOG_E(ErrorCode::Oom, "UpdateLayeredWindow failed");
    return false;
  }
  return true;
}

}  // namespace ui
}  // namespace noadime
