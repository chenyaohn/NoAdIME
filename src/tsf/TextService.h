// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_TEXTSERVICE_H_
#define NOADIME_TSF_TEXTSERVICE_H_

#include <msctf.h>
#include <windows.h>

#include <memory>

#include "common/Types.h"
#include "common/Settings.h"
#include "core/query/QueryService.h"
#include "tsf/CompositionSession.h"
#include "tsf/KeyHandler.h"
#include "ui/CandidateWindow.h"

namespace noadime {
namespace tsf {

/// TIP 主体（12.4 / M3）。
///
/// 聚合接口：`ITfTextInputProcessorEx`、`ITfKeyEventSink`、`ITfThreadFocusSink`、
/// `ITfCompositionSink`、`ITfCompartmentEventSink`。
/// 中英态按 **TSF 线程会话**存储（Q-4），不做跨应用全局记忆。
class TextService final : public ITfTextInputProcessorEx,
                          public ITfKeyEventSink,
                          public ITfThreadFocusSink,
                          public ITfCompositionSink,
                          public ITfCompartmentEventSink {
 public:
  TextService() noexcept;

  // IUnknown
  STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) noexcept override;
  STDMETHODIMP_(ULONG) AddRef() noexcept override;
  STDMETHODIMP_(ULONG) Release() noexcept override;

  // ITfTextInputProcessor / ITfTextInputProcessorEx
  STDMETHODIMP Activate(ITfThreadMgr* ptim, TfClientId tid) noexcept override;
  STDMETHODIMP Deactivate() noexcept override;
  STDMETHODIMP ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD dwFlags) noexcept override;

  // ITfKeyEventSink
  STDMETHODIMP OnSetFocus(BOOL fForeground) noexcept override;
  STDMETHODIMP OnTestKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam,
                             BOOL* pfEaten) noexcept override;
  STDMETHODIMP OnKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam,
                         BOOL* pfEaten) noexcept override;
  STDMETHODIMP OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam,
                           BOOL* pfEaten) noexcept override;
  STDMETHODIMP OnKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam,
                       BOOL* pfEaten) noexcept override;
  STDMETHODIMP OnPreservedKey(ITfContext* pic, REFGUID rguid, BOOL* pfEaten) noexcept override;

  // ITfThreadFocusSink
  STDMETHODIMP OnSetThreadFocus() noexcept override;
  STDMETHODIMP OnKillThreadFocus() noexcept override;

  // ITfCompositionSink
  STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite,
                                       ITfComposition* pComposition) noexcept override;

  // ITfCompartmentEventSink（签名由 msctf.h 固定：只有 rguid 一个参数）
  STDMETHODIMP OnChange(REFGUID rguid) noexcept override;

  /// 切换中英态并同步 compartment（Shift 单按 / 外部改动共用）。
  void ToggleMode() noexcept;

 private:
  ~TextService() noexcept;

  /// `ActivateEx` 的实体。SEH 守卫只能包"薄壳"（见 common/ComGuard.h），
  /// 而激活过程会构造 `std::unique_ptr` 等带析构的临时对象，故拆成两层。
  [[nodiscard]] HRESULT ActivateImpl(ITfThreadMgr* ptim, TfClientId tid) noexcept;

  [[nodiscard]] HRESULT RegisterSinks() noexcept;
  void UnregisterSinks() noexcept;

  /// 组装决策输入。
  void BuildKeyState(KeyState* state) noexcept;
  [[nodiscard]] KeyInput BuildKeyInput(WPARAM wParam, LPARAM lParam, bool keyUp) noexcept;

  /// 执行决策（`OnKeyDown` 的唯一入口）。返回是否吞键。
  [[nodiscard]] bool ExecuteAction(KeyAction action, const KeyInput& input, ITfContext* context)
      noexcept;

  /// 仅重画候选窗（翻页/移动高亮，不重新查询）。
  void RedrawCandidates() noexcept;

  /// 读取/写入中英态 compartment。
  void ReadModeFromCompartment() noexcept;
  void WriteModeToCompartment() noexcept;
  void ReloadSettings() noexcept;

  [[nodiscard]] ui::CandidateWindow& Window() noexcept { return m_window; }

  LONG m_refCount = 1;
  ITfThreadMgr* m_threadMgr = nullptr;
  TfClientId m_clientId = TF_CLIENTID_NULL;
  // 这里**故意不存** composition 指针的副本：composition 的唯一所有权在
  // `CompositionSession`（`m_composition` / `m_range`）。`OnCompositionTerminated`
  // 把宿主给的指针直接交给 `ResetAfterExternalTermination`，由会话内部比对，
  // 这样"谁是我们的 composition"只有一个判断点，不会出现两份状态分叉。

  // 按键 sink 走 ITfKeystrokeMgr::AdviseKeyEventSink，按 client id 登记，
  // **不返回 cookie**，因此这里只记"是否已登记"。
  bool m_keySinkAdvised = false;
  DWORD m_focusSinkCookie = TF_INVALID_COOKIE;
  DWORD m_compartmentSinkCookie = TF_INVALID_COOKIE;

  bool m_activated = false;
  bool m_chineseMode = true;
  bool m_shiftPending = false;
  bool m_shiftDirty = false;
  DWORD m_shiftDownTick = 0;
  InputSettings m_settings;

  CompositionSession m_session;
  std::unique_ptr<core::QueryService> m_query;
  ui::CandidateWindow m_window;
};

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_TEXTSERVICE_H_
