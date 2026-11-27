// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "common/ComGuard.h"

#include <new>

#include "common/Log.h"

namespace noadime {
namespace common {
namespace {

constexpr char kModule[] = "comguard";

/// 可安全返回宿主并降级的异常码白名单。
/// EXCEPTION_STACK_OVERFLOW 与未知码一律交还系统（无法安全恢复）。
bool IsRecoverableCode(DWORD code) noexcept {
  switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_INT_OVERFLOW:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
    case EXCEPTION_FLT_OVERFLOW:
    case EXCEPTION_FLT_UNDERFLOW:
    case EXCEPTION_FLT_INVALID_OPERATION:
    case EXCEPTION_FLT_DENORMAL_OPERAND:
    case EXCEPTION_FLT_STACK_CHECK:
      return true;
    default:
      return false;
  }
}

}  // namespace

int NaUnhandledExceptionFilter(EXCEPTION_POINTERS* info) noexcept {
  if (info == nullptr || info->ExceptionRecord == nullptr) {
    return EXCEPTION_CONTINUE_SEARCH;
  }
  const DWORD code = info->ExceptionRecord->ExceptionCode;
  if (!IsRecoverableCode(code)) {
    return EXCEPTION_CONTINUE_SEARCH;
  }
  // 只记录异常码与地址（低 32 位），绝不含用户输入（N-30）。
  Logger::Instance().WriteInt(LogLevel::Error, kModule, 0, ErrorCode::Oom,
                             "structured exception swallowed", "count",
                             static_cast<long long>(code));
  return EXCEPTION_EXECUTE_HANDLER;
}

ErrorCode NaTranslateCurrentException() noexcept {
  try {
    throw;
  } catch (const std::bad_alloc&) {
    return ErrorCode::Oom;
  } catch (...) {
    return ErrorCode::Oom;
  }
}

}  // namespace common
}  // namespace noadime
