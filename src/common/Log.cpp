// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "common/Log.h"

#include <windows.h>

#include <cstdio>

#include "common/Constants.h"
#include "common/FileUtil.h"
#include "common/Time.h"
#include "common/Utf.h"

namespace noadime {
namespace common {
namespace {

constexpr char kModuleFallback[] = "noadime";
constexpr int kMaxModuleChars = 64;

/// ANSI 字母小写化（模块名规范化，不依赖 locale）。
char LowerAscii(char ch) noexcept {
  return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
}

/// 取 __FILE__ 的基名并去扩展名、小写化（16.4：`module` 为源文件名，去扩展名，小写）。
std::string ModuleName(const char* file) noexcept {
  if (file == nullptr || *file == '\0') {
    return std::string(kModuleFallback);
  }
  const char* begin = file;
  for (const char* cursor = file; *cursor != '\0'; ++cursor) {
    if (*cursor == '\\' || *cursor == '/') {
      begin = cursor + 1;
    }
  }
  const char* end = begin;
  while (*end != '\0') {
    ++end;
  }
  const char* dot = nullptr;
  for (const char* cursor = begin; cursor < end; ++cursor) {
    if (*cursor == '.') {
      dot = cursor;
    }
  }
  if (dot != nullptr && dot > begin) {
    end = dot;
  }
  std::string name;
  for (const char* cursor = begin; cursor < end && static_cast<int>(name.size()) < kMaxModuleChars;
       ++cursor) {
    name.push_back(LowerAscii(*cursor));
  }
  if (name.empty()) {
    name.assign(kModuleFallback);
  }
  return name;
}

char LevelChar(LogLevel level) noexcept {
  switch (level) {
    case LogLevel::Error:
      return 'E';
    case LogLevel::Warn:
      return 'W';
    case LogLevel::Info:
      return 'I';
    default:
      return 'E';
  }
}

}  // namespace

Logger& Logger::Instance() noexcept {
  static Logger instance;
  return instance;
}

Logger::~Logger() noexcept { CloseFile(); }

void Logger::SetLogPath(const std::wstring& path) noexcept {
  std::lock_guard<std::mutex> lock(m_mutex);
  CloseFile();
  m_path = path;
  m_written = 0;
}

void Logger::SetMinLevel(LogLevel level) noexcept {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_minLevel = level;
}

void Logger::Shutdown() noexcept {
  std::lock_guard<std::mutex> lock(m_mutex);
  CloseFile();
}

bool Logger::EnsureOpen() noexcept {
  if (m_handle != nullptr) {
    return true;
  }
  if (m_path.empty()) {
    return false;
  }
  HANDLE handle = CreateFileW(m_path.c_str(), FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return false;
  }
  m_handle = handle;
  m_written = FileSize(m_path);
  return true;
}

void Logger::CloseFile() noexcept {
  if (m_handle != nullptr) {
    CloseHandle(static_cast<HANDLE>(m_handle));
    m_handle = nullptr;
  }
}

void Logger::RotateIfNeeded(u64 incomingBytes) noexcept {
  if (m_path.empty()) {
    return;
  }
  if (m_written + incomingBytes <= kLogMaxBytes) {
    return;
  }
  CloseFile();
  const std::wstring backup = m_path + L".1";
  (void)DeleteFileQuiet(backup);
  MoveFileExW(m_path.c_str(), backup.c_str(), MOVEFILE_REPLACE_EXISTING);
  m_written = 0;
}

void Logger::WriteLine(LogLevel level, const char* module, int line, ErrorCode code,
                       const char* message, const wchar_t* path, const char* key, long long value,
                       bool hasInt) noexcept {
  wchar_t prefix[160]{};
  const std::wstring timestamp = FormatTimestampUtc(NowUnixMs());
  const char levelChar = LevelChar(level);
  const int codeValue = static_cast<int>(code);
  const std::string moduleName = ModuleName(module);

  _snwprintf_s(prefix, _countof(prefix), _TRUNCATE, L"[%s][%c][%hs:%d] code=%d msg=%hs",
               timestamp.c_str(), levelChar, moduleName.c_str(), line, codeValue,
               message != nullptr ? message : "");

  std::wstring lineText(prefix);
  if (hasInt) {
    wchar_t context[128]{};
    _snwprintf_s(context, _countof(context), _TRUNCATE, L" %hs=%lld", key != nullptr ? key : "value",
                 value);
    lineText.append(context);
  }
  if (path != nullptr && *path != L'\0') {
    lineText.append(L" path=");
    lineText.append(path);
  }
  lineText.append(L"\r\n");

  std::string utf8;
  if (!Utf16ToUtf8(lineText, utf8)) {
    return;  // 编码失败：放弃本条，绝不写半成品
  }

  RotateIfNeeded(static_cast<u64>(utf8.size()));
  if (!EnsureOpen()) {
    return;
  }
  HANDLE handle = static_cast<HANDLE>(m_handle);
  DWORD written = 0;
  WriteFile(handle, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
  m_written += written;

#ifdef _DEBUG
  OutputDebugStringW(lineText.c_str());
#endif
}

void Logger::Write(LogLevel level, const char* module, int line, ErrorCode code,
                   const char* message) noexcept {
  if (static_cast<int>(level) > static_cast<int>(m_minLevel)) {
    return;
  }
  std::lock_guard<std::mutex> lock(m_mutex);
  WriteLine(level, module, line, code, message, nullptr, nullptr, 0, false);
}

void Logger::WriteInt(LogLevel level, const char* module, int line, ErrorCode code,
                      const char* message, const char* key, long long value) noexcept {
  if (static_cast<int>(level) > static_cast<int>(m_minLevel)) {
    return;
  }
  std::lock_guard<std::mutex> lock(m_mutex);
  WriteLine(level, module, line, code, message, nullptr, key, value, true);
}

void Logger::WritePath(LogLevel level, const char* module, int line, ErrorCode code,
                       const char* message, const wchar_t* path) noexcept {
  if (static_cast<int>(level) > static_cast<int>(m_minLevel)) {
    return;
  }
  std::lock_guard<std::mutex> lock(m_mutex);
  WriteLine(level, module, line, code, message, path, nullptr, 0, false);
}

}  // namespace common
}  // namespace noadime
