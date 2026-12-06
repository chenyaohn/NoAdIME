// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <cwchar>

#include "common/Paths.h"
#include "common/Settings.h"

namespace {

constexpr wchar_t kWindowClass[] = L"NoAdIME.Settings";
constexpr wchar_t kWindowTitle[] = L"NoAdIME 设置";

constexpr int kIdFont = 1001;
constexpr int kIdFullPinyin = 1002;
constexpr int kIdShuangpin = 1003;
constexpr int kIdFuzzy = 1004;
constexpr int kIdTypo = 1005;
constexpr int kIdPunctuation = 1006;
constexpr int kIdShiftToggle = 1007;
constexpr int kIdStartChinese = 1008;
constexpr int kIdApply = 1101;
constexpr int kIdDefaults = 1102;
constexpr int kIdOpenData = 1103;
constexpr int kIdStatus = 1201;

HWND g_font = nullptr;
HWND g_fullPinyin = nullptr;
HWND g_shuangpin = nullptr;
HWND g_fuzzy = nullptr;
HWND g_typo = nullptr;
HWND g_punctuation = nullptr;
HWND g_shiftToggle = nullptr;
HWND g_startChinese = nullptr;
HWND g_status = nullptr;
HWND g_mainWindow = nullptr;
HFONT g_uiFont = nullptr;

HWND CreateControl(const wchar_t* className, const wchar_t* text, DWORD style, int x, int y,
                   int width, int height, int id) noexcept {
  HWND control = ::CreateWindowExW(0, className, text, WS_CHILD | WS_VISIBLE | style, x, y, width,
                                   height, g_mainWindow,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   ::GetModuleHandleW(nullptr), nullptr);
  if (control != nullptr) {
    ::SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
  }
  return control;
}

bool IsChecked(HWND control) noexcept {
  return control != nullptr && ::SendMessageW(control, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void SetChecked(HWND control, bool checked) noexcept {
  if (control != nullptr) {
    ::SendMessageW(control, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
  }
}

void SetStatus(const wchar_t* text) noexcept {
  if (g_status != nullptr && text != nullptr) {
    ::SetWindowTextW(g_status, text);
  }
}

void ApplyToControls(const noadime::InputSettings& settings) noexcept {
  wchar_t fontText[16]{};
  ::swprintf_s(fontText, L"%d", settings.fontPx);
  ::SetWindowTextW(g_font, fontText);
  SetChecked(g_fullPinyin, settings.fullPinyin);
  SetChecked(g_shuangpin, settings.shuangpin);
  SetChecked(g_fuzzy, settings.fuzzy);
  SetChecked(g_typo, settings.typo);
  SetChecked(g_punctuation, settings.chinesePunctuation);
  SetChecked(g_shiftToggle, settings.shiftToggle);
  SetChecked(g_startChinese, settings.startChinese);
}

noadime::InputSettings ReadControls() noexcept {
  noadime::InputSettings settings;
  wchar_t fontText[16]{};
  ::GetWindowTextW(g_font, fontText, static_cast<int>(_countof(fontText)));
  wchar_t* end = nullptr;
  const long parsed = ::wcstol(fontText, &end, 10);
  settings.fontPx = (end != fontText && *end == L'\0')
                        ? static_cast<int>(parsed)
                        : noadime::InputSettings{}.fontPx;
  settings.fullPinyin = IsChecked(g_fullPinyin);
  settings.shuangpin = IsChecked(g_shuangpin);
  settings.fuzzy = IsChecked(g_fuzzy);
  settings.typo = IsChecked(g_typo);
  settings.chinesePunctuation = IsChecked(g_punctuation);
  settings.shiftToggle = IsChecked(g_shiftToggle);
  settings.startChinese = IsChecked(g_startChinese);
  settings.Normalize();
  return settings;
}

void ApplyAndSave(HWND owner) noexcept {
  const bool noSchemeSelected = !IsChecked(g_fullPinyin) && !IsChecked(g_shuangpin);
  noadime::InputSettings settings = ReadControls();
  if (noSchemeSelected) {
    SetChecked(g_fullPinyin, true);
    ::MessageBoxW(owner, L"全拼和双拼至少需要启用一种；已自动启用全拼。", kWindowTitle,
                  MB_OK | MB_ICONINFORMATION);
  }
  if (settings.fontPx < 12 || settings.fontPx > 24) {
    settings.fontPx = noadime::InputSettings{}.fontPx;
  }
  ApplyToControls(settings);
  const noadime::DataPaths& paths = noadime::Paths::Get();
  if (!noadime::SettingsStore::Save(paths.settings, settings)) {
    ::MessageBoxW(owner, L"设置保存失败，请检查 data 目录是否可写。", kWindowTitle,
                  MB_OK | MB_ICONERROR);
    SetStatus(L"保存失败");
    return;
  }
  SetStatus(L"已保存。返回正在编辑的应用后自动生效。");
}

void OpenDataDirectory(HWND owner) noexcept {
  const noadime::DataPaths& paths = noadime::Paths::Get();
  const HINSTANCE result =
      ::ShellExecuteW(owner, L"open", paths.dataDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  if (reinterpret_cast<INT_PTR>(result) <= 32) {
    ::MessageBoxW(owner, L"无法打开 data 目录。", kWindowTitle, MB_OK | MB_ICONERROR);
  }
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) noexcept {
  switch (message) {
    case WM_COMMAND: {
      switch (LOWORD(wParam)) {
        case kIdApply:
          ApplyAndSave(hwnd);
          return 0;
        case kIdDefaults:
          ApplyToControls(noadime::InputSettings{});
          SetStatus(L"已恢复默认值，点击“保存”后生效。");
          return 0;
        case kIdOpenData:
          OpenDataDirectory(hwnd);
          return 0;
        default:
          break;
      }
      break;
    }
    case WM_CLOSE:
      ::DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      ::PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return ::DefWindowProcW(hwnd, message, wParam, lParam);
}

void CenterWindow(HWND hwnd) noexcept {
  RECT rect{};
  if (::GetWindowRect(hwnd, &rect) == FALSE) {
    return;
  }
  const int width = rect.right - rect.left;
  const int height = rect.bottom - rect.top;
  const int x = (::GetSystemMetrics(SM_CXSCREEN) - width) / 2;
  const int y = (::GetSystemMetrics(SM_CYSCREEN) - height) / 2;
  ::SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
  static_cast<void>(::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2));
  INITCOMMONCONTROLSEX controls{};
  controls.dwSize = sizeof(controls);
  controls.dwICC = ICC_STANDARD_CLASSES;
  ::InitCommonControlsEx(&controls);

  WNDCLASSEXW windowClass{};
  windowClass.cbSize = sizeof(windowClass);
  windowClass.lpfnWndProc = &WindowProc;
  windowClass.hInstance = instance;
  windowClass.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
  windowClass.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
  windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
  windowClass.lpszClassName = kWindowClass;
  if (::RegisterClassExW(&windowClass) == 0) {
    return 1;
  }

  HWND window = ::CreateWindowExW(WS_EX_APPWINDOW, kWindowClass, kWindowTitle,
                                  WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                                  CW_USEDEFAULT, CW_USEDEFAULT, 620, 570, nullptr, nullptr, instance,
                                  nullptr);
  if (window == nullptr) {
    return 1;
  }
  g_mainWindow = window;

  g_uiFont = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));

  CreateControl(L"STATIC", L"候选窗字号（12–24 px）", SS_LEFT, 24, 24, 220, 24, 0);
  g_font =
      CreateControl(L"EDIT", L"15", WS_BORDER | WS_TABSTOP | ES_NUMBER, 250, 20, 80, 26, kIdFont);
  ::SendMessageW(g_font, EM_SETLIMITTEXT, 2, 0);

  CreateControl(L"STATIC", L"输入方案", SS_LEFT, 24, 66, 220, 24, 0);
  g_fullPinyin = CreateControl(L"BUTTON", L"启用全拼", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 92, 220,
                               26,
                               kIdFullPinyin);
  g_shuangpin = CreateControl(L"BUTTON", L"启用双拼（搜狗键位）",
                              BS_AUTOCHECKBOX | WS_TABSTOP, 260, 92, 280, 26, kIdShuangpin);

  CreateControl(L"STATIC", L"候选与纠错", SS_LEFT, 24, 136, 220, 24, 0);
  g_fuzzy =
      CreateControl(L"BUTTON", L"启用模糊音", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 162, 220, 26,
                    kIdFuzzy);
  g_typo = CreateControl(L"BUTTON", L"启用错拼容忍", BS_AUTOCHECKBOX | WS_TABSTOP, 260, 162, 220,
                         26, kIdTypo);

  CreateControl(L"STATIC", L"输入行为", SS_LEFT, 24, 206, 220, 24, 0);
  g_punctuation = CreateControl(L"BUTTON", L"中文标点自动全角化",
                                BS_AUTOCHECKBOX | WS_TABSTOP, 24, 232, 260, 26, kIdPunctuation);
  g_shiftToggle = CreateControl(L"BUTTON", L"Shift 单按切换中英文",
                                BS_AUTOCHECKBOX | WS_TABSTOP, 300, 232, 260, 26, kIdShiftToggle);
  g_startChinese = CreateControl(L"BUTTON", L"新输入会话默认中文态",
                                 BS_AUTOCHECKBOX | WS_TABSTOP, 24, 266, 280, 26, kIdStartChinese);

  CreateControl(L"BUTTON", L"保存", BS_PUSHBUTTON | WS_TABSTOP, 24, 318, 100, 32, kIdApply);
  CreateControl(L"BUTTON", L"恢复默认", BS_PUSHBUTTON | WS_TABSTOP, 136, 318, 120, 32,
                kIdDefaults);
  CreateControl(L"BUTTON", L"打开数据目录", BS_PUSHBUTTON | WS_TABSTOP, 268, 318, 140, 32,
                kIdOpenData);

  g_status = CreateControl(L"STATIC", L"", SS_LEFT | SS_EDITCONTROL, 24, 370, 560, 50, kIdStatus);
  CreateControl(L"STATIC", L"设置保存后，返回正在编辑的应用即可自动重新加载。",
                SS_LEFT | SS_EDITCONTROL, 24, 430, 560, 38, 0);

  const noadime::DataPaths& paths = noadime::Paths::Get();
  ApplyToControls(noadime::SettingsStore::Load(paths.settings));
  wchar_t status[640]{};
  ::swprintf_s(status, L"配置文件：%s", paths.settings.c_str());
  SetStatus(status);
  ::ShowWindow(window, showCommand);
  ::UpdateWindow(window);
  CenterWindow(window);
  ::SetForegroundWindow(window);

  MSG message{};
  while (::GetMessageW(&message, nullptr, 0, 0) > 0) {
    if (!::IsDialogMessageW(window, &message)) {
      ::TranslateMessage(&message);
      ::DispatchMessageW(&message);
    }
  }
  return static_cast<int>(message.wParam);
}
