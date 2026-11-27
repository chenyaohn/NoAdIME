// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tsf/DisplayAttribute.h"

#include <oleauto.h>

#include <new>

#include "common/ComGuard.h"
#include "tsf/Guids.h"

namespace noadime {
namespace tsf {
namespace {

/// 唯一属性的本地化描述（只用于系统"语言属性"列表，不面向终端用户配置）。
constexpr wchar_t kDescription[] = L"NoAdIME Composition";

/// 一个只含单元素的枚举器（避免为 1 个属性写通用容器）。
class SingleAttributeEnum final : public IEnumTfDisplayAttributeInfo {
 public:
  SingleAttributeEnum() noexcept { m_info = new (std::nothrow) DisplayAttributeInfo(); }

  STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) noexcept override {
    if (ppvObj == nullptr) {
      return E_INVALIDARG;
    }
    *ppvObj = nullptr;
    if (riid == IID_IUnknown || riid == IID_IEnumTfDisplayAttributeInfo) {
      *ppvObj = static_cast<IEnumTfDisplayAttributeInfo*>(this);
      AddRef();
      return S_OK;
    }
    return E_NOINTERFACE;
  }

  STDMETHODIMP_(ULONG) AddRef() noexcept override { return ::InterlockedIncrement(&m_refCount); }

  STDMETHODIMP_(ULONG) Release() noexcept override {
    const ULONG remaining = ::InterlockedDecrement(&m_refCount);
    if (remaining == 0) {
      if (m_info != nullptr) {
        m_info->Release();
        m_info = nullptr;
      }
      delete this;
    }
    return remaining;
  }

  STDMETHODIMP Clone(IEnumTfDisplayAttributeInfo** ppEnum) noexcept override {
    if (ppEnum == nullptr) {
      return E_INVALIDARG;
    }
    *ppEnum = new (std::nothrow) SingleAttributeEnum();
    return (*ppEnum != nullptr) ? S_OK : E_OUTOFMEMORY;
  }

  STDMETHODIMP Next(ULONG count, ITfDisplayAttributeInfo** info, ULONG* fetched) noexcept override {
    if (info == nullptr) {
      return E_INVALIDARG;
    }
    if (fetched != nullptr) {
      *fetched = 0;
    }
    if (count == 0) {
      return S_OK;
    }
    if (m_index >= 1 || m_info == nullptr) {
      return S_FALSE;
    }
    m_info->AddRef();
    *info = m_info;
    ++m_index;
    if (fetched != nullptr) {
      *fetched = 1;
    }
    return S_OK;
  }

  STDMETHODIMP Reset() noexcept override {
    m_index = 0;
    return S_OK;
  }

  STDMETHODIMP Skip(ULONG count) noexcept override {
    m_index += static_cast<int>(count);
    return m_index > 1 ? S_FALSE : S_OK;
  }

 private:
  ~SingleAttributeEnum() noexcept {
    if (m_info != nullptr) {
      m_info->Release();
      m_info = nullptr;
    }
  }

  ULONG m_refCount = 1;
  int m_index = 0;
  DisplayAttributeInfo* m_info = nullptr;
};

}  // namespace

// ---------------------------------------------------------------------------
// DisplayAttributeInfo
// ---------------------------------------------------------------------------

STDMETHODIMP DisplayAttributeInfo::QueryInterface(REFIID riid, void** ppvObj) noexcept {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  *ppvObj = nullptr;
  if (riid == IID_IUnknown || riid == IID_ITfDisplayAttributeInfo) {
    *ppvObj = static_cast<ITfDisplayAttributeInfo*>(this);
    AddRef();
    return S_OK;
  }
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) DisplayAttributeInfo::AddRef() noexcept {
  return ::InterlockedIncrement(&m_refCount);
}

STDMETHODIMP_(ULONG) DisplayAttributeInfo::Release() noexcept {
  const ULONG remaining = ::InterlockedDecrement(&m_refCount);
  if (remaining == 0) {
    delete this;
  }
  return remaining;
}

STDMETHODIMP DisplayAttributeInfo::GetGUID(GUID* pguid) noexcept {
  NA_COM_GUARD_BEGIN
  if (pguid == nullptr) {
    return E_INVALIDARG;
  }
  *pguid = GUID_NoadimeDisplayAttribute;
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP DisplayAttributeInfo::GetDescription(BSTR* pbstrDesc) noexcept {
  NA_COM_GUARD_BEGIN
  if (pbstrDesc == nullptr) {
    return E_INVALIDARG;
  }
  *pbstrDesc = ::SysAllocString(kDescription);
  return (*pbstrDesc != nullptr) ? S_OK : E_OUTOFMEMORY;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP DisplayAttributeInfo::GetAttributeInfo(TF_DISPLAYATTRIBUTE* pda) noexcept {
  NA_COM_GUARD_BEGIN
  if (pda == nullptr) {
    return E_INVALIDARG;
  }
  // 只指定"下划线"，颜色交给系统按主题/高对比度决定（Q-5：不做自定义样式）。
  *pda = TF_DISPLAYATTRIBUTE{};
  pda->crText.type = TF_CT_NONE;
  pda->crBk.type = TF_CT_NONE;
  pda->lsStyle = TF_LS_SOLID;
  pda->fBoldLine = FALSE;
  pda->crLine.type = TF_CT_NONE;
  pda->bAttr = TF_ATTR_INPUT;
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP DisplayAttributeInfo::SetAttributeInfo(const TF_DISPLAYATTRIBUTE*) noexcept {
  // 固定样式，不接受修改（P0-07：无配置）。
  return E_NOTIMPL;
}

STDMETHODIMP DisplayAttributeInfo::Reset() noexcept {
  return S_OK;
}

// ---------------------------------------------------------------------------
// DisplayAttributeProvider
// ---------------------------------------------------------------------------

STDMETHODIMP DisplayAttributeProvider::QueryInterface(REFIID riid, void** ppvObj) noexcept {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  *ppvObj = nullptr;
  if (riid == IID_IUnknown || riid == IID_ITfDisplayAttributeProvider) {
    *ppvObj = static_cast<ITfDisplayAttributeProvider*>(this);
    AddRef();
    return S_OK;
  }
  return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) DisplayAttributeProvider::AddRef() noexcept {
  return ::InterlockedIncrement(&m_refCount);
}

STDMETHODIMP_(ULONG) DisplayAttributeProvider::Release() noexcept {
  const ULONG remaining = ::InterlockedDecrement(&m_refCount);
  if (remaining == 0) {
    delete this;
  }
  return remaining;
}

STDMETHODIMP DisplayAttributeProvider::EnumDisplayAttributeInfo(
    IEnumTfDisplayAttributeInfo** ppEnum) noexcept {
  NA_COM_GUARD_BEGIN
  if (ppEnum == nullptr) {
    return E_INVALIDARG;
  }
  *ppEnum = new (std::nothrow) SingleAttributeEnum();
  return (*ppEnum != nullptr) ? S_OK : E_OUTOFMEMORY;
  NA_COM_GUARD_END(E_FAIL)
}

STDMETHODIMP DisplayAttributeProvider::GetDisplayAttributeInfo(
    REFGUID guid, ITfDisplayAttributeInfo** ppInfo) noexcept {
  NA_COM_GUARD_BEGIN
  if (ppInfo == nullptr) {
    return E_INVALIDARG;
  }
  *ppInfo = nullptr;
  if (!::IsEqualGUID(guid, GUID_NoadimeDisplayAttribute)) {
    return E_INVALIDARG;
  }
  DisplayAttributeInfo* info = new (std::nothrow) DisplayAttributeInfo();
  if (info == nullptr) {
    return E_OUTOFMEMORY;
  }
  *ppInfo = info;
  return S_OK;
  NA_COM_GUARD_END(E_FAIL)
}

}  // namespace tsf
}  // namespace noadime
