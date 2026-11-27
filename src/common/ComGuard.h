// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_COMGUARD_H_
#define NOADIME_COMMON_COMGUARD_H_

#include <windows.h>

#include "common/ErrorCode.h"
#include "common/Types.h"

namespace noadime {
namespace common {

/// SEH 兜底过滤器（3.2）：
/// 记录一条最小日志（模块:行号 + 异常码，绝不含用户输入），返回可继续执行的结论。
/// 白名单之外的危险码（如 EXCEPTION_STACK_OVERFLOW）交还系统，避免吞掉致命错误。
[[nodiscard]] int NaUnhandledExceptionFilter(EXCEPTION_POINTERS* info) noexcept;

/// 把 C++ 异常（含 bad_alloc）翻译成静默降级错误码。
[[nodiscard]] ErrorCode NaTranslateCurrentException() noexcept;

}  // namespace common

using common::NaTranslateCurrentException;
using common::NaUnhandledExceptionFilter;

}  // namespace noadime

// ---------------------------------------------------------------------------
// COM 边界守卫（ARCHITECTURE 3.2）
//
// 用法（守卫只包"薄壳"，不得在壳内引入需要析构的 RAII 对象）：
//   HRESULT STDMETHODCALLTYPE Foo(...) noexcept override {
//     NA_COM_GUARD_BEGIN
//     return FooImpl(...);          // Impl 内部可用 RAII
//     NA_COM_GUARD_END(E_FAIL)
//   }
// ---------------------------------------------------------------------------

#if defined(_MSC_VER) && !defined(NA_DISABLE_SEH)
#define NA_COM_GUARD_BEGIN __try {
#define NA_COM_GUARD_END(default_result)                            \
  }                                                                 \
  __except (::noadime::common::NaUnhandledExceptionFilter(          \
      GetExceptionInformation())) {                                 \
    return (default_result);                                        \
  }
#else
// 非 MSVC 工具链（静态分析与跨平台语法检查）退化为纯 C++ 兜底。
#define NA_COM_GUARD_BEGIN try {
#define NA_COM_GUARD_END(default_result) \
  }                                      \
  catch (...) {                          \
    return (default_result);             \
  }
#endif

#endif  // NOADIME_COMMON_COMGUARD_H_
