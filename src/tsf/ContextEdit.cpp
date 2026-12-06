// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tsf/ContextEdit.h"

#include <msctf.h>
#include <oleauto.h>

#include "common/ComGuard.h"
#include "common/Constants.h"
#include "common/Log.h"
#include "tsf/Guids.h"
#include "tsf/TsfUtil.h"

namespace noadime {
namespace tsf {
namespace {

/// 把本 TIP 的显示属性 GUID 注册进 category manager，返回 atom。
/// 失败返回 0（此时只是"没有下划线"，不影响输入）。
TfGuidAtom RegisterDisplayAttributeAtom() noexcept {
  ITfCategoryMgr* categoryMgr = nullptr;
  const HRESULT hr = ::CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_ITfCategoryMgr,
                                        reinterpret_cast<void**>(&categoryMgr));
  if (FAILED(hr) || categoryMgr == nullptr) {
    return 0;
  }
  TfGuidAtom atom = 0;
  const HRESULT hrReg = categoryMgr->RegisterGUID(GUID_NoadimeDisplayAttribute, &atom);
  categoryMgr->Release();
  if (FAILED(hrReg)) {
    return 0;
  }
  return atom;
}

}  // namespace

ContextEdit::ContextEdit(ITfContext* context, EditRequest* request,
                         ITfCompositionSink* compositionSink, ITfComposition** composition,
                         ITfRange** range) noexcept
    : m_context(context),
      m_request(request),
      m_compositionSink(compositionSink),
      m_composition(composition),
      m_range(range) {
  if (m_context != nullptr) {
    m_context->AddRef();
  }
}

STDMETHODIMP ContextEdit::QueryInterface(REFIID riid, void** ppvObj) noexcept {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  *ppvObj = nullptr;
  if (riid == IID_IUnknown || riid == IID_ITfEditSession) {
    *ppvObj = static_cast<ITfEditSession*>(this);
    AddRef();
    return S_OK;
  }
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) ContextEdit::AddRef() noexcept {
  return ::InterlockedIncrement(&m_refCount);
}

STDMETHODIMP_(ULONG) ContextEdit::Release() noexcept {
  const ULONG remaining = ::InterlockedDecrement(&m_refCount);
  if (remaining == 0) {
    if (m_context != nullptr) {
      m_context->Release();
      m_context = nullptr;
    }
    delete this;
  }
  return remaining;
}

void ContextEdit::EndComposition(TfEditCookie ec) noexcept {
  if (m_composition != nullptr && *m_composition != nullptr) {
    (*m_composition)->EndComposition(ec);
    (*m_composition)->Release();
    *m_composition = nullptr;
  }
  if (m_range != nullptr && *m_range != nullptr) {
    (*m_range)->Release();
    *m_range = nullptr;
  }
}

void ContextEdit::CaptureCaret(TfEditCookie ec) noexcept {
  if (m_request == nullptr || m_range == nullptr || *m_range == nullptr) {
    return;
  }
  RECT rect{};
  bool clipped = false;
  if (TsfUtil::GetRangeRect(m_context, ec, *m_range, &rect, &clipped)) {
    m_request->caret = rect;
    m_request->caretValid = true;
  }
}

HRESULT ContextEdit::StartOrUpdate(TfEditCookie ec) noexcept {
  if (m_composition == nullptr || m_range == nullptr) {
    return E_UNEXPECTED;
  }
  if (*m_range == nullptr) {
    ITfRange* insertion = nullptr;
    HRESULT hr = TsfUtil::GetInsertionRange(m_context, ec, &insertion);
    if (FAILED(hr)) {
      NA_LOG_EC(ErrorCode::CompositionFailed, "insertion range unavailable", "hr",
                static_cast<long long>(hr));
      return hr;
    }

    // OwnerCompositionServices 继承 ITfContextComposition，是宿主提供的完整入口；
    // 若旧宿主未暴露扩展接口，再回退到基础接口。
    ITfContextOwnerCompositionServices* ownerComposition = nullptr;
    ITfContextComposition* contextComposition = nullptr;
    hr = m_context->QueryInterface(IID_ITfContextOwnerCompositionServices,
                                   reinterpret_cast<void**>(&ownerComposition));
    if (SUCCEEDED(hr) && ownerComposition != nullptr) {
      contextComposition = ownerComposition;
    } else {
      ownerComposition = nullptr;
      hr = m_context->QueryInterface(IID_ITfContextComposition,
                                     reinterpret_cast<void**>(&contextComposition));
    }
    if (FAILED(hr) || contextComposition == nullptr) {
      insertion->Release();
      NA_LOG_EC(ErrorCode::CompositionFailed, "context composition unavailable", "hr",
                static_cast<long long>(hr));
      return FAILED(hr) ? hr : E_NOINTERFACE;
    }
    ITfComposition* composition = nullptr;
    hr = contextComposition->StartComposition(ec, insertion, m_compositionSink, &composition);
    contextComposition->Release();
    if (FAILED(hr) || composition == nullptr) {
      insertion->Release();
      NA_LOG_EC(ErrorCode::CompositionFailed, "start composition failed", "hr",
                static_cast<long long>(hr));
      return FAILED(hr) ? hr : E_UNEXPECTED;
    }
    *m_composition = composition;
    *m_range = insertion;  // 所有权转移给调用方槽位
  }

  wchar_t wide[kMaxCodeLen + 1] = {};
  const StringView code(m_request->code);
  TsfUtil::CodeToWide(code, wide, kMaxCodeLen + 1);
  const HRESULT setTextHr =
      TsfUtil::SetRangeText(m_context, ec, *m_range, wide, static_cast<LONG>(code.size()));
  if (FAILED(setTextHr)) {
    NA_LOG_EC(ErrorCode::CompositionFailed, "set composition text failed", "hr",
              static_cast<long long>(setTextHr));
    // SetText 失败时 composition 已经建立。必须在这里结束并清空，否则上层 Reset()
    // 会留下仍登记的 composition，下一次按键继续复用失效 range。
    EndComposition(ec);
    return setTextHr;
  }
  if (!code.empty()) {
    const HRESULT hrSelection = TsfUtil::SetSelectionToRangeEnd(m_context, ec, *m_range);
    if (FAILED(hrSelection)) {
      NA_LOG_EC(ErrorCode::CompositionFailed, "move selection during composition failed", "hr",
                static_cast<long long>(hrSelection));
    }
  }

  // 下划线显示属性（PRD 5.1：编码区由宿主 composition 显示）。
  // ITfRange 没有 SetGUID：显示属性必须经 ITfProperty(GUID_PROP_ATTRIBUTE) 写到 range，
  // 值是该属性 GUID 在 CategoryMgr 里的 atom（VT_I4）。
  const TfGuidAtom atom = RegisterDisplayAttributeAtom();
  if (atom != 0) {
    ITfProperty* property = nullptr;
    if (SUCCEEDED(m_context->GetProperty(GUID_PROP_ATTRIBUTE, &property)) &&
        property != nullptr) {
      VARIANT value;
      ::VariantInit(&value);
      value.vt = VT_I4;
      value.lVal = static_cast<LONG>(atom);
      const HRESULT hrSet = property->SetValue(ec, *m_range, &value);
      ::VariantClear(&value);
      property->Release();
      if (FAILED(hrSet)) {
        NA_LOG_W(ErrorCode::Ok, "display attribute set failed");
      }
    }
  }

  CaptureCaret(ec);
  return S_OK;
}

HRESULT ContextEdit::ReplaceAndEnd(TfEditCookie ec, const wchar_t* text, LONG length) noexcept {
  if (m_range == nullptr || *m_range == nullptr) {
    return E_UNEXPECTED;
  }
  const HRESULT setTextHr = TsfUtil::SetRangeText(m_context, ec, *m_range, text, length);
  if (FAILED(setTextHr)) {
    NA_LOG_EC(ErrorCode::CompositionFailed, "replace composition text failed", "hr",
              static_cast<long long>(setTextHr));
    EndComposition(ec);
    return setTextHr;
  }
  if (length > 0) {
    const HRESULT hrSelection = TsfUtil::SetSelectionToRangeEnd(m_context, ec, *m_range);
    if (FAILED(hrSelection)) {
      // 选区移动失败不应放弃已经成功的上屏；只记录，让宿主继续处理。
      NA_LOG_EC(ErrorCode::CompositionFailed, "move selection after commit failed", "hr",
                static_cast<long long>(hrSelection));
    }
  }
  EndComposition(ec);
  return S_OK;
}

HRESULT ContextEdit::InsertPlain(TfEditCookie ec) noexcept {
  ITfInsertAtSelection* insert = nullptr;
  const HRESULT hrQuery =
      m_context->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void**>(&insert));
  if (FAILED(hrQuery) || insert == nullptr) {
    return E_FAIL;
  }
  ITfRange* range = nullptr;
  const std::wstring& text = m_request->text;
  const HRESULT hr =
      insert->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &range);
  insert->Release();
  if (FAILED(hr) || range == nullptr) {
    return E_FAIL;
  }
  const HRESULT setTextHr =
      TsfUtil::SetRangeText(m_context, ec, range, text.c_str(), static_cast<LONG>(text.size()));
  if (FAILED(setTextHr)) {
    NA_LOG_EC(ErrorCode::CompositionFailed, "insert plain text failed", "hr",
              static_cast<long long>(setTextHr));
    range->Release();
    return setTextHr;
  }
  if (!text.empty()) {
    const HRESULT hrSelection = TsfUtil::SetSelectionToRangeEnd(m_context, ec, range);
    if (FAILED(hrSelection)) {
      NA_LOG_EC(ErrorCode::CompositionFailed, "move selection after plain insert failed", "hr",
                static_cast<long long>(hrSelection));
    }
  }
  range->Release();
  return S_OK;
}

STDMETHODIMP ContextEdit::DoEditSession(TfEditCookie ec) noexcept {
  NA_COM_GUARD_BEGIN
  return DoEditSessionImpl(ec);
  NA_COM_GUARD_END(E_FAIL)
}

HRESULT ContextEdit::DoEditSessionImpl(TfEditCookie ec) noexcept {
  if (m_request == nullptr || m_context == nullptr) {
    return E_UNEXPECTED;
  }
  HRESULT hr = E_FAIL;
  switch (m_request->kind) {
    case EditRequest::Kind::StartOrUpdate:
      hr = StartOrUpdate(ec);
      break;
    case EditRequest::Kind::Commit:
      hr = ReplaceAndEnd(ec, m_request->text.c_str(), static_cast<LONG>(m_request->text.size()));
      break;
    case EditRequest::Kind::Cancel:
      hr = ReplaceAndEnd(ec, L"", 0);
      break;
    case EditRequest::Kind::CommitThenPunct: {
      std::wstring combined = m_request->text;
      combined.push_back(m_request->punct);
      hr = ReplaceAndEnd(ec, combined.c_str(), static_cast<LONG>(combined.size()));
      break;
    }
    case EditRequest::Kind::ClearThenPunct: {
      const wchar_t punct[1] = {m_request->punct};
      hr = ReplaceAndEnd(ec, punct, 1);
      break;
    }
    case EditRequest::Kind::InsertPlain:
      hr = InsertPlain(ec);
      break;
    default:
      hr = E_INVALIDARG;
      break;
  }
  m_request->result = hr;
  return hr;
}

HRESULT ContextEdit::Run(ITfContext* context, TfClientId clientId, EditRequest* request,
                         ITfCompositionSink* compositionSink, ITfComposition** composition,
                         ITfRange** range) noexcept {
  if (context == nullptr || request == nullptr) {
    return E_INVALIDARG;
  }
  request->result = E_FAIL;
  request->caretValid = false;

  ContextEdit* session =
      new (std::nothrow) ContextEdit(context, request, compositionSink, composition, range);
  if (session == nullptr) {
    NA_LOG_E(ErrorCode::Oom, "ContextEdit allocation failed");
    return E_OUTOFMEMORY;
  }
  HRESULT sessionResult = E_FAIL;
  // 同步会话：返回时 DoEditSession 已执行完毕，session 仍持有 1 个引用。
  const HRESULT hr = context->RequestEditSession(
      clientId, session, TF_ES_SYNC | TF_ES_READWRITE, &sessionResult);
  session->Release();
  if (FAILED(hr)) {
    // 只读上下文 / 会话被拒绝：不改宿主内容（2.5 第 7 条）。
    NA_LOG_EC(ErrorCode::CompositionFailed, "RequestEditSession failed", "hr",
              static_cast<long long>(hr));
    return hr;
  }
  return sessionResult;
}

}  // namespace tsf
}  // namespace noadime
