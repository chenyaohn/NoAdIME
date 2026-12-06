// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// `noadime-reg-<arch>` 入口（12.7 / 2.6）。
//
// 子命令：register --dir <安装目录> / unregister / verify --dir <安装目录>
// 退出码：0 成功 · 1 用法 · 20 路径非法 · 21 注册失败 · 22 无管理员权限 · 23 文件操作失败

// windows.h 必须最先包含：WIN32_LEAN_AND_MEAN 下 shellapi.h / shlobj.h 依赖
// 它先声明的 HWND / HKEY / 基础类型，否则会在 SDK 头里报"缺少类型说明符"。
#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>

#include <cstdio>
#include <string>

#include "common/ErrorCode.h"
#include "common/Log.h"
#include "common/Paths.h"
#include "tools/reghelper/Registrar.h"

namespace {

/// 本模块内静态对象地址（用于取 EXE 所在目录）。
const char kModuleAnchor = 0;

int Fail(noadime::ErrorCode code, const char* message) noexcept {
  std::fprintf(stderr, "error: %s (%s)\n", message, noadime::ErrorCodeName(code));
  std::fflush(stderr);
  NA_LOG_E(code, message);
  return static_cast<int>(code);
}

void PrintUsage() noexcept {
  std::fputs(
      "usage:\n"
      "  noadime-reg register --dir <install-dir>\n"
      "  noadime-reg unregister\n"
      "  noadime-reg verify --dir <install-dir>\n",
      stderr);
}

bool IsElevated() noexcept {
  HANDLE token = nullptr;
  if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token) == FALSE) {
    return false;
  }
  TOKEN_ELEVATION elevation{};
  DWORD returned = 0;
  const BOOL ok = ::GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation),
                                        &returned);
  ::CloseHandle(token);
  return ok != FALSE && elevation.TokenIsElevated != 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  const noadime::common::DataPaths& paths = noadime::common::Paths::Get();
  noadime::Logger::Instance().SetLogPath(paths.logPath);
  noadime::Logger::Instance().SetMinLevel(noadime::LogLevel::Warn);

  if (argc < 2) {
    PrintUsage();
    return static_cast<int>(noadime::ErrorCode::Usage);
  }
  const std::wstring command = argv[1];
  std::wstring installDir;
  for (int i = 2; i + 1 < argc; ++i) {
    if (::_wcsicmp(argv[i], L"--dir") == 0) {
      installDir = argv[i + 1];
      ++i;
    }
  }

  if (command == L"unregister") {
    // 注销不要求管理员之外的路径参数。
    if (!IsElevated()) {
      return Fail(noadime::ErrorCode::InstallNoAdmin, "administrator rights required");
    }
    const noadime::ErrorCode code = noadime::reghelper::Registrar::Unregister();
    if (code != noadime::ErrorCode::Ok) {
      return Fail(code, "unregister failed");
    }
    std::printf("unregister ok\n");
    return 0;
  }

  if (command == L"register" || command == L"verify") {
    // verify 只读 HKLM/TSF 状态；普通用户也应能执行诊断。
    if (command == L"register" && !IsElevated()) {
      return Fail(noadime::ErrorCode::InstallNoAdmin, "administrator rights required");
    }
    if (installDir.empty()) {
      // 未指定时用本 EXE 所在目录（安装后与 DLL 同级）。
      installDir = noadime::Paths::ModuleDir(&kModuleAnchor);
    }
    if (installDir.size() > 200) {
      return Fail(noadime::ErrorCode::InstallBadPath, "install path longer than 200 characters");
    }
    noadime::ErrorCode code = noadime::ErrorCode::Ok;
    if (command == L"register") {
      code = noadime::reghelper::Registrar::Register(installDir);
      if (code == noadime::ErrorCode::Ok) {
        code = noadime::reghelper::Registrar::Verify(installDir);
      }
      if (code != noadime::ErrorCode::Ok) {
        return Fail(code, "register failed (rolled back)");
      }
      std::printf("register ok\n");
      return 0;
    }
    code = noadime::reghelper::Registrar::Verify(installDir);
    if (code != noadime::ErrorCode::Ok) {
      return Fail(code, "verify failed");
    }
    std::printf("verify ok\n");
    return 0;
  }

  PrintUsage();
  return static_cast<int>(noadime::ErrorCode::Usage);
}
