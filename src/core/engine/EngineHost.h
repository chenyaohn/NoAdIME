// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_ENGINEHOST_H_
#define NOADIME_CORE_ENGINEHOST_H_

#include <atomic>
#include <memory>
#include <mutex>

#include "common/Paths.h"
#include "common/Types.h"
#include "core/dict/DictSnapshot.h"
#include "core/engine/FileWatcher.h"
#include "core/phrase/PhraseStore.h"
#include "core/pinyin/SchemeTables.h"
#include "core/user/UserFreqStore.h"

namespace noadime {
namespace core {

/// 重载原因（仅用于日志，不改变行为）。
enum class ReloadCause : int {
  Initial = 0,
  Import = 1,
  Phrases = 2,
  Manual = 3,
};

/// 进程级引擎单例（D1：静态链接进 TSF DLL，每宿主进程一份）。
///
/// 线程模型（3.1）：
///   - `m_dict` / `m_phrases` 是不可变快照，`shared_ptr` 原子换手，查询侧零锁；
///   - 换手只在 `m_swapMutex` 内做指针赋值；
///   - 文件监听线程只做重载与换手，不碰 TSF/UI。
class EngineHost {
 public:
  [[nodiscard]] static EngineHost& Instance() noexcept;

  /// 惰性加载：首次调用完成路径判定 + mmap(main/user) + scheme 读取 + 短语 + 用户词频。
  /// 失败降级为空快照（输入仍可用，只是无候选）。
  [[nodiscard]] bool EnsureLoaded() noexcept;

  [[nodiscard]] DictSnapshotPtr Snapshot() const noexcept;
  [[nodiscard]] PhrasePtr Phrases() const noexcept;
  [[nodiscard]] const SchemeTables& Scheme() const noexcept { return m_scheme; }
  [[nodiscard]] UserFreqStore& UserFreq() noexcept;
  [[nodiscard]] const common::DataPaths& DataPathsRef() const noexcept { return m_paths; }

  /// **仅开发期测量工具使用**（`tools/bench`）：在首次 `EnsureLoaded()` 之前指定路径。
  ///
  /// 生产路径**从不**调用它：TSF DLL 里的 `EngineHost` 永远用 `Paths::Get()` 判定路径，
  /// 而 `Paths::Get()` 只认 exe 同级目录。之所以留这个缝，是为了让 bench 能对着
  /// 任意路径下的真实 `main.dict` 跑**同一份生产代码**（`EnsureLoaded` + `QueryService`），
  /// 而不是另写一条"专供测量"的查询路径——后者量出来的数没有意义。
  ///
  /// 已经加载过则返回 false：不允许运行期换库，避免与热重载/查询并发撞车。
  [[nodiscard]] bool SetPathsForTools(const common::DataPaths& paths) noexcept;

  /// 监听线程调用：重新 mmap + 重新解析短语 + 原子换手（查询零停机）。
  [[nodiscard]] bool ReloadAll(ReloadCause cause) noexcept;

  void OnTipActivated() noexcept;
  void OnTipDeactivated() noexcept;

  void Shutdown() noexcept;

  EngineHost(const EngineHost&) = delete;
  EngineHost& operator=(const EngineHost&) = delete;

 private:
  EngineHost() noexcept = default;
  ~EngineHost() noexcept;

  void LoadLocked(ReloadCause cause) noexcept;
  void StartWatcherLocked() noexcept;
  static void OnWatchNotify(void* context) noexcept;

  mutable std::mutex m_swapMutex;
  std::mutex m_loadMutex;
  DictSnapshotPtr m_dict;
  PhrasePtr m_phrases;
  SchemeTables m_scheme;  // 方案表不含用户可改数据：首次加载后不再重载
  std::unique_ptr<UserFreqStore> m_userFreq;
  std::unique_ptr<FileWatcher> m_watcher;
  std::atomic<int> m_tipRefs{0};
  std::atomic<bool> m_loaded{false};
  common::DataPaths m_paths;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_ENGINEHOST_H_
