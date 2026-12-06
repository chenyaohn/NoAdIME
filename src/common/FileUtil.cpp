// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "common/FileUtil.h"

#include <windows.h>

#include <array>
#include <atomic>
#include <cwctype>
#include <cstdio>

#include "common/Constants.h"
#include "common/Time.h"

namespace noadime {
namespace common {
namespace {

constexpr u32 kCrc32Polynomial = 0xEDB88320u;
constexpr u32 kMaxPathChars = 1024;
std::atomic<unsigned> g_tempCounter{0};

/// CRC-32 查表（C++11 magic static，线程安全且只初始化一次）。
[[nodiscard]] const std::array<u32, 256>& Crc32Table() noexcept {
  static const std::array<u32, 256> table = []() {
    std::array<u32, 256> values{};
    for (u32 i = 0; i < 256; ++i) {
      u32 value = i;
      for (int bit = 0; bit < 8; ++bit) {
        value = (value & 1u) != 0u ? (value >> 1) ^ kCrc32Polynomial : (value >> 1);
      }
      values[i] = value;
    }
    return values;
  }();
  return table;
}

}  // namespace

u32 Crc32(const void* data, std::size_t length, u32 seed) noexcept {
  const std::array<u32, 256>& table = Crc32Table();
  u32 crc = seed ^ 0xFFFFFFFFu;
  const auto* bytes = static_cast<const u8*>(data);
  for (std::size_t i = 0; i < length; ++i) {
    crc = table[(crc ^ bytes[i]) & 0xFFu] ^ (crc >> 8);
  }
  return crc ^ 0xFFFFFFFFu;
}

bool FileExists(const std::wstring& path) noexcept {
  if (path.empty()) {
    return false;
  }
  const DWORD attributes = GetFileAttributesW(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirectoryExists(const std::wstring& path) noexcept {
  if (path.empty()) {
    return false;
  }
  const DWORD attributes = GetFileAttributesW(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

u64 FileSize(const std::wstring& path) noexcept {
  WIN32_FILE_ATTRIBUTE_DATA data{};
  if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) == FALSE) {
    return 0;
  }
  ULARGE_INTEGER size{};
  size.LowPart = data.nFileSizeLow;
  size.HighPart = data.nFileSizeHigh;
  return size.QuadPart;
}

bool ReadFileAtMost(const std::wstring& path, u64 maxBytes, std::string& out,
                    bool* tooLarge) noexcept {
  out.clear();
  if (tooLarge != nullptr) {
    *tooLarge = false;
  }
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return false;
  }
  LARGE_INTEGER size{};
  if (GetFileSizeEx(file, &size) == FALSE) {
    CloseHandle(file);
    return false;
  }
  if (size.QuadPart < 0) {
    CloseHandle(file);
    return false;
  }
  const u64 fileSize = static_cast<u64>(size.QuadPart);
  if (fileSize > maxBytes) {
    if (tooLarge != nullptr) {
      *tooLarge = true;
    }
    CloseHandle(file);
    return false;
  }
  std::string buffer;
  buffer.resize(static_cast<std::size_t>(fileSize));
  std::size_t offset = 0;
  while (offset < buffer.size()) {
    DWORD read = 0;
    const DWORD chunk = static_cast<DWORD>(buffer.size() - offset);
    if (ReadFile(file, buffer.data() + offset, chunk, &read, nullptr) == FALSE) {
      CloseHandle(file);
      return false;
    }
    if (read == 0) {
      break;
    }
    offset += read;
  }
  buffer.resize(offset);
  CloseHandle(file);
  out.swap(buffer);
  return true;
}

bool WriteFileAll(const std::wstring& path, ByteSpan bytes) noexcept {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return false;
  }
  std::size_t offset = 0;
  while (offset < bytes.size()) {
    DWORD written = 0;
    const DWORD chunk = static_cast<DWORD>(bytes.size() - offset);
    if (WriteFile(file, bytes.data() + offset, chunk, &written, nullptr) == FALSE) {
      CloseHandle(file);
      return false;
    }
    offset += written;
  }
  FlushFileBuffers(file);
  CloseHandle(file);
  return true;
}

bool EnsureDirectory(const std::wstring& path) noexcept {
  if (path.empty()) {
    return false;
  }
  if (DirectoryExists(path)) {
    return true;
  }
  // 逐级创建（不用 std::filesystem：静态 CRT + 体积考虑）。
  std::wstring current = path;
  while (current.size() > 3 && (current.back() == L'\\' || current.back() == L'/')) {
    current.pop_back();
  }
  for (std::size_t i = 0; i < current.size(); ++i) {
    if (current[i] != L'\\' && current[i] != L'/') {
      continue;
    }
    if (i == 2 && current.size() > 2 && current[1] == L':') {
      continue;  // 盘符根（"C:\"）无需创建
    }
    const std::wstring sub = current.substr(0, i);
    if (!sub.empty()) {
      CreateDirectoryW(sub.c_str(), nullptr);
    }
  }
  CreateDirectoryW(current.c_str(), nullptr);
  return DirectoryExists(path);
}

bool IsDirectoryWritable(const std::wstring& path) noexcept {
  if (!DirectoryExists(path)) {
    return false;
  }
  wchar_t buffer[kMaxPathChars]{};
  _snwprintf_s(buffer, _countof(buffer), _TRUNCATE, L"%s\\.wtest-%lu", path.c_str(),
               GetCurrentProcessId());
  HANDLE file = CreateFileW(buffer, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return false;
  }
  CloseHandle(file);
  return true;
}

bool AtomicReplace(const std::wstring& tempPath, const std::wstring& targetPath) noexcept {
  for (int attempt = 0; attempt < kAtomicReplaceRetries; ++attempt) {
    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (FileExists(targetPath)) {
      flags |= MOVEFILE_REPLACE_EXISTING;
    }
    if (MoveFileExW(tempPath.c_str(), targetPath.c_str(),
                    flags) != FALSE) {
      return true;
    }
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ||
        error == ERROR_ACCESS_DENIED) {
      return false;
    }
    Sleep(kAtomicReplaceRetryDelayMs);
  }
  return false;
}

bool DeleteFileQuiet(const std::wstring& path) noexcept {
  if (!FileExists(path)) {
    return true;
  }
  return DeleteFileW(path.c_str()) != FALSE;
}

std::wstring MakeTempName(const wchar_t* prefix) noexcept {
  const unsigned counter = g_tempCounter.fetch_add(1) + 1;
  wchar_t buffer[128]{};
  _snwprintf_s(buffer, _countof(buffer), _TRUNCATE, L"%s%lu-%u", prefix != nullptr ? prefix : L"tmp-",
               GetCurrentProcessId(), counter);
  return std::wstring(buffer);
}

std::wstring ParentDirectory(const std::wstring& path) noexcept {
  const std::size_t position = path.find_last_of(L"\\/");
  if (position == std::wstring::npos) {
    return std::wstring();
  }
  if (position == 2 && path.size() > 2 && path[1] == L':') {
    return path.substr(0, 3);  // "C:\"
  }
  return path.substr(0, position);
}

std::wstring FileNamePart(const std::wstring& path) noexcept {
  const std::size_t position = path.find_last_of(L"\\/");
  if (position == std::wstring::npos) {
    return path;
  }
  return path.substr(position + 1);
}

std::wstring JoinPath(const std::wstring& base, const std::wstring& child) noexcept {
  if (base.empty()) {
    return child;
  }
  if (child.empty()) {
    return base;
  }
  std::wstring result = base;
  if (result.back() == L'\\' || result.back() == L'/') {
    result.pop_back();
  }
  if (child.front() == L'\\' || child.front() == L'/') {
    return result + child;
  }
  result.push_back(L'\\');
  result.append(child);
  return result;
}

std::wstring LowerExtension(const std::wstring& path) noexcept {
  const std::size_t position = path.find_last_of(L'.');
  if (position == std::wstring::npos) {
    return std::wstring();
  }
  const std::size_t separator = path.find_last_of(L"\\/");
  if (separator != std::wstring::npos && position < separator) {
    return std::wstring();
  }
  std::wstring extension = path.substr(position);
  for (wchar_t& ch : extension) {
    ch = static_cast<wchar_t>(towlower(ch));
  }
  return extension;
}

}  // namespace common
}  // namespace noadime
