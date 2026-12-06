// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tsf/TextService.h"

#include <oleauto.h>

#include <new>

#include "common/ComGuard.h"
#include "common/Constants.h"
#include "common/Log.h"
#include "common/Paths.h"
#include "core/engine/EngineHost.h"
#include "tsf/ClassFactory.h"
#include "tsf/DisplayAttribute.h"
#include "tsf/Guids.h"
#include "tsf/PageMath.h"
#include "tsf/TsfUtil.h"

namespace noadime {
namespace tsf {
namespace {

/// `vk` → 编码字符（仅 `a`–`z` 与 `;`），其他返回 `'\0'`。
char EncodeCharFromVk(u32 vk) noexcept {
  if (vk >= 'A' && vk <= 'Z') {
    return static_cast<char>('a' + (vk - 'A'));
  }
  if (vk == VK_OEM_1) {
    return kSemicolonInputKey;
  }
  return '\0';
}

bool IsShiftVk(u32 vk) noexcept {
  return vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT;
}

}  // namespace

TextService::TextService() noexcept {
  IncrementObjectCount();
}

TextService::~TextService() noexcept {
  Deactivate();
  DecrementObjectCount();
}

STDMETHODIMP TextService::QueryInterface(REFIID riid, void** ppvObj) noexcept {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  *ppvObj = nullptr;
  if (riid == IID_IUnknown || riid == IID_ITfTextInputProcessor ||
      riid == IID_ITfTextInputProcessorEx) {
    *ppvObj = static_cast<ITfTextInputProcessorEx*>(this);
  } else if (riid == IID_ITfKeyEventSink) {
    *ppvObj = static_cast<ITfKeyEventSink*>(this);
  } else if (riid == IID_ITfThreadFocusSink) {
    *ppvObj = static_cast<ITfThreadFocusSink*>(this);
  } else if (riid == IID_ITfCompositionSink) {
    *ppvObj = static_cast<ITfCompositionSink*>(this);
  } else if (riid == IID_ITfCompartmentEventSink) {
    *ppvObj = static_cast<ITfCompartmentEventSink*>(this);
  } else if (riid == IID_ITfDisplayAttributeProvider) {
    // 每次请求给一个新的 provider 实例（TSF 会在内部缓存）。
    DisplayAttributeProvider* provider = new (std::nothrow) DisplayAttributeProvider();
    if (provider == nullptr) {
      return E_OUTOFMEMORY;
    }
    *ppvObj = provider;
    return S_OK;
  } else {
    return E_NOINTERFACE;
  }
  AddRef();
  return S_OK;
}

STDMETHODIMP_(ULONG) TextService::AddRef() noexcept {
  return ::InterlockedIncrement(&m_refCount);
}

STDMETHODIMP_(ULONG) TextService::Release() noexcept {
  const ULONG remaining = ::InterlockedDecrement(&m_refCount);
  if (remaining == 0) {
    delete this;
  }
  return remaining;
}

HRESULT TextService::RegisterSinks() noexcept {
  if (m_threadMgr == nullptr) {
    return E_UNEXPECTED;
  }
  // 按键 sink **只能**经 ITfKeystrokeMgr::AdviseKeyEventSink 登记。
  //
  // 不能写成 `threadMgr->QueryInterface(ITfSource)->AdviseSink(IID_ITfKeyEventSink, ...)`：
  // ITfSource 由 ITfThreadMgr 取出时只接受 ITfThreadMgrEventSink /
  // ITfThreadFocusSink / ITfActiveLanguageProfileNotifySink，**按键事件不在其中**
  // （MSDN "ITfSource::AdviseSink" 的 riid 取值表），调用会返回
  // CONNECT_E_CANNOTCONNECT(0x80040202)，激活随之整体失败 —— 语言列表里能选中
  // 这个输入法，但选中后什么都不发生，日志只有一行 "sink registration failed"。
  // 实测复核：把 sink 换成教科书式的最小实现同样 0x80040202，与本对象无关。
  ITfKeystrokeMgr* keystrokeMgr = nullptr;
  HRESULT hr = m_threadMgr->QueryInterface(IID_ITfKeystrokeMgr,
                                          reinterpret_cast<void**>(&keystrokeMgr));
  if (FAILED(hr) || keystrokeMgr == nullptr) {
    return E_NOINTERFACE;
  }
  hr = keystrokeMgr->AdviseKeyEventSink(m_clientId, static_cast<ITfKeyEventSink*>(this), TRUE);
  keystrokeMgr->Release();
  if (FAILED(hr)) {
    return hr;
  }
  m_keySinkAdvised = true;

  ITfSource* source = nullptr;
  hr = m_threadMgr->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&source));
  if (FAILED(hr) || source == nullptr) {
    return E_FAIL;
  }
  hr = source->AdviseSink(IID_ITfThreadFocusSink, static_cast<ITfThreadFocusSink*>(this),
                          &m_focusSinkCookie);
  source->Release();
  if (FAILED(hr)) {
    return hr;
  }

  // 中英态 compartment 变更监听（Q-4：跟随线程会话）。
  // 注意：ITfCompartment 本身**没有** AdviseSink，必须对 compartment 对象
  // QueryInterface 出 ITfSource 再 Advice。
  ITfCompartmentMgr* compMgr = nullptr;
  hr = m_threadMgr->QueryInterface(IID_ITfCompartmentMgr, reinterpret_cast<void**>(&compMgr));
  if (SUCCEEDED(hr) && compMgr != nullptr) {
    ITfCompartment* comp = nullptr;
    if (SUCCEEDED(compMgr->GetCompartment(GUID_NoadimeModeCompartment, &comp)) && comp != nullptr) {
      ITfSource* compSource = nullptr;
      if (SUCCEEDED(
              comp->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&compSource))) &&
          compSource != nullptr) {
        if (FAILED(compSource->AdviseSink(IID_ITfCompartmentEventSink,
                                          static_cast<ITfCompartmentEventSink*>(this),
                                          &m_compartmentSinkCookie))) {
          m_compartmentSinkCookie = TF_INVALID_COOKIE;
        }
        compSource->Release();
      }
      comp->Release();
    }
    compMgr->Release();
  }
  return S_OK;
}

void TextService::UnregisterSinks() noexcept {
  if (m_threadMgr == nullptr) {
    return;
  }
  // 按键 sink 按 client id 注销，与登记路径对称（无 cookie）。
  if (m_keySinkAdvised) {
    ITfKeystrokeMgr* keystrokeMgr = nullptr;
    if (SUCCEEDED(m_threadMgr->QueryInterface(IID_ITfKeystrokeMgr,
                                              reinterpret_cast<void**>(&keystrokeMgr))) &&
        keystrokeMgr != nullptr) {
      keystrokeMgr->UnadviseKeyEventSink(m_clientId);
      keystrokeMgr->Release();
    }
    m_keySinkAdvised = false;
  }
  ITfSource* source = nullptr;
  if (SUCCEEDED(m_threadMgr->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&source))) &&
      source != nullptr) {
    if (m_focusSinkCookie != TF_INVALID_COOKIE) {
      source->UnadviseSink(m_focusSinkCookie);
      m_focusSinkCookie = TF_INVALID_COOKIE;
    }
    source->Release();
  }
  ITfCompartmentMgr* compMgr = nullptr;
  if (SUCCEEDED(m_threadMgr->QueryInterface(IID_ITfCompartmentMgr,
                                            reinterpret_cast<void**>(&compMgr))) &&
      compMgr != nullptr) {
    ITfCompartment* comp = nullptr;
    if (SUCCEEDED(compMgr->GetCompartment(GUID_NoadimeModeCompartment, &comp)) && comp != nullptr) {
      if (m_compartmentSinkCookie != TF_INVALID_COOKIE) {
        ITfSource* compSource = nullptr;
        if (SUCCEEDED(
                comp->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&compSource))) &&
            compSource != nullptr) {
          compSource->UnadviseSink(m_compartmentSinkCookie);
          compSource->Release();
        }
        m_compartmentSinkCookie = TF_INVALID_COOKIE;
      }
      comp->Release();
    }
    compMgr->Release();
  }
}

void TextService::ReadModeFromCompartment() noexcept {
  DWORD value = kNoadimeModeChinese;
  if (TsfUtil::GetCompartmentDword(m_threadMgr, GUID_NoadimeModeCompartment, &value)) {
    m_chineseMode = (value == kNoadimeModeChinese);
  } else {
    // 首次激活：使用设置中的默认中英态，并写入 compartment 作为本线程状态。
    m_chineseMode = m_settings.startChinese;
    WriteModeToCompartment();
  }
}

void TextService::ReloadSettings() noexcept {
  const DataPaths& paths = Paths::Get();
  m_settings = SettingsStore::Load(paths.settings);
  if (m_query != nullptr) {
    m_query->ApplySettings(m_settings);
  }
}

void TextService::WriteModeToCompartment() noexcept {
  const DWORD value = m_chineseMode ? kNoadimeModeChinese : kNoadimeModeEnglish;
  if (!TsfUtil::SetCompartmentDword(m_threadMgr, GUID_NoadimeModeCompartment, value)) {
    NA_LOG_W(ErrorCode::Ok, "mode compartment write failed");
  }
}

void TextService::ToggleMode() noexcept {
  m_chineseMode = !m_chineseMode;
  WriteModeToCompartment();
  if (!m_chineseMode) {
    // 切到英文态时清掉未完成的编码（不上屏，避免误插词）。
    m_session.CancelVia();
    m_window.Hide();
  }
}

STDMETHODIMP TextService::Activate(ITfThreadMgr* ptim, TfClientId tid) noexcept {
  return ActivateEx(ptim, tid, 0);
}

STDMETHODIMP TextService::ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD) noexcept {
  NA_COM_GUARD_BEGIN
  return ActivateImpl(ptim, tid);
  NA_COM_GUARD_END(E_FAIL)
}

HRESULT TextService::ActivateImpl(ITfThreadMgr* ptim, TfClientId tid) noexcept {
  if (ptim == nullptr) {
    return E_INVALIDARG;
  }
  if (m_activated) {
    return S_OK;
  }
  m_threadMgr = ptim;
  m_threadMgr->AddRef();
  m_clientId = tid;

  // 引擎惰性加载（首键前完成，冷启 < 100 ms）。
  core::EngineHost& host = core::EngineHost::Instance();
  if (!host.EnsureLoaded()) {
    NA_LOG_W(ErrorCode::Ok, "engine load degraded");
  }
  host.OnTipActivated();
  m_query = std::make_unique<core::QueryService>(host);
  ReloadSettings();

  if (!m_window.Create(::GetModuleHandleW(nullptr))) {
    NA_LOG_W(ErrorCode::Ok, "candidate window create failed; candidates will not be shown");
  }

  ReadModeFromCompartment();
  const HRESULT hr = RegisterSinks();
  if (FAILED(hr)) {
    NA_LOG_EC(ErrorCode::Ok, "sink registration failed", "hr", static_cast<long long>(hr));
    // 注册可能已部分成功（按键 sink 先成功、focus sink 后失败），
    // 失败路径必须反向注销，否则宿主后续按键仍会回调到即将销毁的 this。
    UnregisterSinks();
    m_window.Destroy();
    host.OnTipDeactivated();
    m_threadMgr->Release();
    m_threadMgr = nullptr;
    m_clientId = TF_CLIENTID_NULL;
    return hr;
  }
  m_activated = true;
  return S_OK;
}

STDMETHODIMP TextService::Deactivate() noexcept {
  NA_COM_GUARD_BEGIN
  if (!m_activated && m_threadMgr == nullptr) {
    return S_OK;
  }
  m_activated = false;
  UnregisterSinks();
  m_session.CancelVia();
  m_window.Hide();
  m_window.Destroy();
  if (m_query != nullptr) {
    core::EngineHost::Instance().UserFreq().FlushNow();
  }
  m_query.reset();
  core::EngineHost::Instance().OnTipDeactivated();
  if (m_threadMgr != nullptr) {
    m_threadMgr->Release();
    m_threadMgr = nullptr;
  }
  m_clientId = TF_CLIENTID_NULL;
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

KeyInput TextService::BuildKeyInput(WPARAM wParam, LPARAM, bool keyUp) noexcept {
  KeyInput input;
  input.vk = static_cast<u32>(wParam);
  input.ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
  input.alt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
  input.win = ((::GetKeyState(VK_LWIN) | ::GetKeyState(VK_RWIN)) & 0x8000) != 0;
  input.shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
  input.keyUp = keyUp;
  return input;
}

void TextService::BuildKeyState(KeyState* state) noexcept {
  if (state == nullptr) {
    return;
  }
  state->chineseMode = m_chineseMode;
  state->composing = m_session.IsComposing();
  state->candidateCount = m_session.Candidates().count;
  state->shiftPending = m_shiftPending;
  state->page = m_session.PageIndex();
  state->totalPages = m_session.Candidates().totalPages;
  state->codeLen = static_cast<int>(m_session.Code().size());
  state->lastKey = m_session.LastKey();
  state->chinesePunctuation = m_settings.chinesePunctuation;
  state->shuangpinEnabled = m_settings.shuangpin;
  state->scheme = &core::EngineHost::Instance().Scheme();
}

void TextService::RedrawCandidates() noexcept {
  if (!m_session.HasCandidates()) {
    m_window.Hide();
    return;
  }
  const POINT anchor{m_session.Caret().left, m_session.Caret().bottom};
  m_window.Show(m_session.Candidates(), m_session.PageIndex(), m_session.HighlightedIndex(),
                anchor, true, m_settings);
}

bool TextService::ExecuteAction(KeyAction action, const KeyInput& input,
                                ITfContext* context) noexcept {
  if (m_query == nullptr) {
    return false;
  }
  switch (action) {
    case KeyAction::AppendCode: {
      const char ch = EncodeCharFromVk(input.vk);
      if (ch == '\0') {
        return false;
      }
      m_session.Attach(context, m_clientId, static_cast<ITfCompositionSink*>(this));
      if (!m_session.AppendCode(ch)) {
        return true;  // E-11：超限字符丢弃但仍吞键，避免字符漏进宿主
      }
      m_session.Refresh(*m_query, m_window, m_settings);
      return true;
    }
    case KeyAction::CommitFirst:
    case KeyAction::CommitSpace:
    case KeyAction::CommitEnter: {
      const bool committed = m_session.CommitVia(*m_query);
      m_window.Hide();
      return committed;
    }
    case KeyAction::CommitRawCode: {
      const bool committed = m_session.CommitRawCodeVia();
      m_window.Hide();
      return committed;
    }
    case KeyAction::CommitDigit: {
      // 数字选词 = 第 `PageIndex()` 页的第 `vk-'1'` 个槽位 → 候选表绝对索引。
      // **不能**用 `MoveHighlight(target - current)` 换算：那不是"绝对定位"，
      // 再叠加页内夹取后，从第 2 页起按任何数字都落在本页第 1 个候选上。
      const int index = PageSlotToIndex(m_session.PageIndex(),
                                       static_cast<int>(input.vk - '1'),
                                       m_session.Candidates().count);
      if (index < 0) {
        // 本页没有这个序号（末页不足 kPageSize 条，或页号/总数异常）。
        //
        // 键的最终去向（读代码核实过，不是"返回 false 就应该漏出去"的推断）：
        //   ① 正常路径根本到不了这里：`KeyHandler::Decide` 用**同一个**
        //      `PageSlotToIndex` 做判定，序号越界时返回 `KeyAction::Pass`，
        //      于是 `OnTestKeyDown` 在 `if (action == KeyAction::Pass) return S_OK;`
        //      处直接返回，`*pfEaten` 保持进入函数时置的 FALSE。
        //      框架不把这次按键路由给我们 → 宿主当普通字符处理
        //      （记事本里按 `6` 就打出 `6`）。这是 PRD P0-31 要求的形态。
        //   ② 万一状态在 TestKeyDown 与 KeyDown 之间变了、真走到这里：
        //      `OnKeyDown` 进入时先把 `*pfEaten` 置 FALSE，末尾
        //      `*pfEaten = ExecuteAction(...) ? TRUE : FALSE`；本函数返回 false
        //      → `*pfEaten = FALSE`，键同样落到宿主。
        // 两条路都不吞键，区别只在"哪一层拒"。①是主路径，②是防守路径。
        return false;
      }
      if (!m_session.HighlightIndex(index)) {
        return false;  // 防守：理论上与上一句等价，行为保持一致
      }
      const bool committed = m_session.CommitVia(*m_query);
      m_window.Hide();
      return committed;
    }
    case KeyAction::Cancel:
      m_session.CancelVia();
      m_window.Hide();
      return true;
    case KeyAction::Backspace:
      if (m_session.Backspace()) {
        m_session.Refresh(*m_query, m_window, m_settings);
      } else {
        m_session.CancelVia();
        m_window.Hide();
      }
      return true;
    case KeyAction::PagePrev:
      m_session.Page(-1);
      RedrawCandidates();
      return true;
    case KeyAction::PageNext:
      m_session.Page(1);
      RedrawCandidates();
      return true;
    case KeyAction::HighlightLeft:
      m_session.MoveHighlight(-1);
      RedrawCandidates();
      return true;
    case KeyAction::HighlightRight:
      m_session.MoveHighlight(1);
      RedrawCandidates();
      return true;
    case KeyAction::PunctConvert:
    case KeyAction::PunctConvertCommitFirst:
    case KeyAction::PunctConvertClearFirst: {
      wchar_t ascii = 0;
      if (!KeyHandler::TryPunctAscii(input, &ascii)) {
        return false;
      }
      const wchar_t punct = KeyHandler::MapPunct(ascii);
      m_session.Attach(context, m_clientId, static_cast<ITfCompositionSink*>(this));
      bool ok = false;
      if (action == KeyAction::PunctConvertCommitFirst) {
        ok = m_session.CommitThenPunct(punct, *m_query);
      } else if (action == KeyAction::PunctConvertClearFirst) {
        ok = m_session.ClearThenPunct(punct);
      } else {
        ok = m_session.InsertPlain(punct);
      }
      m_window.Hide();
      return ok;
    }
    case KeyAction::ToggleMode:
      ToggleMode();
      return true;
    default:
      return false;
  }
}

STDMETHODIMP TextService::OnSetFocus(BOOL) noexcept {
  return S_OK;
}

STDMETHODIMP TextService::OnTestKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam,
                                        BOOL* pfEaten) noexcept {
  NA_COM_GUARD_BEGIN
  if (pfEaten == nullptr) {
    return E_INVALIDARG;
  }
  *pfEaten = FALSE;
  if (!m_activated || pic == nullptr) {
    return S_OK;
  }
  const KeyInput input = BuildKeyInput(wParam, lParam, false);

  // `Shift + 字母`（2.4 表：TestKeyDown = FALSE）。因为不放行 OnKeyDown，
  // 残留编码只能在此处收尾：先提交高亮候选，再把大写字母交给宿主。
  if (m_chineseMode && m_session.IsComposing() && input.shift && !input.ctrl && !input.alt &&
      !input.win && input.vk >= 'A' && input.vk <= 'Z' && m_query != nullptr) {
    m_session.Attach(pic, m_clientId, static_cast<ITfCompositionSink*>(this));
    (void)m_session.CommitVia(*m_query);
    m_window.Hide();
    return S_OK;
  }

  KeyState state;
  BuildKeyState(&state);
  const KeyAction action = KeyHandler::Decide(input, state);
  if (action == KeyAction::Pass) {
    return S_OK;
  }
  *pfEaten = TRUE;
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP TextService::OnKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam,
                                    BOOL* pfEaten) noexcept {
  NA_COM_GUARD_BEGIN
  if (pfEaten == nullptr) {
    return E_INVALIDARG;
  }
  *pfEaten = FALSE;
  if (!m_activated || pic == nullptr) {
    return S_OK;
  }
  const KeyInput input = BuildKeyInput(wParam, lParam, false);

  // Shift 与其他键同按 → 不构成"单按"（补充规则 1）。
  if (m_shiftPending && !IsShiftVk(input.vk)) {
    m_shiftDirty = true;
  }
  if (IsShiftVk(input.vk)) {
    if (!m_shiftPending) {
      m_shiftPending = true;
      m_shiftDirty = false;
      m_shiftDownTick = ::GetTickCount();
    }
    return S_OK;
  }

  KeyState state;
  BuildKeyState(&state);
  const KeyAction action = KeyHandler::Decide(input, state);
  if (action == KeyAction::Pass || action == KeyAction::ObserveShiftDown ||
      action == KeyAction::ObserveShiftUp) {
    return S_OK;
  }
  *pfEaten = ExecuteAction(action, input, pic) ? TRUE : FALSE;
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP TextService::OnTestKeyUp(ITfContext*, WPARAM wParam, LPARAM, BOOL* pfEaten) noexcept {
  if (pfEaten == nullptr) {
    return E_INVALIDARG;
  }
  *pfEaten = FALSE;
  if (m_activated && m_shiftPending && IsShiftVk(static_cast<u32>(wParam))) {
    // 单按切换依赖 OnKeyUp；必须先在 TestKeyUp 表明要接收该抬起事件。
    // 实际 OnKeyUp 仍返回 FALSE，不吞宿主收到的 Shift 抬起。
    *pfEaten = TRUE;
  }
  return S_OK;
}

STDMETHODIMP TextService::OnKeyUp(ITfContext*, WPARAM wParam, LPARAM lParam,
                                  BOOL* pfEaten) noexcept {
  NA_COM_GUARD_BEGIN
  if (pfEaten == nullptr) {
    return E_INVALIDARG;
  }
  *pfEaten = FALSE;
  if (!m_activated || !IsShiftVk(static_cast<u32>(wParam))) {
    return S_OK;
  }

  // 双保险：即使宿主吞掉某些键的 sink 回调，也用实时键态判断"是否只按了 Shift"。
  bool otherModifierDown = false;
  for (const int vk : {VK_CONTROL, VK_MENU, VK_LWIN, VK_RWIN}) {
    if ((::GetAsyncKeyState(vk) & 0x8000) != 0) {
      otherModifierDown = true;
      break;
    }
  }
  const DWORD elapsed = ::GetTickCount() - m_shiftDownTick;
  const bool singlePress = m_shiftPending && !m_shiftDirty && !otherModifierDown &&
                           elapsed < static_cast<DWORD>(kShiftToggleMaxMs);
  m_shiftPending = false;
  if (singlePress && m_settings.shiftToggle) {
    ToggleMode();
  }
  static_cast<void>(lParam);
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP TextService::OnPreservedKey(ITfContext*, REFGUID, BOOL* pfEaten) noexcept {
  if (pfEaten != nullptr) {
    *pfEaten = FALSE;
  }
  return S_OK;
}

STDMETHODIMP TextService::OnSetThreadFocus() noexcept {
  if (m_threadMgr != nullptr) {
    ReloadSettings();
    ReadModeFromCompartment();
  }
  return S_OK;
}

STDMETHODIMP TextService::OnKillThreadFocus() noexcept {
  NA_COM_GUARD_BEGIN
  m_window.Hide();
  m_session.CancelVia();
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP TextService::OnCompositionTerminated(TfEditCookie, ITfComposition* pComposition) noexcept {
  NA_COM_GUARD_BEGIN
  // 宿主（或别的 TIP / 文档关闭）**主动结束**了这个 composition。
  // 这条路径上 `ContextEdit` 从未运行：`m_composition` / `m_range` 仍指向已结束对象。
  // 所以不能只 `Reset()` 清状态 —— 那样会留下"非空的死指针"，
  // 下一次 `StartOrUpdate` 看到 `*m_range != nullptr` 就跳过 StartComposition 去复用死 range。
  // 正确做法：放掉我们自己持有的那份引用 + **置空**，再由 `ResetAfterExternalTermination`
  // 里的 `Reset()` 清状态（语义和责任分开，见 CompositionSession.h 的注释）。
  m_window.Hide();
  m_session.ResetAfterExternalTermination(pComposition);
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP TextService::OnChange(REFGUID rguid) noexcept {
  NA_COM_GUARD_BEGIN
  if (!::IsEqualGUID(rguid, GUID_NoadimeModeCompartment)) {
    return S_OK;
  }
  // 外部（设置界面 / 其它 TIP / 用户切换）改写了中英态：同步本对象，避免状态分叉。
  // 注意签名里没有 ITfCompartment 参数（msctf.h 固定为单参数），因此这里重新读取。
  DWORD value = m_chineseMode ? kNoadimeModeChinese : kNoadimeModeEnglish;
  if (!TsfUtil::GetCompartmentDword(m_threadMgr, GUID_NoadimeModeCompartment, &value)) {
    return S_OK;
  }
  const bool chinese = (value == kNoadimeModeChinese);
  if (chinese != m_chineseMode) {
    m_chineseMode = chinese;
    if (!m_chineseMode) {
      m_session.CancelVia();
      m_window.Hide();
    }
  }
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

}  // namespace tsf
}  // namespace noadime
