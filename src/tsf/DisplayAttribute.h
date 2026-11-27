// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_DISPLAYATTRIBUTE_H_
#define NOADIME_TSF_DISPLAYATTRIBUTE_H_

#include <msctf.h>
#include <windows.h>

#include "common/Types.h"

namespace noadime {
namespace tsf {

/// 编码区显示属性（下划线，PRD 5.1）。
///
/// 只声明一个属性；具体样式取系统本地化默认（不提供配置，P0-07）。
class DisplayAttributeInfo final : public ITfDisplayAttributeInfo {
 public:
  DisplayAttributeInfo() noexcept = default;

  STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) noexcept override;
  STDMETHODIMP_(ULONG) AddRef() noexcept override;
  STDMETHODIMP_(ULONG) Release() noexcept override;

  STDMETHODIMP GetGUID(GUID* pguid) noexcept override;
  STDMETHODIMP GetDescription(BSTR* pbstrDesc) noexcept override;
  STDMETHODIMP GetAttributeInfo(TF_DISPLAYATTRIBUTE* pda) noexcept override;
  STDMETHODIMP SetAttributeInfo(const TF_DISPLAYATTRIBUTE* pda) noexcept override;
  STDMETHODIMP Reset() noexcept override;

 private:
  ~DisplayAttributeInfo() noexcept = default;
  ULONG m_refCount = 1;
};

/// `ITfDisplayAttributeProvider` 实现（`TextService` 聚合）。
class DisplayAttributeProvider final : public ITfDisplayAttributeProvider {
 public:
  DisplayAttributeProvider() noexcept = default;

  STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) noexcept override;
  STDMETHODIMP_(ULONG) AddRef() noexcept override;
  STDMETHODIMP_(ULONG) Release() noexcept override;

  STDMETHODIMP EnumDisplayAttributeInfo(IEnumTfDisplayAttributeInfo** ppEnum) noexcept override;
  STDMETHODIMP GetDisplayAttributeInfo(REFGUID guid, ITfDisplayAttributeInfo** ppInfo) noexcept
      override;

 private:
  ~DisplayAttributeProvider() noexcept = default;
  ULONG m_refCount = 1;
};

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_DISPLAYATTRIBUTE_H_
