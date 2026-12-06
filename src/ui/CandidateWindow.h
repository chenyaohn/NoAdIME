// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_UI_CANDIDATEWINDOW_H_
#define NOADIME_UI_CANDIDATEWINDOW_H_

#include <windows.h>

#include "common/Constants.h"
#include "common/Settings.h"
#include "common/Types.h"
#include "core/query/Candidate.h"
#include "ui/LayeredSurface.h"

namespace noadime {
namespace ui {

/// 候选窗（ARCHITECTURE 8.1 / 8.2 / T04）。
///
/// 形态：`WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST`，
/// 永不夺焦点、不进任务栏、不进 Alt+Tab；内容一次性绘制后 `UpdateLayeredWindow`。
/// 版式固定：9 项/页、≤5 页、单行横向、`‹ p/n ›` 翻页；
/// 字号由设置选择，**绝不绘制编码串**（PRD 5.1 / D24）。
class CandidateWindow {
 public:
  // 与 LayeredSurface 同理：成员含 unique_ptr<Gdiplus::Graphics> 的间接持有，
  // 构造/析构都在 .cpp 里定义，避免在未包含 <gdiplus.h> 的单元里实例化删除器。
  CandidateWindow() noexcept;
  ~CandidateWindow() noexcept;

  CandidateWindow(const CandidateWindow&) = delete;
  CandidateWindow& operator=(const CandidateWindow&) = delete;

  /// 注册窗口类并创建隐藏窗口。可重复调用（幂等）。
  [[nodiscard]] bool Create(HINSTANCE instance) noexcept;

  /// 销毁窗口（进程/线程收尾；TSF DLL 卸载时由 `TextService` 调用）。
  void Destroy() noexcept;

  /// 显示/刷新。`list` 为空时等价 `Hide()`（E-12 空白态直接隐藏）。
  /// `caretBottomLeft` 为插入点左下角屏幕坐标（`GetTextExt` 的 `left/bottom`）。
  /// `caretAboveOk` 为 false 时优先向上翻转。
  void Show(const core::CandidateList& list, int page, int highlight,
            const POINT& caretBottomLeft, bool caretAboveOk,
            const InputSettings& settings) noexcept;

  void Hide() noexcept;

  [[nodiscard]] bool IsVisible() const noexcept { return m_visible; }
  [[nodiscard]] HWND Hwnd() const noexcept { return m_hwnd; }

  /// 当前窗口矩形（屏幕坐标，仅可见时有效；单测与验收脚本读取）。
  [[nodiscard]] RECT Bounds() const noexcept { return m_bounds; }

 private:
  /// 单项布局（设备像素，窗口内容坐标系）。
  struct ItemLayout {
    int x = 0;
    int width = 0;
    const char* text = nullptr;
    int textLen = 0;
  };

  /// 计算布局与总尺寸（设备像素）。返回 false 表示无内容可画。
  [[nodiscard]] bool Layout(const core::CandidateList& list, int page, UINT dpi, int fontPx,
                            int* outWidth, int* outHeight) noexcept;

  void Render(const core::CandidateList& list, int page, int highlight, UINT dpi,
              int fontPx) noexcept;

  static LRESULT CALLBACK WndProcThunk(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) noexcept;

  HWND m_hwnd = nullptr;
  HINSTANCE m_instance = nullptr;
  LayeredSurface m_surface;
  RECT m_bounds{};
  UINT m_dpi = 96;
  bool m_visible = false;
  bool m_classRegistered = false;

  ItemLayout m_items[kPageSize];
  int m_itemCount = 0;
  int m_pagerX = 0;
  int m_pagerWidth = 0;
  int m_lineHeight = 0;
  int m_contentWidth = 0;
  int m_contentHeight = 0;
};

}  // namespace ui
}  // namespace noadime

#endif  // NOADIME_UI_CANDIDATEWINDOW_H_
