// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "common/Paths.h"

#include <windows.h>
#include <shlobj.h>

#include <mutex>

#include "common/FileUtil.h"
#include "common/Log.h"

namespace noadime {
namespace common {
namespace {

constexpr wchar_t kDataFolderName[] = L"NoAdIME";
constexpr wchar_t kDictDirName[] = L"dict";
constexpr wchar_t kDataDirName[] = L"data";
constexpr wchar_t kLogDirName[] = L"logs";
constexpr wchar_t kLogFileName[] = L"noadime.log";
constexpr wchar_t kMainDictName[] = L"main.dict";
constexpr wchar_t kSchemeName[] = L"scheme.bin";
constexpr wchar_t kDictNotesName[] = L"BUILD-NOTES.txt";
constexpr wchar_t kUserDictName[] = L"user.dict";
constexpr wchar_t kUserFreqName[] = L"userfreq.bin";
constexpr wchar_t kPhrasesName[] = L"custom_phrases.txt";
constexpr wchar_t kSettingsName[] = L"settings.ini";
constexpr wchar_t kBuildVerName[] = L"build.ver";

std::mutex g_cacheMutex;
DataPaths g_cache;
bool g_cacheValid = false;

/// 生成与 dataRoot 相关的派生路径。
void DeriveDataPaths(DataPaths& paths) noexcept {
  if (paths.dataRoot.empty()) {
    paths.memoryOnly = true;
    return;
  }
  paths.dataDir = JoinPath(paths.dataRoot, kDataDirName);
  paths.logDir = JoinPath(paths.dataDir, kLogDirName);
  paths.logPath = JoinPath(paths.logDir, kLogFileName);
  paths.userDict = JoinPath(JoinPath(paths.dataRoot, kDictDirName), kUserDictName);
  paths.userFreq = JoinPath(paths.dataDir, kUserFreqName);
  paths.phrases = JoinPath(paths.dataDir, kPhrasesName);
  paths.settings = JoinPath(paths.dataDir, kSettingsName);
}

}  // namespace

std::wstring Paths::ModuleDir(const void* addressInModule) noexcept {
  HMODULE module = nullptr;
  if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                             GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         reinterpret_cast<LPCWSTR>(addressInModule), &module) == FALSE) {
    return std::wstring();
  }
  wchar_t buffer[MAX_PATH * 4]{};
  const DWORD length = GetModuleFileNameW(module, buffer, static_cast<DWORD>(_countof(buffer)));
  if (length == 0 || length >= _countof(buffer)) {
    return std::wstring();
  }
  return ParentDirectory(std::wstring(buffer, length));
}

std::wstring Paths::LocalAppData() noexcept {
  PWSTR raw = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &raw)) &&
      raw != nullptr) {
    std::wstring result(raw);
    CoTaskMemFree(raw);
    return result;
  }
  if (raw != nullptr) {
    CoTaskMemFree(raw);
  }
  // 兜底：环境变量
  wchar_t buffer[MAX_PATH * 4]{};
  const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer,
                                               static_cast<DWORD>(_countof(buffer)));
  if (length > 0 && length < _countof(buffer)) {
    return std::wstring(buffer, length);
  }
  return std::wstring();
}

std::wstring Paths::TempDir() noexcept {
  wchar_t buffer[MAX_PATH * 4]{};
  const DWORD length = GetTempPathW(static_cast<DWORD>(_countof(buffer)), buffer);
  if (length == 0 || length >= _countof(buffer)) {
    return std::wstring();
  }
  std::wstring result(buffer, length);
  while (!result.empty() && (result.back() == L'\\' || result.back() == L'/')) {
    result.pop_back();
  }
  return result;
}

DataPaths Paths::Resolve(const std::wstring& installDir,
                         const std::wstring& localAppDataOverride,
                         const std::wstring& tempOverride) noexcept {
  DataPaths paths;
  paths.installDir = installDir;
  if (!installDir.empty()) {
    paths.dictDir = JoinPath(installDir, kDictDirName);
    paths.mainDict = JoinPath(paths.dictDir, kMainDictName);
    paths.schemeBin = JoinPath(paths.dictDir, kSchemeName);
    paths.dictNotes = JoinPath(paths.dictDir, kDictNotesName);
    paths.buildVer = JoinPath(JoinPath(installDir, L"config"), kBuildVerName);
  }

  // ① 安装目录可写（Q-7 唯一判定）
  if (!installDir.empty() && IsDirectoryWritable(installDir)) {
    paths.dataRoot = installDir;
    paths.fallback = false;
  } else {
    // ② %LOCALAPPDATA%\NoAdIME
    std::wstring base = localAppDataOverride.empty() ? LocalAppData() : localAppDataOverride;
    if (!base.empty()) {
      const std::wstring candidate = JoinPath(base, kDataFolderName);
      if (EnsureDirectory(candidate) && IsDirectoryWritable(candidate)) {
        paths.dataRoot = candidate;
        paths.fallback = true;
      }
    }
    // ③ %TEMP%\NoAdIME
    if (paths.dataRoot.empty()) {
      const std::wstring temp = tempOverride.empty() ? TempDir() : tempOverride;
      if (!temp.empty()) {
        const std::wstring candidate = JoinPath(temp, kDataFolderName);
        if (EnsureDirectory(candidate) && IsDirectoryWritable(candidate)) {
          paths.dataRoot = candidate;
          paths.fallback = true;
        }
      }
    }
    // ④ 内存模式
    if (paths.dataRoot.empty()) {
      paths.fallback = true;
      paths.memoryOnly = true;
    }
  }

  DeriveDataPaths(paths);
  if (!paths.memoryOnly) {
    (void)EnsureDirectory(paths.dataDir);
    (void)EnsureDirectory(paths.logDir);
    (void)EnsureDirectory(JoinPath(paths.dataRoot, kDictDirName));
  }
  return paths;
}

const DataPaths& Paths::Get() noexcept {
  std::lock_guard<std::mutex> lock(g_cacheMutex);
  if (!g_cacheValid) {
    const std::wstring installDir = ModuleDir(reinterpret_cast<const void*>(&Paths::Get));
    g_cache = Resolve(installDir, std::wstring(), std::wstring());
    g_cacheValid = true;
    // N-21：回退路径必须明确记录
    Logger::Instance().SetLogPath(g_cache.logPath);
    Logger::Instance().WriteInt(LogLevel::Info, "paths", 0, ErrorCode::Ok, "data root resolved",
                                "fallback", g_cache.fallback ? 1 : 0);
    if (g_cache.memoryOnly) {
      Logger::Instance().WriteInt(LogLevel::Warn, "paths", 0, ErrorCode::PermissionDenied,
                                  "no writable data root, running in memory mode", "fallback", 1);
    }
  }
  return g_cache;
}

void Paths::ResetCacheForTests() noexcept {
  std::lock_guard<std::mutex> lock(g_cacheMutex);
  g_cacheValid = false;
  g_cache = DataPaths{};
}

}  // namespace common
}  // namespace noadime
