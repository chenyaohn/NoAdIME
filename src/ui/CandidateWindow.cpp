// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "ui/CandidateWindow.h"

// WIN32_LEAN_AND_MEAN 会把 OLE 头挡在 windows.h 之外，而 <gdiplus.h> 内部用到
// IStream / IPropertyBag 等 COM 接口，必须先显式包含 <objidl.h>，否则会在 SDK
// 头里报 "语法错误: 标识符 IStream"。
#include <objidl.h>

#include <gdiplus.h>

#include <cwchar>
#include <string>

#include "common/Constants.h"
#include "common/Log.h"
#include "common/Utf.h"
#include "ui/ScreenUtil.h"
#include "ui/Theme.h"

namespace noadime {
namespace ui {
namespace {

constexpr wchar_t kWindowClass[] = L"NoAdIME.CandidateWindow";

/// 候选词 UTF-16 缓冲（词条上限 255 字节 → ≤ 85 个汉字，留足余量）。
constexpr int kWordCapacity = 320;

/// 0xAARRGGBB → Gdiplus::Color。
Gdiplus::Color ToColor(u32 argb) noexcept {
  return Gdiplus::Color(static_cast<BYTE>((argb >> 24) & 0xFFu),
                        static_cast<BYTE>((argb >> 16) & 0xFFu),
                        static_cast<BYTE>((argb >> 8) & 0xFFu),
                        static_cast<BYTE>(argb & 0xFFu));
}

/// 圆角矩形路径（GDI+，一次绘制）。
void AddRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rc,
                  float radius) noexcept {
  const float d = radius * 2.0f;
  if (d <= 0.0f) {
    path.AddRectangle(rc);
    return;
  }
  path.AddArc(rc.X, rc.Y, d, d, 180.0f, 90.0f);
  path.AddArc(rc.X + rc.Width - d, rc.Y, d, d, 270.0f, 90.0f);
  path.AddArc(rc.X + rc.Width - d, rc.Y + rc.Height - d, d, d, 0.0f, 90.0f);
  path.AddArc(rc.X, rc.Y + rc.Height - d, d, d, 90.0f, 90.0f);
  path.CloseFigure();
}

}  // namespace

CandidateWindow::CandidateWindow() noexcept = default;

CandidateWindow::~CandidateWindow() noexcept {
  Destroy();
}

bool CandidateWindow::Create(HINSTANCE instance) noexcept {
  if (m_hwnd != nullptr) {
    return true;
  }
  if (instance == nullptr) {
    instance = ::GetModuleHandleW(nullptr);
  }
  if (!m_classRegistered) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_IME | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &CandidateWindow::WndProcThunk;
    wc.hInstance = instance;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWindowClass;
    if (::RegisterClassExW(&wc) == 0) {
      const DWORD lastError = ::GetLastError();
      if (lastError != ERROR_CLASS_ALREADY_EXISTS) {
        NA_LOG_EC(ErrorCode::Oom, "RegisterClassEx failed", "win32", static_cast<long long>(lastError));
        return false;
      }
    }
    m_classRegistered = true;
  }

  // 分层 + 不夺焦点 + 工具窗 + 置顶：绝不进任务栏 / Alt+Tab（8.1）。
  const DWORD exStyle = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
                        WS_EX_TRANSPARENT;
  m_hwnd = ::CreateWindowExW(exStyle, kWindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                             instance, this);
  if (m_hwnd == nullptr) {
    const DWORD lastError = ::GetLastError();
    NA_LOG_EC(ErrorCode::Oom, "CreateWindowEx failed for candidate window", "win32",
              static_cast<long long>(lastError));
    return false;
  }
  m_instance = instance;

  // 初始给一个占位尺寸：GDI+ 量字需要已绑定的内存 DC。
  if (!m_surface.Resize(8, 8, 96)) {
    NA_LOG_E(ErrorCode::Oom, "candidate surface initial resize failed");
    Destroy();
    return false;
  }
  return true;
}

void CandidateWindow::Destroy() noexcept {
  if (m_hwnd != nullptr) {
    ::DestroyWindow(m_hwnd);
    m_hwnd = nullptr;
  }
  (void)m_surface.Resize(0, 0, 96);
  m_visible = false;
}

void CandidateWindow::Hide() noexcept {
  if (m_hwnd != nullptr && m_visible) {
    ::ShowWindow(m_hwnd, SW_HIDE);
  }
  m_visible = false;
}

bool CandidateWindow::Layout(const core::CandidateList& list, int page, UINT dpi, int fontPx,
                             int* outWidth, int* outHeight) noexcept {
  if (outWidth == nullptr || outHeight == nullptr) {
    return false;
  }
  const int total = list.count;
  if (total <= 0) {
    return false;
  }
  const int pageCount = list.totalPages > 0 ? list.totalPages : 1;
  const int clampedPage = (page < 0) ? 0 : (page >= pageCount ? pageCount - 1 : page);
  const int first = clampedPage * kPageSize;
  int visible = total - first;
  if (visible <= 0) {
    return false;
  }
  if (visible > kPageSize) {
    visible = kPageSize;
  }

  const ThemeMetrics metrics = Theme::Metrics();
  const int padX = ScreenUtil::Scale(metrics.paddingX, dpi);
  const int padY = ScreenUtil::Scale(metrics.paddingY, dpi);
  const int itemGap = ScreenUtil::Scale(metrics.itemGap, dpi);
  const int numberGap = ScreenUtil::Scale(metrics.numberGap, dpi);
  const int pagerGap = ScreenUtil::Scale(metrics.pagerGap, dpi);
  Gdiplus::Graphics* g = m_surface.BeginDraw();
  if (g == nullptr) {
    return false;
  }
  const int scaledFontPx = ScreenUtil::Scale(fontPx, dpi);
  Gdiplus::Font primaryFont(Theme::FontFamily(), static_cast<Gdiplus::REAL>(scaledFontPx),
                            Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
  Gdiplus::Font fallbackFont(L"Segoe UI", static_cast<Gdiplus::REAL>(scaledFontPx),
                             Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
  Gdiplus::Font* font = primaryFont.GetLastStatus() == Gdiplus::Ok ? &primaryFont : &fallbackFont;
  if (font->GetLastStatus() != Gdiplus::Ok) {
    NA_LOG_E(ErrorCode::CompositionFailed, "candidate font creation failed");
    m_surface.EndDraw();
    return false;
  }

  m_itemCount = visible;
  m_lineHeight = scaledFontPx;
  int cursorX = padX;
  int maxItemHeight = scaledFontPx;

  for (int i = 0; i < visible; ++i) {
    const core::Candidate& candidate = list.items[first + i];
    wchar_t numberText[2] = {static_cast<wchar_t>(L'1' + i), L'\0'};
    Gdiplus::RectF numberBound{};
    g->MeasureString(numberText, 1, font, Gdiplus::PointF(0.0f, 0.0f), &numberBound);

    wchar_t word[kWordCapacity] = {};
    StringView utf8(candidate.text != nullptr ? candidate.text : "", candidate.textLen);
    std::wstring wide;
    if (!Utf8ToUtf16(utf8, wide)) {
      wide.clear();
    }
    const int wordLen = static_cast<int>(wide.size() < (kWordCapacity - 1)
                                             ? wide.size()
                                             : static_cast<std::size_t>(kWordCapacity - 1));
    for (int k = 0; k < wordLen; ++k) {
      word[k] = wide[static_cast<std::size_t>(k)];
    }
    word[wordLen] = L'\0';

    Gdiplus::RectF wordBound{};
    if (wordLen > 0) {
      g->MeasureString(word, wordLen, font, Gdiplus::PointF(0.0f, 0.0f), &wordBound);
    }
    if (wordBound.Height > maxItemHeight) {
      maxItemHeight = static_cast<int>(wordBound.Height) + 1;
    }

    int itemWidth = static_cast<int>(numberBound.Width) + 1 + numberGap +
                    static_cast<int>(wordBound.Width) + 1;
    m_items[i].x = cursorX;
    m_items[i].width = itemWidth;
    m_items[i].text = candidate.text;
    m_items[i].textLen = wordLen;
    cursorX += itemWidth;
    if (i + 1 < visible) {
      cursorX += itemGap;
    }
  }

  // 翻页提示：仅 1 页时整块不画（8.2）。
  m_pagerWidth = 0;
  if (pageCount > 1) {
    wchar_t pager[32] = {};
    const wchar_t* left = (clampedPage > 0) ? L"\u2039 " : L"";
    const wchar_t* right = (clampedPage + 1 < pageCount) ? L" \u203A" : L"";
    ::swprintf_s(pager, L"%s%d/%d%s", left, clampedPage + 1, pageCount, right);
    const int pagerLen = static_cast<int>(::wcslen(pager));
    Gdiplus::RectF pagerBound{};
    g->MeasureString(pager, pagerLen, font, Gdiplus::PointF(0.0f, 0.0f), &pagerBound);
    cursorX += pagerGap;
    m_pagerX = cursorX;
    m_pagerWidth = static_cast<int>(pagerBound.Width) + 1;
    cursorX += m_pagerWidth;
  } else {
    m_pagerX = cursorX;
  }

  m_surface.EndDraw();

  m_lineHeight = maxItemHeight;
  // 阴影偏移在两侧各占 shadowOffset，必须计入总尺寸，否则最右/最下一个像素被裁掉。
  const int shadowPad = ScreenUtil::Scale(metrics.shadowOffset, dpi) * 2;
  m_contentWidth = cursorX + padX + shadowPad;
  m_contentHeight = m_lineHeight + padY * 2 + shadowPad;

  // 宽度上限保护（8.2 提到整幅 ≤ 700 px 量级；这里再做一次硬夹紧）。
  const int maxWidth = ScreenUtil::Scale(kUiMaxWindowWidthPx, dpi);
  if (m_contentWidth > maxWidth) {
    m_contentWidth = maxWidth;
  }
  if (m_contentWidth <= 0 || m_contentHeight <= 0) {
    return false;
  }
  *outWidth = m_contentWidth;
  *outHeight = m_contentHeight;
  return true;
}

void CandidateWindow::Render(const core::CandidateList& list, int page, int highlight, UINT dpi,
                             int fontPx) noexcept {
  Gdiplus::Graphics* g = m_surface.BeginDraw();
  if (g == nullptr) {
    return;
  }
  const ThemeColors colors = Theme::Colors();
  const ThemeMetrics metrics = Theme::Metrics();
  // 横向位置由 Layout() 预算的 ItemLayout::x 决定，这里不需要 padX。
  const int padY = ScreenUtil::Scale(metrics.paddingY, dpi);
  const int numberGap = ScreenUtil::Scale(metrics.numberGap, dpi);
  const int scaledFontPx = ScreenUtil::Scale(fontPx, dpi);
  const float radius = static_cast<float>(ScreenUtil::Scale(metrics.cornerRadius, dpi));
  const float shadowOffset = static_cast<float>(ScreenUtil::Scale(metrics.shadowOffset, dpi));
  const int borderPx = ScreenUtil::Scale(metrics.borderPx, dpi) > 0
                           ? ScreenUtil::Scale(metrics.borderPx, dpi)
                           : 1;
  const int totalWidth = m_surface.width();
  const int totalHeight = m_surface.height();

  const Gdiplus::RectF body(0.0f, 0.0f, static_cast<float>(totalWidth),
                            static_cast<float>(totalHeight));

  // 阴影：一次性静态绘制（8.2）。
  {
    Gdiplus::GraphicsPath shadowPath;
    const Gdiplus::RectF shadowRect(body.X + shadowOffset, body.Y + shadowOffset,
                                    body.Width - shadowOffset * 2.0f,
                                    body.Height - shadowOffset * 2.0f);
    AddRoundRect(shadowPath, shadowRect, radius);
    Gdiplus::SolidBrush shadowBrush(ToColor(colors.shadow));
    g->FillPath(&shadowBrush, &shadowPath);
  }

  // 背景 + 边框。
  {
    Gdiplus::RectF inner(body.X + shadowOffset, body.Y + shadowOffset,
                         body.Width - shadowOffset * 2.0f, body.Height - shadowOffset * 2.0f);
    Gdiplus::GraphicsPath bgPath;
    AddRoundRect(bgPath, inner, radius);
    Gdiplus::SolidBrush bgBrush(ToColor(colors.background));
    g->FillPath(&bgBrush, &bgPath);
    if (borderPx > 0) {
      Gdiplus::Pen borderPen(ToColor(colors.border), static_cast<Gdiplus::REAL>(borderPx));
      g->DrawPath(&borderPen, &bgPath);
    }
  }

  Gdiplus::Font primaryFont(Theme::FontFamily(), static_cast<Gdiplus::REAL>(scaledFontPx),
                            Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
  Gdiplus::Font fallbackFont(L"Segoe UI", static_cast<Gdiplus::REAL>(scaledFontPx),
                             Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
  Gdiplus::Font* font = primaryFont.GetLastStatus() == Gdiplus::Ok ? &primaryFont : &fallbackFont;
  if (font->GetLastStatus() != Gdiplus::Ok) {
    m_surface.EndDraw();
    return;
  }
  Gdiplus::StringFormat format;
  format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
  format.SetTrimming(Gdiplus::StringTrimmingNone);

  const int pageCount = list.totalPages > 0 ? list.totalPages : 1;
  const int clampedPage = (page < 0) ? 0 : (page >= pageCount ? pageCount - 1 : page);
  const int first = clampedPage * kPageSize;

  // 高亮底（先于文字绘制）。
  if (highlight >= 0 && highlight < m_itemCount) {
    const ItemLayout& item = m_items[highlight];
    Gdiplus::GraphicsPath hlPath;
    const Gdiplus::RectF hlRect(static_cast<float>(item.x - 2),
                                static_cast<float>(shadowOffset + padY - 2),
                                static_cast<float>(item.width + 4),
                                static_cast<float>(m_lineHeight + 4));
    AddRoundRect(hlPath, hlRect, radius > 3.0f ? radius - 2.0f : 0.0f);
    Gdiplus::SolidBrush hlBrush(ToColor(colors.highlight));
    g->FillPath(&hlBrush, &hlPath);
  }

  Gdiplus::SolidBrush numberBrush(ToColor(colors.indexText));
  Gdiplus::SolidBrush textBrush(ToColor(colors.text));
  Gdiplus::SolidBrush highlightTextBrush(ToColor(colors.highlightText));

  const float textY = static_cast<float>(shadowOffset + padY);
  for (int i = 0; i < m_itemCount; ++i) {
    const ItemLayout& item = m_items[i];
    const bool selected = (i == highlight && Theme::IsHighContrast());
    Gdiplus::Brush* wordBrush = selected ? &highlightTextBrush : &textBrush;

    wchar_t numberText[2] = {static_cast<wchar_t>(L'1' + i), L'\0'};
    Gdiplus::RectF numberBound{};
    g->MeasureString(numberText, 1, font, Gdiplus::PointF(0.0f, 0.0f), &numberBound);
    const Gdiplus::RectF numberRect(static_cast<float>(item.x), textY, numberBound.Width + 2.0f,
                                    static_cast<float>(m_lineHeight));
    g->DrawString(numberText, 1, font, numberRect, &format, &numberBrush);

    const float wordX = static_cast<float>(item.x) + numberBound.Width + 1.0f +
                        static_cast<float>(numberGap);

    const core::Candidate& candidate = list.items[first + i];
    std::wstring wide;
    StringView utf8(candidate.text != nullptr ? candidate.text : "", candidate.textLen);
    if (!Utf8ToUtf16(utf8, wide)) {
      wide.clear();
    }
    const int wordLen = static_cast<int>(wide.size());
    if (wordLen > 0) {
      const Gdiplus::RectF wordRect(wordX, textY,
                                    static_cast<float>(item.x + item.width) - wordX,
                                    static_cast<float>(m_lineHeight));
      g->DrawString(wide.c_str(), wordLen, font, wordRect, &format, wordBrush);
    }
  }

  if (pageCount > 1 && m_pagerWidth > 0) {
    wchar_t pager[32] = {};
    const wchar_t* left = (clampedPage > 0) ? L"\u2039 " : L"";
    const wchar_t* right = (clampedPage + 1 < pageCount) ? L" \u203A" : L"";
    ::swprintf_s(pager, L"%s%d/%d%s", left, clampedPage + 1, pageCount, right);
    const Gdiplus::RectF pagerRect(static_cast<float>(m_pagerX), textY,
                                   static_cast<float>(m_pagerWidth),
                                   static_cast<float>(m_lineHeight));
    g->DrawString(pager, static_cast<INT>(::wcslen(pager)), font, pagerRect, &format,
                  &numberBrush);
  }

  m_surface.EndDraw();
}

void CandidateWindow::Show(const core::CandidateList& list, int page, int highlight,
                           const POINT& caretBottomLeft, bool caretAboveOk,
                           const InputSettings& settings) noexcept {
  if (list.count <= 0) {
    Hide();  // E-12：空白态直接隐藏，不画空窗。
    return;
  }
  if (m_hwnd == nullptr && !Create(m_instance)) {
    return;
  }

  const UINT dpi = ScreenUtil::DpiForPoint(caretBottomLeft);
  int width = 0;
  int height = 0;
  if (!Layout(list, page, dpi, settings.fontPx, &width, &height)) {
    Hide();
    return;
  }
  if (width != m_surface.width() || height != m_surface.height() || dpi != m_surface.dpi()) {
    if (!m_surface.Resize(width, height, dpi)) {
      NA_LOG_E(ErrorCode::Oom, "candidate surface resize failed");
      Hide();
      return;
    }
    // 尺寸变化后重新量一次：可用宽度上限可能进一步夹紧。
    int remeasuredWidth = 0;
    int remeasuredHeight = 0;
    if (!Layout(list, page, dpi, settings.fontPx, &remeasuredWidth, &remeasuredHeight)) {
      Hide();
      return;
    }
    if (remeasuredWidth != width || remeasuredHeight != height) {
      if (!m_surface.Resize(remeasuredWidth, remeasuredHeight, dpi)) {
        Hide();
        return;
      }
      width = remeasuredWidth;
      height = remeasuredHeight;
    }
  }

  Render(list, page, highlight, dpi, settings.fontPx);

  const RECT caret{caretBottomLeft.x, caretBottomLeft.y, caretBottomLeft.x, caretBottomLeft.y};
  SIZE size{};
  size.cx = width;
  size.cy = height;
  bool flipped = false;
  const POINT dest = ScreenUtil::ClampToWorkArea(caret, size, &flipped);
  // caretAboveOk 为 false 时让定位优先向上；ClampToWorkArea 已按可用空间翻转，
  // 这里仅在"上下都放得下"且宿主报告光标上方空间不足时强制翻转的语义由 UI 承担。
  static_cast<void>(caretAboveOk);

  m_bounds.left = dest.x;
  m_bounds.top = dest.y;
  m_bounds.right = dest.x + width;
  m_bounds.bottom = dest.y + height;
  m_dpi = dpi;

  if (!m_surface.Present(m_hwnd, dest)) {
    NA_LOG_E(ErrorCode::Oom, "UpdateLayeredWindow failed");
    Hide();
    return;
  }
  ::ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
  m_visible = true;
}

LRESULT CALLBACK CandidateWindow::WndProcThunk(HWND hwnd, UINT msg, WPARAM wparam,
                                               LPARAM lparam) noexcept {
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_NCHITTEST:
      return HTTRANSPARENT;
    case WM_ERASEBKGND:
      return 1;  // 分层窗口自绘，禁止系统擦背景（防闪烁）。
    case WM_PAINT: {
      PAINTSTRUCT ps{};
      ::BeginPaint(hwnd, &ps);
      ::EndPaint(hwnd, &ps);
      return 0;
    }
    default:
      break;
  }
  return ::DefWindowProcW(hwnd, msg, wparam, lparam);
}

}  // namespace ui
}  // namespace noadime
