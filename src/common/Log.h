// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_LOG_H_
#define NOADIME_COMMON_LOG_H_

#include <mutex>
#include <string>

#include "common/ErrorCode.h"
#include "common/Types.h"

namespace noadime {
namespace common {

enum class LogLevel : int {
  Error = 0,
  Warn = 1,
  Info = 2,
};

/// 滚动日志（ARCHITECTURE 9.3 / 16.4）。
///
/// 硬约束（N-30）：**绝不**写入用户输入内容、编码串或候选词。
/// 因此本类不提供 printf 形态的公共 API，只接受：
///   - 静态英文消息串（`msg`）
///   - 整型上下文（`key=value`）
///   - 路径（`path=`，允许：N-21 要求记录回退路径）
class Logger {
 public:
  [[nodiscard]] static Logger& Instance() noexcept;

  /// 设置日志文件路径（由 `Paths` 决定）。空串表示禁用文件输出。
  void SetLogPath(const std::wstring& path) noexcept;

  /// 设置最低输出级别（发布默认 Error；Info 仅用于一次性事件）。
  void SetMinLevel(LogLevel level) noexcept;

  void Write(LogLevel level, const char* module, int line, ErrorCode code,
             const char* message) noexcept;

  /// 带一个整型上下文（`count=` / `bytes=` / `dpi=` / `fallback=` / `arch=` / `line=`）。
  void WriteInt(LogLevel level, const char* module, int line, ErrorCode code, const char* message,
                const char* key, long long value) noexcept;

  /// 带路径上下文（`path=<绝对路径>`，仅用于回退路径与文件定位）。
  void WritePath(LogLevel level, const char* module, int line, ErrorCode code, const char* message,
                 const wchar_t* path) noexcept;

  /// 关闭文件句柄（进程退出前调用；不强制，析构亦会关闭）。
  void Shutdown() noexcept;

  Logger(const Logger&) = delete;
  Logger& operator=(const Logger&) = delete;

 private:
  Logger() noexcept = default;
  ~Logger() noexcept;

  void WriteLine(LogLevel level, const char* module, int line, ErrorCode code, const char* message,
                 const wchar_t* path, const char* key, long long value, bool hasInt) noexcept;
  void RotateIfNeeded(u64 incomingBytes) noexcept;
  bool EnsureOpen() noexcept;
  void CloseFile() noexcept;

  std::wstring m_path;
  void* m_handle = nullptr;  // HANDLE
  u64 m_written = 0;
  LogLevel m_minLevel = LogLevel::Error;
  std::mutex m_mutex;
};

}  // namespace common

using common::Logger;
using common::LogLevel;

}  // namespace noadime

// ---------------------------------------------------------------------------
// 便捷宏：自动带上模块名（__FILE__ 基名）与行号
// ---------------------------------------------------------------------------
#define NA_LOG_E(code, msg)                                                       \
  ::noadime::common::Logger::Instance().Write(::noadime::common::LogLevel::Error, \
                                              __FILE__, __LINE__, (code), (msg))

#define NA_LOG_W(code, msg)                                                      \
  ::noadime::common::Logger::Instance().Write(::noadime::common::LogLevel::Warn, \
                                              __FILE__, __LINE__, (code), (msg))

#define NA_LOG_I(code, msg)                                                      \
  ::noadime::common::Logger::Instance().Write(::noadime::common::LogLevel::Info, \
                                              __FILE__, __LINE__, (code), (msg))

#define NA_LOG_EC(code, msg, key, value)                                             \
  ::noadime::common::Logger::Instance().WriteInt(::noadime::common::LogLevel::Error, \
                                                 __FILE__, __LINE__, (code), (msg), (key), (value))

#define NA_LOG_IC(code, msg, key, value)                                            \
  ::noadime::common::Logger::Instance().WriteInt(::noadime::common::LogLevel::Info, \
                                                 __FILE__, __LINE__, (code), (msg), (key), (value))

#define NA_LOG_WC(code, msg, key, value)                                            \
  ::noadime::common::Logger::Instance().WriteInt(::noadime::common::LogLevel::Warn, \
                                                 __FILE__, __LINE__, (code), (msg), (key), (value))

#define NA_LOG_EP(code, msg, path)                                                    \
  ::noadime::common::Logger::Instance().WritePath(::noadime::common::LogLevel::Error, \
                                                  __FILE__, __LINE__, (code), (msg), (path))

#endif  // NOADIME_COMMON_LOG_H_
