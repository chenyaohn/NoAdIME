// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_FILEWATCHER_H_
#define NOADIME_CORE_FILEWATCHER_H_

#include <atomic>
#include <string>
#include <thread>

#include "common/Types.h"

namespace noadime {
namespace core {

using FileChangeCallback = void (*)(void* context);

/// 数据目录监视器（ARCHITECTURE 3.3 / 7.2）。
///
/// 双通道：
///   - `ReadDirectoryChangesW`（子树，覆盖 `data\` 与 `dict\`）+ 300 ms 防抖；
///   - 命名事件 `Global\NoAdIME.Reload`（导入工具 Set 后立即重载；创建失败时退回
///     `Local\` 前缀）。
///
/// 监听线程**不得**调用任何 TSF/UI API，只做快照换手与通知。
class FileWatcher {
 public:
  FileWatcher() noexcept = default;
  ~FileWatcher();

  FileWatcher(const FileWatcher&) = delete;
  FileWatcher& operator=(const FileWatcher&) = delete;

  [[nodiscard]] bool Start(const std::wstring& directory, FileChangeCallback callback,
                           void* context) noexcept;
  void Stop() noexcept;

  /// 手动触发一次通知（等价于命名事件被 Set）。
  void Notify() noexcept;

  [[nodiscard]] bool IsRunning() const noexcept { return m_running.load(); }

 private:
  void Loop() noexcept;
  void DrainChanges() noexcept;
  [[nodiscard]] bool IssueRead() noexcept;

  std::wstring m_directory;
  FileChangeCallback m_callback = nullptr;
  void* m_context = nullptr;
  std::thread m_worker;
  void* m_dirHandle = nullptr;
  void* m_changeEvent = nullptr;
  void* m_reloadEvent = nullptr;
  void* m_stopEvent = nullptr;
  void* m_overlapped = nullptr;  // OVERLAPPED*（必须活到 IO 完成）
  u8* m_buffer = nullptr;        // 变更缓冲
  std::atomic<bool> m_running{false};
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_FILEWATCHER_H_
