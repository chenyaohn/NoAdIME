// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_UI_LAYEREDSURFACE_H_
#define NOADIME_UI_LAYEREDSURFACE_H_

#include <windows.h>

#include <memory>

#include "common/Types.h"

namespace Gdiplus {
class Graphics;
}  // namespace Gdiplus

namespace noadime {
namespace ui {

/// 32bpp premultiplied ARGB DIB 表面 + GDI+ 绘制 + `UpdateLayeredWindow` 呈现（D6）。
///
/// 硬约束：
///   - 每像素 alpha：圆角/阴影一次到位；
///   - 整幅重绘 + 单次 `UpdateLayeredWindow` → 无闪烁、无残影（P1-03）；
///   - 不使用 Direct2D、不使用 `SetWindowRgn`；
///   - 从不 `SetForegroundWindow`/`SetFocus`/`SetCapture`。
class LayeredSurface {
 public:
  // 构造/析构都必须**在 .cpp 里定义**：成员 `std::unique_ptr<Gdiplus::Graphics>`
  // 的析构需要完整类型，若在头文件里 `= default`，任何包含本头但未包含
  // <gdiplus.h> 的编译单元都会触发 "can't delete an incomplete type"。
  LayeredSurface() noexcept;
  ~LayeredSurface();

  LayeredSurface(const LayeredSurface&) = delete;
  LayeredSurface& operator=(const LayeredSurface&) = delete;

  /// 调整表面尺寸（像素）。尺寸不变时不重建，仅清空。
  [[nodiscard]] bool Resize(int width, int height, UINT dpi) noexcept;

  /// 开始绘制：返回绑定到内存 DC 的 Graphics，并把整幅清为全透明。
  [[nodiscard]] Gdiplus::Graphics* BeginDraw() noexcept;
  void EndDraw() noexcept;

  /// 呈现到屏幕（dest 为窗口左上角屏幕坐标）。
  [[nodiscard]] bool Present(HWND hwnd, POINT dest) noexcept;

  [[nodiscard]] int width() const noexcept { return m_width; }
  [[nodiscard]] int height() const noexcept { return m_height; }
  [[nodiscard]] UINT dpi() const noexcept { return m_dpi; }

 private:
  void Destroy() noexcept;

  HBITMAP m_bitmap = nullptr;
  HDC m_memoryDc = nullptr;
  void* m_oldBitmap = nullptr;
  void* m_pixels = nullptr;
  std::unique_ptr<Gdiplus::Graphics> m_graphics;
  int m_width = 0;
  int m_height = 0;
  UINT m_dpi = 96;
};

}  // namespace ui
}  // namespace noadime

#endif  // NOADIME_UI_LAYEREDSURFACE_H_
