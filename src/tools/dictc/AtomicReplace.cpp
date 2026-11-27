// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tools/dictc/AtomicReplace.h"

#include <windows.h>

#include "common/FileUtil.h"
#include "common/Log.h"
#include "core/dict/DictFile.h"

namespace noadime {
namespace tools {

ErrorCode AtomicReplace::Commit(const std::wstring& targetPath, ByteSpan bytes,
                                const std::wstring& tempDir) noexcept {
  if (targetPath.empty()) {
    return ErrorCode::Usage;
  }
  const std::wstring directory =
      tempDir.empty() ? ParentDirectory(targetPath) : tempDir;
  if (!EnsureDirectory(directory)) {
    NA_LOG_EP(ErrorCode::PermissionDenied, "cannot create temp directory", directory.c_str());
    return ErrorCode::PermissionDenied;
  }

  const std::wstring tempPath = JoinPath(directory, MakeTempName(L"noadime-import-"));
  if (!WriteFileAll(tempPath, bytes)) {
    NA_LOG_EP(ErrorCode::AtomicReplaceFailed, "cannot write temp dictionary", tempPath.c_str());
    (void)DeleteFileQuiet(tempPath);
    return ErrorCode::AtomicReplaceFailed;
  }

  // 自检：能打开 + 头尾 CRC + 抽样回读。不自检就替换等于把损坏文件推给用户。
  {
    core::DictFile probe;
    if (!probe.Open(tempPath) || !probe.SelfCheck(32)) {
      NA_LOG_EP(ErrorCode::CompileFailed, "compiled dictionary self-check failed",
                tempPath.c_str());
      probe.Close();
      (void)DeleteFileQuiet(tempPath);
      return ErrorCode::CompileFailed;
    }
    probe.Close();
  }

  if (!common::AtomicReplace(tempPath, targetPath)) {
    NA_LOG_EP(ErrorCode::AtomicReplaceFailed, "atomic replace failed", targetPath.c_str());
    (void)DeleteFileQuiet(tempPath);
    return ErrorCode::AtomicReplaceFailed;
  }
  NotifyReload();
  return ErrorCode::Ok;
}

void AtomicReplace::NotifyReload() noexcept {
  HANDLE event = ::OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Global\\NoAdIME.Reload");
  if (event == nullptr) {
    event = ::OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Local\\NoAdIME.Reload");
  }
  if (event == nullptr) {
    // 没有运行中的实例是正常情况（用户可能先在命令行导入）。
    return;
  }
  ::SetEvent(event);
  ::CloseHandle(event);
}

}  // namespace tools
}  // namespace noadime
