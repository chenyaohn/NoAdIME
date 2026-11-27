// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_CLASSFACTORY_H_
#define NOADIME_TSF_CLASSFACTORY_H_

#include <windows.h>
// WIN32_LEAN_AND_MEAN 会屏蔽 OLE/COM 声明（IClassFactory / IUnknown 在 unknwn.h），
// 因此这里显式包含，而不是依赖 windows.h 的间接引入。
#include <objbase.h>
#include <unknwn.h>

#include "common/Types.h"

namespace noadime {
namespace tsf {

/// 进程内活对象计数（`DllCanUnloadNow` 的判据）。
void IncrementObjectCount() noexcept;
void DecrementObjectCount() noexcept;
[[nodiscard]] long ObjectCount() noexcept;

/// `IClassFactory` 实现（12.4）。只创建 `TextService`。
class ClassFactory final : public IClassFactory {
 public:
  ClassFactory() noexcept = default;

  STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) noexcept override;
  STDMETHODIMP_(ULONG) AddRef() noexcept override;
  STDMETHODIMP_(ULONG) Release() noexcept override;

  STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppvObj) noexcept override;
  STDMETHODIMP LockServer(BOOL lock) noexcept override;

 private:
  ~ClassFactory() noexcept = default;
  LONG m_refCount = 1;
};

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_CLASSFACTORY_H_
