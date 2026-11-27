// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tsf/ClassFactory.h"

#include <new>

#include "common/ComGuard.h"
#include "common/Log.h"
#include "tsf/TextService.h"

namespace noadime {
namespace tsf {
namespace {

/// 活对象 + `LockServer` 计数：两者都为 0 才允许卸载 DLL。
volatile long g_objectCount = 0;
volatile long g_lockCount = 0;

}  // namespace

void IncrementObjectCount() noexcept {
  ::InterlockedIncrement(&g_objectCount);
}

void DecrementObjectCount() noexcept {
  ::InterlockedDecrement(&g_objectCount);
}

long ObjectCount() noexcept {
  return g_objectCount + g_lockCount;
}

STDMETHODIMP ClassFactory::QueryInterface(REFIID riid, void** ppvObj) noexcept {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  *ppvObj = nullptr;
  if (riid == IID_IUnknown || riid == IID_IClassFactory) {
    *ppvObj = static_cast<IClassFactory*>(this);
    AddRef();
    return S_OK;
  }
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) ClassFactory::AddRef() noexcept {
  return ::InterlockedIncrement(&m_refCount);
}

STDMETHODIMP_(ULONG) ClassFactory::Release() noexcept {
  const ULONG remaining = ::InterlockedDecrement(&m_refCount);
  if (remaining == 0) {
    delete this;
  }
  return remaining;
}

STDMETHODIMP ClassFactory::CreateInstance(IUnknown* outer, REFIID riid, void** ppvObj) noexcept {
  NA_COM_GUARD_BEGIN
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  *ppvObj = nullptr;
  if (outer != nullptr) {
    return CLASS_E_NOAGGREGATION;
  }
  TextService* service = new (std::nothrow) TextService();
  if (service == nullptr) {
    NA_LOG_E(ErrorCode::Oom, "TextService allocation failed");
    return E_OUTOFMEMORY;
  }
  // TextService 构造时计数（+1）、析构时减计数，因此这里不再重复计数。
  const HRESULT hr = service->QueryInterface(riid, ppvObj);
  service->Release();  // 构造时的 1 份引用
  return hr;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP ClassFactory::LockServer(BOOL lock) noexcept {
  if (lock) {
    ::InterlockedIncrement(&g_lockCount);
  } else {
    ::InterlockedDecrement(&g_lockCount);
  }
  return S_OK;
}

}  // namespace tsf
}  // namespace noadime
