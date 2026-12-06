// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_PATHS_H_
#define NOADIME_COMMON_PATHS_H_

#include <string>

#include "common/Types.h"

namespace noadime {
namespace common {

/// 全部运行时路径（ARCHITECTURE 9.1 / 9.2）。
///
/// 判定规则（Q-7）：
///   安装目录可写 → dataRoot = installDir（fallback = false）
///   否则 → `%LOCALAPPDATA%\NoAdIME`（fallback = true）
///   再失败 → `%TEMP%\NoAdIME`（fallback = true）
///   仍失败 → memoryOnly = true（不持久化，仅记日志）
/// 不做双路径合并。词典固定从 `installDir\dict` 读；`user.dict` 与 `data\` 随 dataRoot 走。
struct DataPaths {
  std::wstring installDir;
  std::wstring dataRoot;
  std::wstring dictDir;    // <installDir>\dict（只读词库，永远在安装目录）
  std::wstring dataDir;    // <dataRoot>\data
  std::wstring logDir;     // <dataRoot>\data\logs
  std::wstring logPath;    // <dataRoot>\data\logs\noadime.log
  std::wstring mainDict;   // <installDir>\dict\main.dict
  std::wstring schemeBin;  // <installDir>\dict\scheme.bin
  std::wstring dictNotes;  // <installDir>\dict\BUILD-NOTES.txt
  std::wstring userDict;   // <dataRoot>\dict\user.dict
  std::wstring userFreq;   // <dataRoot>\data\userfreq.bin
  std::wstring phrases;    // <dataRoot>\data\custom_phrases.txt
  std::wstring settings;   // <dataRoot>\data\settings.ini
  std::wstring buildVer;   // <installDir>\config\build.ver
  bool fallback = false;
  bool memoryOnly = false;
};

class Paths {
 public:
  /// 进程级缓存（首次调用时按 DLL/EXE 所在目录判定）。
  [[nodiscard]] static const DataPaths& Get() noexcept;

  /// 可注入的判定实现（单测使用：模拟不可写目录/回退失败）。
  /// `localAppDataOverride` / `tempOverride` 为空串时使用真实系统目录。
  [[nodiscard]] static DataPaths Resolve(const std::wstring& installDir,
                                         const std::wstring& localAppDataOverride,
                                         const std::wstring& tempOverride) noexcept;

  /// 取包含 `addressInModule` 的模块所在目录（DLL 与 EXE 通用）。
  [[nodiscard]] static std::wstring ModuleDir(const void* addressInModule) noexcept;

  [[nodiscard]] static std::wstring LocalAppData() noexcept;
  [[nodiscard]] static std::wstring TempDir() noexcept;

  /// 仅用于单测与安装器：重置进程级缓存。
  static void ResetCacheForTests() noexcept;
};

}  // namespace common

using common::DataPaths;
using common::Paths;

}  // namespace noadime

#endif  // NOADIME_COMMON_PATHS_H_
