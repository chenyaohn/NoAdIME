// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/engine/EngineHost.h"

#include "common/Log.h"

namespace noadime {
namespace core {

EngineHost& EngineHost::Instance() noexcept {
  static EngineHost instance;
  return instance;
}

EngineHost::~EngineHost() noexcept { Shutdown(); }

void EngineHost::LoadLocked(ReloadCause cause) noexcept {
  if (m_paths.installDir.empty()) {
    m_paths = common::Paths::Get();
  }

  // 方案表：只在无效时尝试加载（scheme.bin 不随用户操作变化）
  if (!m_scheme.IsValid() && !m_paths.schemeBin.empty()) {
    if (m_scheme.Open(m_paths.schemeBin)) {
      NA_LOG_IC(ErrorCode::Ok, "scheme loaded", "count",
                static_cast<long long>(m_scheme.SyllableCount()));
    }
  }

  // 词典快照（main 必需，user 可选）
  auto snapshot = std::make_shared<DictSnapshot>();
  bool snapshotOk = false;
  if (!m_paths.mainDict.empty()) {
    snapshotOk = snapshot->Open(m_paths.mainDict, m_paths.userDict);
  }
  if (!snapshotOk) {
    NA_LOG_EP(ErrorCode::DictCorrupt, "main.dict unavailable, degraded to empty candidates",
              m_paths.mainDict.c_str());
    snapshot.reset();
  }

  // 短语（整文件拒绝；失败保留上一份可用配置）
  PhrasePtr newPhrases;
  if (!m_paths.phrases.empty()) {
    const PhraseLoadResult loaded = PhraseStore::Load(m_paths.phrases);
    if (loaded.code == ErrorCode::Ok && loaded.table) {
      newPhrases = loaded.table;
      NA_LOG_IC(ErrorCode::Ok, "phrases loaded", "count",
                static_cast<long long>(newPhrases->Count()));
    } else if (loaded.code == ErrorCode::FileNotFound) {
      (void)PhraseStore::WriteTemplate(m_paths.phrases);
    } else {
      NA_LOG_EC(ErrorCode::PhraseCorrupt, "phrases rejected, keeping previous table", "line",
                static_cast<long long>(loaded.line));
    }
  }

  {
    std::lock_guard<std::mutex> lock(m_swapMutex);
    if (snapshot) {
      m_dict = std::move(snapshot);
    }
    if (newPhrases) {
      m_phrases = std::move(newPhrases);
    } else if (!m_phrases) {
      m_phrases = std::make_shared<const PhraseTable>();
    }
  }

  if (!m_userFreq) {
    m_userFreq = std::make_unique<UserFreqStore>();
    (void)m_userFreq->Open(m_paths.userFreq);
  }

  NA_LOG_IC(ErrorCode::Ok, "engine loaded", "count", static_cast<long long>(cause));
}

void EngineHost::StartWatcherLocked() noexcept {
  if (m_watcher || m_paths.memoryOnly || m_paths.dataRoot.empty()) {
    return;
  }
  m_watcher = std::make_unique<FileWatcher>();
  if (!m_watcher->Start(m_paths.dataRoot, &EngineHost::OnWatchNotify, this)) {
    m_watcher.reset();
  }
}

void EngineHost::OnWatchNotify(void* context) noexcept {
  auto* host = static_cast<EngineHost*>(context);
  if (host == nullptr) {
    return;
  }
  (void)host->ReloadAll(ReloadCause::Import);
}

bool EngineHost::EnsureLoaded() noexcept {
  if (m_loaded.load(std::memory_order_acquire)) {
    return true;
  }
  std::lock_guard<std::mutex> lock(m_loadMutex);
  if (m_loaded.load(std::memory_order_acquire)) {
    return true;
  }
  LoadLocked(ReloadCause::Initial);
  StartWatcherLocked();
  m_loaded.store(true, std::memory_order_release);
  return true;
}

DictSnapshotPtr EngineHost::Snapshot() const noexcept {
  std::lock_guard<std::mutex> lock(m_swapMutex);
  return m_dict;
}

bool EngineHost::SetPathsForTools(const common::DataPaths& paths) noexcept {
  std::lock_guard<std::mutex> lock(m_loadMutex);
  if (m_loaded.load(std::memory_order_acquire)) {
    return false;  // 已加载：拒绝运行期换库
  }
  m_paths = paths;
  return true;
}

PhrasePtr EngineHost::Phrases() const noexcept {
  std::lock_guard<std::mutex> lock(m_swapMutex);
  return m_phrases;
}

UserFreqStore& EngineHost::UserFreq() noexcept {
  if (!m_userFreq) {
    std::lock_guard<std::mutex> lock(m_loadMutex);
    if (!m_userFreq) {
      if (m_paths.installDir.empty()) {
        m_paths = common::Paths::Get();
      }
      m_userFreq = std::make_unique<UserFreqStore>();
      (void)m_userFreq->Open(m_paths.userFreq);
    }
  }
  return *m_userFreq;
}

bool EngineHost::ReloadAll(ReloadCause cause) noexcept {
  // 监听线程调用：不得触碰 TSF/UI（3.1 规则 4）
  std::lock_guard<std::mutex> lock(m_loadMutex);
  if (!m_loaded.load(std::memory_order_acquire)) {
    return false;
  }
  LoadLocked(cause);
  NA_LOG_IC(ErrorCode::Ok, "reload completed", "count", static_cast<long long>(cause));
  return true;
}

void EngineHost::OnTipActivated() noexcept {
  m_tipRefs.fetch_add(1, std::memory_order_acq_rel);
  std::lock_guard<std::mutex> lock(m_loadMutex);
  if (m_loaded.load(std::memory_order_acquire)) {
    StartWatcherLocked();
  }
}

void EngineHost::OnTipDeactivated() noexcept {
  const int previous = m_tipRefs.fetch_sub(1, std::memory_order_acq_rel);
  if (previous > 1) {
    return;
  }
  // 引用计数归零：落盘用户词频并停掉监听线程（内存与句柄预算）
  if (m_userFreq) {
    m_userFreq->FlushNow();
  }
  // 注意：必须先交出所有权再 Stop()，否则监听线程若正卡在
  // ReloadAll() 的 m_loadMutex 上，join 会与持锁线程互等（死锁）。
  std::unique_ptr<FileWatcher> watcher;
  {
    std::lock_guard<std::mutex> lock(m_loadMutex);
    watcher = std::move(m_watcher);
  }
  if (watcher) {
    watcher->Stop();
  }
}

void EngineHost::Shutdown() noexcept {
  std::unique_ptr<FileWatcher> watcher;
  {
    std::lock_guard<std::mutex> lock(m_loadMutex);
    watcher = std::move(m_watcher);
  }
  if (watcher) {
    watcher->Stop();
  }
  if (m_userFreq) {
    m_userFreq->FlushNow();
    m_userFreq.reset();
  }
  std::lock_guard<std::mutex> lock(m_swapMutex);
  m_dict.reset();
  m_phrases.reset();
  m_scheme.Close();
}

}  // namespace core
}  // namespace noadime
