// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tsf/Registration.h"

#include <string>

#include "common/FileUtil.h"
#include "common/Log.h"
#include "common/Paths.h"

namespace noadime {
namespace tsf {
namespace {

/// 模块内静态对象地址（避免"函数指针 → void*"的非标准转换）。
const char kModuleAnchor = 0;

/// 本模块所在目录（DLL 自身位置）。
std::wstring ModuleDirectory() noexcept {
  return Paths::ModuleDir(&kModuleAnchor);
}

/// 位宽后缀：x64 → `-x64`，x86 → `-x86`（产物命名见 2.6）。
const wchar_t* ArchSuffix() noexcept {
#if defined(_M_X64) || defined(_M_ARM64)
  return L"-x64";
#else
  return L"-x86";
#endif
}

/// 以退出码判定的简单进程调用（`CreateProcessW` + `WaitForSingleObject`）。
bool RunAndWait(const std::wstring& commandLine, DWORD* exitCode) noexcept {
  if (exitCode != nullptr) {
    *exitCode = static_cast<DWORD>(-1);
  }
  std::wstring mutableCmd = commandLine;
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  if (::CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process) == FALSE) {
    return false;
  }
  ::WaitForSingleObject(process.hProcess, INFINITE);
  DWORD code = 0;
  if (::GetExitCodeProcess(process.hProcess, &code) != FALSE && exitCode != nullptr) {
    *exitCode = code;
  }
  ::CloseHandle(process.hThread);
  ::CloseHandle(process.hProcess);
  return true;
}

}  // namespace

HRESULT RegisterViaHelper(bool unregister) noexcept {
  const std::wstring dir = ModuleDirectory();
  const std::wstring helper =
      JoinPath(dir, std::wstring(L"noadime-reg") + ArchSuffix() + L".exe");
  if (!FileExists(helper)) {
    NA_LOG_EP(ErrorCode::InstallRegisterFailed, "registration helper missing", helper.c_str());
    return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
  }
  std::wstring commandLine = L"\"" + helper + L"\" " + (unregister ? L"unregister" : L"register") +
                             L" --dir \"" + dir + L"\"";
  DWORD exitCode = static_cast<DWORD>(-1);
  if (!RunAndWait(commandLine, &exitCode)) {
    NA_LOG_EP(ErrorCode::InstallRegisterFailed, "registration helper launch failed",
              helper.c_str());
    return HRESULT_FROM_WIN32(::GetLastError());
  }
  if (exitCode != 0) {
    NA_LOG_EC(ErrorCode::InstallRegisterFailed, "registration helper returned non-zero", "code",
              static_cast<long long>(exitCode));
    return E_FAIL;
  }
  return S_OK;
}

}  // namespace tsf
}  // namespace noadime
