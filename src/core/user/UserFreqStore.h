// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_USERFREQSTORE_H_
#define NOADIME_CORE_USERFREQSTORE_H_

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "common/Types.h"
#include "core/dict/DictFormat.h"

namespace noadime {
namespace core {

/// 用户词条视图（13.2）。`text` 指向 store 内部的稳定文本池。
struct UserWord {
  u64 wordHash = 0;
  u32 weight = 0;
  const char* text = nullptr;
  u32 textLen = 0;
};

struct UserWordSpan {
  const UserWord* data = nullptr;
  u32 count = 0;

  [[nodiscard]] bool empty() const noexcept { return data == nullptr || count == 0; }
};

/// 用户词频存储（D5 / 4.5 / Q-3）。
///
/// 设计要点：
///  - 独立文件 `data/userfreq.bin`，与词库完全解耦（F-30）；
///  - 按 `code_hash` 分块、块内按权重降序，一次二分即可取出"该编码下用户选过的全部词"；
///  - 记录保存词条**文本**，词典升级后用户词仍可上屏；
///  - 上限 10 万条 + LRU 批量淘汰 5%；
///  - 写入走"临时文件 + 原子替换"，损坏则备份 + 空表降级（E-05）。
class UserFreqStore {
 public:
  UserFreqStore() noexcept = default;
  ~UserFreqStore();

  UserFreqStore(const UserFreqStore&) = delete;
  UserFreqStore& operator=(const UserFreqStore&) = delete;

  [[nodiscard]] bool Open(const std::wstring& path) noexcept;
  void Close() noexcept;

  [[nodiscard]] UserWordSpan LookupByCode(u64 codeHash) noexcept;

  /// 提升权重（未命中则追加）。命中上限时先按 LRU 淘汰 5%。
  void Bump(u64 codeHash, StringView word) noexcept;

  /// 请求后台落盘（距上次写 > 3 s 才真正写）。
  void FlushAsync() noexcept;

  /// 同步落盘（Deactivate、测试与析构使用）。
  void FlushNow() noexcept;

  [[nodiscard]] bool IsDegraded() const noexcept { return m_degraded; }
  [[nodiscard]] u32 EntryCount() const noexcept;
  [[nodiscard]] u32 CodeCount() const noexcept;

  /// 用户词频的键哈希（与查询侧必须一致）。
  [[nodiscard]] static u64 HashCode(StringView letters) noexcept;

  [[nodiscard]] const std::wstring& Path() const noexcept { return m_path; }

 private:
  struct Record {
    u64 wordHash = 0;
    u32 weight = 0;
    u32 lastUsed = 0;
    std::string text;
  };

  struct CodeNode {
    std::vector<Record> records;
    std::unique_ptr<std::vector<UserWord>> view;  // 惰性构建，构建后地址稳定
    bool dirty = true;
  };

  [[nodiscard]] bool LoadFromFile() noexcept;
  void SerializeTo(std::string& out) const noexcept;
  void EvictIfNeeded() noexcept;
  void WorkerLoop() noexcept;
  void StopWorker() noexcept;
  void RebuildView(CodeNode& node) noexcept;
  [[nodiscard]] u32 CountEntriesLocked() const noexcept;

  std::wstring m_path;
  mutable std::mutex m_mutex;
  std::unordered_map<u64, CodeNode> m_nodes;
  std::deque<std::string> m_arena;  // 稳定地址的文本池（视图指向此处）
  std::vector<std::unique_ptr<std::vector<UserWord>>> m_retiredViews;
  u32 m_lastUsedCounter = 0;
  bool m_dirty = false;
  bool m_degraded = false;
  u64 m_lastWriteMs = 0;

  std::thread m_worker;
  std::condition_variable m_cv;
  bool m_stopRequested = false;
  bool m_flushRequested = false;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_USERFREQSTORE_H_
