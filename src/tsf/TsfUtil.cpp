// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tsf/TsfUtil.h"

#include "common/Log.h"

namespace noadime {
namespace tsf {

bool TsfUtil::GetThreadMgr(ITfThreadMgr** slot) noexcept {
  if (slot == nullptr) {
    return false;
  }
  if (*slot != nullptr) {
    return true;
  }
  ITfThreadMgr* mgr = nullptr;
  const HRESULT hr = ::CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_ITfThreadMgr, reinterpret_cast<void**>(&mgr));
  if (FAILED(hr) || mgr == nullptr) {
    return false;
  }
  *slot = mgr;
  return true;
}

bool TsfUtil::GetThreadMgrEx(ITfThreadMgr** slot, ITfThreadMgrEx** out) noexcept {
  if (out == nullptr) {
    return false;
  }
  *out = nullptr;
  if (!GetThreadMgr(slot)) {
    return false;
  }
  ITfThreadMgrEx* mgrEx = nullptr;
  const HRESULT hr = (*slot)->QueryInterface(IID_ITfThreadMgrEx, reinterpret_cast<void**>(&mgrEx));
  if (FAILED(hr) || mgrEx == nullptr) {
    return false;
  }
  *out = mgrEx;
  return true;
}

bool TsfUtil::GetFocus(ITfThreadMgr* mgr, ITfDocumentMgr** docOut, ITfContext** ctxOut) noexcept {
  if (docOut == nullptr || ctxOut == nullptr) {
    return false;
  }
  *docOut = nullptr;
  *ctxOut = nullptr;
  if (mgr == nullptr) {
    return false;
  }
  ITfDocumentMgr* doc = nullptr;
  if (FAILED(mgr->GetFocus(&doc)) || doc == nullptr) {
    return false;
  }
  ITfContext* ctx = nullptr;
  const HRESULT hr = doc->GetTop(reinterpret_cast<ITfContext**>(&ctx));
  if (FAILED(hr) || ctx == nullptr) {
    doc->Release();
    return false;
  }
  *docOut = doc;
  *ctxOut = ctx;
  return true;
}

HRESULT TsfUtil::GetInsertionRange(ITfContext* ctx, TfEditCookie cookie,
                                   ITfRange** rangeOut) noexcept {
  if (ctx == nullptr || rangeOut == nullptr) {
    return E_INVALIDARG;
  }
  *rangeOut = nullptr;
  ITfInsertAtSelection* insert = nullptr;
  HRESULT hr = ctx->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void**>(&insert));
  if (FAILED(hr) || insert == nullptr) {
    return FAILED(hr) ? hr : E_NOINTERFACE;
  }
  ITfRange* range = nullptr;
  hr = insert->InsertTextAtSelection(cookie, TF_IAS_QUERYONLY, nullptr, 0, &range);
  insert->Release();
  if (FAILED(hr) || range == nullptr) {
    return FAILED(hr) ? hr : E_UNEXPECTED;
  }
  *rangeOut = range;
  return S_OK;
}

bool TsfUtil::GetRangeRect(ITfContext* ctx, TfEditCookie cookie, ITfRange* range, RECT* rect,
                           bool* clipped) noexcept {
  if (ctx == nullptr || range == nullptr || rect == nullptr) {
    return false;
  }
  ITfContextView* view = nullptr;
  const HRESULT hrView = ctx->GetActiveView(&view);
  if (FAILED(hrView) || view == nullptr) {
    return false;
  }
  RECT rc{};
  BOOL isClipped = FALSE;
  const HRESULT hr = view->GetTextExt(cookie, range, &rc, &isClipped);
  view->Release();
  if (FAILED(hr)) {
    return false;
  }
  // 部分宿主在空 range 上返回全 0 矩形；视为"取不到"，让 UI 走退路定位。
  if (rc.right == 0 && rc.bottom == 0 && rc.left == 0 && rc.top == 0) {
    return false;
  }
  *rect = rc;
  if (clipped != nullptr) {
    *clipped = isClipped != FALSE;
  }
  return true;
}

bool TsfUtil::IsContextWritable(ITfContext* ctx, TfEditCookie cookie) noexcept {
  // 权威判据由 RequestEditSession 的返回值给出；这里用 TF_STATUS 做一次廉价预判，
  // 避免在只读上下文里反复建会话（2.5 第 7 条）。cookie 仅为接口对称保留。
  static_cast<void>(cookie);
  if (ctx == nullptr) {
    return false;
  }
  TF_STATUS status{};
  if (FAILED(ctx->GetStatus(&status))) {
    return false;
  }
  return (status.dwStaticFlags & TF_SD_READONLY) == 0;
}

HRESULT TsfUtil::ClearRange(ITfContext* ctx, TfEditCookie cookie, ITfRange* range) noexcept {
  return SetRangeText(ctx, cookie, range, L"", 0);
}

HRESULT TsfUtil::SetRangeText(ITfContext* ctx, TfEditCookie cookie, ITfRange* range,
                              const wchar_t* text, LONG length) noexcept {
  if (ctx == nullptr || range == nullptr) {
    return E_INVALIDARG;
  }
  const HRESULT hr = range->SetText(cookie, 0, text, length);
  return hr;
}

HRESULT TsfUtil::SetSelectionToRangeEnd(ITfContext* ctx, TfEditCookie cookie,
                                        ITfRange* range) noexcept {
  if (ctx == nullptr || range == nullptr) {
    return E_INVALIDARG;
  }
  ITfRange* caret = nullptr;
  HRESULT hr = range->Clone(&caret);
  if (FAILED(hr) || caret == nullptr) {
    return FAILED(hr) ? hr : E_UNEXPECTED;
  }
  hr = caret->Collapse(cookie, TF_ANCHOR_END);
  if (SUCCEEDED(hr)) {
    TF_SELECTION selection{};
    selection.range = caret;
    selection.style.ase = TF_AE_END;
    selection.style.fInterimChar = FALSE;
    hr = ctx->SetSelection(cookie, 1, &selection);
  }
  caret->Release();
  return hr;
}

void TsfUtil::CodeToWide(StringView code, wchar_t* out, int outCapacity) noexcept {
  if (out == nullptr || outCapacity <= 0) {
    return;
  }
  int written = 0;
  const int limit = outCapacity - 1;
  for (const char ch : code) {
    if (written >= limit) {
      break;
    }
    // 编码串字符集固定为 ASCII（a-z、'、;），逐字节提升即可。
    out[written++] = static_cast<wchar_t>(static_cast<unsigned char>(ch));
  }
  out[written] = L'\0';
}

bool TsfUtil::GetCompartmentDword(ITfThreadMgr* mgr, REFGUID guid, DWORD* value) noexcept {
  if (mgr == nullptr || value == nullptr) {
    return false;
  }
  ITfCompartmentMgr* compMgr = nullptr;
  const HRESULT hrMgr = mgr->QueryInterface(IID_ITfCompartmentMgr,
                                            reinterpret_cast<void**>(&compMgr));
  if (FAILED(hrMgr) || compMgr == nullptr) {
    return false;
  }
  ITfCompartment* comp = nullptr;
  const HRESULT hrComp = compMgr->GetCompartment(guid, &comp);
  compMgr->Release();
  if (FAILED(hrComp) || comp == nullptr) {
    return false;
  }
  VARIANT var{};
  ::VariantInit(&var);
  bool ok = false;
  if (SUCCEEDED(comp->GetValue(&var)) && var.vt == VT_I4) {
    *value = static_cast<DWORD>(var.lVal);
    ok = true;
  }
  ::VariantClear(&var);
  comp->Release();
  return ok;
}

bool TsfUtil::SetCompartmentDword(ITfThreadMgr* mgr, REFGUID guid, DWORD value) noexcept {
  if (mgr == nullptr) {
    return false;
  }
  ITfCompartmentMgr* compMgr = nullptr;
  const HRESULT hrMgr = mgr->QueryInterface(IID_ITfCompartmentMgr,
                                            reinterpret_cast<void**>(&compMgr));
  if (FAILED(hrMgr) || compMgr == nullptr) {
    return false;
  }
  ITfCompartment* comp = nullptr;
  const HRESULT hrComp = compMgr->GetCompartment(guid, &comp);
  compMgr->Release();
  if (FAILED(hrComp) || comp == nullptr) {
    return false;
  }
  VARIANT var{};
  ::VariantInit(&var);
  var.vt = VT_I4;
  var.lVal = static_cast<LONG>(value);
  const bool ok = SUCCEEDED(comp->SetValue(0, &var));
  ::VariantClear(&var);
  comp->Release();
  return ok;
}

}  // namespace tsf
}  // namespace noadime
