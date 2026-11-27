// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include <windows.h>

#include <new>

#include "common/ComGuard.h"
#include "common/Log.h"
#include "tsf/ClassFactory.h"
#include "tsf/Guids.h"
#include "tsf/Registration.h"

namespace {

/// 模块内静态对象的地址：用于 `GetModuleHandleExW(FROM_ADDRESS)` 取本 DLL 路径。
/// 用对象地址而不是函数指针，避免"函数指针 → void*"的非标准转换。
const char kModuleAnchor = 0;

/// `SetUnhandledExceptionFilter` 要求 `LONG WINAPI(EXCEPTION_POINTERS*)` 形态；
/// 直接传 `common::NaUnhandledExceptionFilter`（默认调用约定）在 x86 上类型不匹配，
/// 因此用一层显式 `WINAPI` 壳转发（x64 上无差异，但保持两架构同源）。
LONG WINAPI FilterThunk(EXCEPTION_POINTERS* info) {
  return ::noadime::common::NaUnhandledExceptionFilter(info);
}

/// 只做一次性的进程级配置（不启线程、不做 IO、不加载数据）。
void EnsureProcessConfigured() noexcept {
  static bool configured = false;
  if (configured) {
    return;
  }
  configured = true;
  // 兜底异常过滤器：把崩溃收成"输入法失效"，不让宿主进程整体退出（3.2）。
  ::SetUnhandledExceptionFilter(&FilterThunk);
  static_cast<void>(kModuleAnchor);
}

}  // namespace

extern "C" BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
  // 零工作量（12.4 / 3.2）：不建线程、不加载词库、不调 COM、不做 IO。
  static_cast<void>(instance);
  static_cast<void>(reason);
  static_cast<void>(reserved);
  return TRUE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppvObj) {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  *ppvObj = nullptr;
  EnsureProcessConfigured();
  if (!::IsEqualCLSID(rclsid, ::noadime::tsf::CLSID_NoadimeTip)) {
    return CLASS_E_CLASSNOTAVAILABLE;
  }
  auto* factory = new (std::nothrow) ::noadime::tsf::ClassFactory();
  if (factory == nullptr) {
    return E_OUTOFMEMORY;
  }
  const HRESULT hr = factory->QueryInterface(riid, ppvObj);
  factory->Release();
  return hr;
}

STDAPI DllCanUnloadNow() {
  return (::noadime::tsf::ObjectCount() == 0) ? S_OK : S_FALSE;
}

STDAPI DllRegisterServer() {
  return ::noadime::tsf::RegisterViaHelper(false);
}

STDAPI DllUnregisterServer() {
  return ::noadime::tsf::RegisterViaHelper(true);
}
