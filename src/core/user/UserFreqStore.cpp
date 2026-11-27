// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/user/UserFreqStore.h"

// 损坏备份用 MoveFileExW / MOVEFILE_REPLACE_EXISTING（E-05），需 windows.h。
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstring>

#include "common/Constants.h"
#include "common/FileUtil.h"
#include "common/Hash.h"
#include "common/Log.h"
#include "common/Time.h"
#include "common/Utf.h"

namespace noadime {
namespace core {
namespace {

constexpr u32 kMaxTextBytes = 255;

}  // namespace

UserFreqStore::~UserFreqStore() {
  StopWorker();
  FlushNow();
}

u64 UserFreqStore::HashCode(StringView letters) noexcept { return Fnv1a64(letters); }

void UserFreqStore::StopWorker() noexcept {
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_worker.joinable()) {
      return;
    }
    m_stopRequested = true;
  }
  m_cv.notify_all();
  if (m_worker.joinable()) {
    m_worker.join();
  }
}

void UserFreqStore::WorkerLoop() noexcept {
  std::unique_lock<std::mutex> lock(m_mutex);
  while (!m_stopRequested) {
    m_cv.wait_for(lock, std::chrono::milliseconds(500));
    if (m_stopRequested) {
      break;
    }
    if (!m_dirty) {
      continue;
    }
    const u64 now = NowMonotonicMs();
    if (now < m_lastWriteMs + kUserFreqFlushDelayMs && !m_flushRequested) {
      continue;
    }
    lock.unlock();
    FlushNow();
    lock.lock();
    m_flushRequested = false;
  }
}

bool UserFreqStore::Open(const std::wstring& path) noexcept {
  StopWorker();
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_nodes.clear();
    m_arena.clear();
    m_retiredViews.clear();
    m_lastUsedCounter = 0;
    m_dirty = false;
    m_degraded = false;
    m_flushRequested = false;
    m_stopRequested = false;
  }
  m_path = path;
  if (!path.empty()) {
    (void)EnsureDirectory(ParentDirectory(path));
  }

  if (FileExists(path) && !LoadFromFile()) {
    // E-05：损坏 → 备份 + 空表降级（排序退化但输入正常）
    const std::wstring backup = path + L".corrupt-" + std::to_wstring(NowUnixMs());
    MoveFileExW(path.c_str(), backup.c_str(), MOVEFILE_REPLACE_EXISTING);
    std::lock_guard<std::mutex> lock(m_mutex);
    m_degraded = true;
    NA_LOG_EP(ErrorCode::UserFreqCorrupt, "userfreq corrupt, backed up", backup.c_str());
  }

  m_lastWriteMs = NowMonotonicMs();
  m_worker = std::thread(&UserFreqStore::WorkerLoop, this);
  return true;
}

void UserFreqStore::Close() noexcept {
  StopWorker();
  FlushNow();
  std::lock_guard<std::mutex> lock(m_mutex);
  m_nodes.clear();
  m_arena.clear();
  m_retiredViews.clear();
}

bool UserFreqStore::LoadFromFile() noexcept {
  std::string bytes;
  if (!ReadFileAtMost(m_path, 16ull * 1024ull * 1024ull, bytes, nullptr)) {
    return false;
  }
  if (bytes.size() < kUserFreqHeaderSize) {
    return false;
  }
  const ByteSpan view(reinterpret_cast<const u8*>(bytes.data()), bytes.size());
  UserFreqHeader header{};
  if (!ReadPod<UserFreqHeader>(view, 0, header)) {
    return false;
  }
  if (std::memcmp(header.magic, kUserFreqMagic, sizeof(kUserFreqMagic)) != 0) {
    return false;
  }
  if (header.verMajor != kUserFreqVersionMajor) {
    return false;
  }
  // CRC 覆盖 [40, fileSize)
  if (bytes.size() > 40) {
    const u32 crc = Crc32(bytes.data() + 40, bytes.size() - 40);
    if (crc != header.payloadCrc32) {
      return false;
    }
  }
  if (header.dirCount > kUserFreqMaxEntries || header.entryCount > kUserFreqMaxEntries) {
    return false;
  }
  if (!(static_cast<std::size_t>(header.dirOff) <= bytes.size() &&
        static_cast<std::size_t>(header.dirCount) * sizeof(UserFreqDirEntry) <=
            bytes.size() - header.dirOff)) {
    return false;
  }

  std::lock_guard<std::mutex> lock(m_mutex);
  u32 counter = 0;
  for (u32 i = 0; i < header.dirCount; ++i) {
    UserFreqDirEntry dir{};
    if (!ReadPod<UserFreqDirEntry>(view,
                                   header.dirOff +
                                       static_cast<std::size_t>(i) * sizeof(UserFreqDirEntry),
                                   dir)) {
      return false;
    }
    CodeNode node;
    node.records.reserve(dir.recCount);
    for (u32 j = 0; j < dir.recCount; ++j) {
      UserFreqRecord record{};
      const std::size_t recordOffset =
          static_cast<std::size_t>(dir.recOff) + static_cast<std::size_t>(j) * sizeof(UserFreqRecord);
      if (!ReadPod<UserFreqRecord>(view, recordOffset, record)) {
        return false;
      }
      if (record.textOff >= bytes.size()) {
        return false;
      }
      const u8 length = static_cast<u8>(bytes[record.textOff]);
      if (record.textOff + 1u + length > bytes.size()) {
        return false;
      }
      Record loaded;
      loaded.wordHash = record.wordHash;
      loaded.weight = record.weight;
      loaded.lastUsed = record.lastUsed;
      loaded.text.assign(bytes.data() + record.textOff + 1, length);
      counter = std::max(counter, record.lastUsed);
      node.records.push_back(std::move(loaded));
    }
    m_nodes.emplace(dir.codeHash, std::move(node));
  }
  m_lastUsedCounter = counter;
  return true;
}

UserWordSpan UserFreqStore::LookupByCode(u64 codeHash) noexcept {
  std::lock_guard<std::mutex> lock(m_mutex);
  const auto found = m_nodes.find(codeHash);
  if (found == m_nodes.end()) {
    return UserWordSpan{};
  }
  CodeNode& node = found->second;
  if (node.dirty || node.view == nullptr) {
    RebuildView(node);
  }
  if (node.view == nullptr || node.view->empty()) {
    return UserWordSpan{};
  }
  UserWordSpan span{};
  span.data = node.view->data();
  span.count = static_cast<u32>(node.view->size());
  return span;
}

void UserFreqStore::RebuildView(CodeNode& node) noexcept {
  // 旧视图进入 retired 列表，保证已返回的 span 仍然有效。
  if (node.view != nullptr) {
    m_retiredViews.push_back(std::move(node.view));
  }
  auto fresh = std::make_unique<std::vector<UserWord>>();
  fresh->reserve(node.records.size());
  for (Record& record : node.records) {
    UserWord word;
    word.wordHash = record.wordHash;
    word.weight = record.weight;
    word.text = record.text.data();
    word.textLen = static_cast<u32>(record.text.size());
    fresh->push_back(word);
  }
  node.view = std::move(fresh);
  node.dirty = false;
}

void UserFreqStore::Bump(u64 codeHash, StringView word) noexcept {
  if (word.empty() || word.size() > kMaxTextBytes) {
    return;
  }
  std::lock_guard<std::mutex> lock(m_mutex);
  if (CountEntriesLocked() >= static_cast<u32>(kUserFreqMaxEntries)) {
    EvictIfNeeded();
  }
  CodeNode& node = m_nodes[codeHash];
  node.dirty = true;
  ++m_lastUsedCounter;
  const u64 wordHash = Fnv1a64(word);
  for (Record& record : node.records) {
    if (record.wordHash == wordHash) {
      const u64 bumped = static_cast<u64>(record.weight) + kUserFreqBumpDelta;
      record.weight = bumped > kMaxWeight ? kMaxWeight : static_cast<u32>(bumped);
      record.lastUsed = m_lastUsedCounter;
      m_dirty = true;
      return;
    }
  }
  Record record;
  record.wordHash = wordHash;
  record.weight = kUserFreqBumpDelta;
  record.lastUsed = m_lastUsedCounter;
  record.text.assign(word.data(), word.size());
  node.records.push_back(std::move(record));
  node.dirty = true;
  m_dirty = true;
}

void UserFreqStore::EvictIfNeeded() noexcept {
  struct Item {
    u32 lastUsed;
    u64 codeHash;
    std::size_t index;
  };
  std::vector<Item> items;
  u32 total = 0;
  for (const auto& [codeHash, node] : m_nodes) {
    total += static_cast<u32>(node.records.size());
    for (std::size_t i = 0; i < node.records.size(); ++i) {
      items.push_back(Item{node.records[i].lastUsed, codeHash, i});
    }
  }
  if (total < static_cast<u32>(kUserFreqMaxEntries)) {
    return;
  }
  const std::size_t evictCount = static_cast<std::size_t>(
      std::max(1, kUserFreqMaxEntries * kUserFreqEvictPercent / 100));
  if (items.size() <= evictCount) {
    return;
  }
  std::partial_sort(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(evictCount),
                    items.end(), [](const Item& left, const Item& right) noexcept {
                      return left.lastUsed < right.lastUsed;
                    });

  std::unordered_map<u64, std::vector<std::size_t>> removals;
  for (std::size_t i = 0; i < evictCount; ++i) {
    removals[items[i].codeHash].push_back(items[i].index);
  }
  for (auto& [codeHash, indices] : removals) {
    auto nodeIt = m_nodes.find(codeHash);
    if (nodeIt == m_nodes.end()) {
      continue;
    }
    std::vector<Record>& records = nodeIt->second.records;
    std::sort(indices.rbegin(), indices.rend());
    for (const std::size_t index : indices) {
      if (index < records.size()) {
        records.erase(records.begin() + static_cast<std::ptrdiff_t>(index));
      }
    }
    nodeIt->second.dirty = true;
    if (records.empty()) {
      m_nodes.erase(nodeIt);
    }
  }
  m_dirty = true;
  NA_LOG_EC(ErrorCode::Ok, "userfreq lru evicted", "count", static_cast<long long>(evictCount));
}

void UserFreqStore::SerializeTo(std::string& out) const noexcept {
  // Dir 按 codeHash 升序；块内按 weight 降序（稳定）。
  std::vector<u64> codes;
  codes.reserve(m_nodes.size());
  u32 entryCount = 0;
  for (const auto& [codeHash, node] : m_nodes) {
    if (node.records.empty()) {
      continue;
    }
    codes.push_back(codeHash);
    entryCount += static_cast<u32>(node.records.size());
  }
  std::sort(codes.begin(), codes.end());

  std::string dir;
  std::string records;
  std::string text;
  dir.reserve(codes.size() * sizeof(UserFreqDirEntry));
  records.reserve(static_cast<std::size_t>(entryCount) * sizeof(UserFreqRecord));

  const std::size_t headerSize = kUserFreqHeaderSize;
  const std::size_t dirOff = headerSize;
  const std::size_t recOff = dirOff + codes.size() * sizeof(UserFreqDirEntry);
  const std::size_t textOff = recOff + static_cast<std::size_t>(entryCount) * sizeof(UserFreqRecord);

  for (const u64 codeHash : codes) {
    const CodeNode& node = m_nodes.at(codeHash);
    std::vector<const Record*> sorted;
    sorted.reserve(node.records.size());
    for (const Record& record : node.records) {
      if (!record.text.empty() && record.text.size() <= kMaxTextBytes) {
        sorted.push_back(&record);
      }
    }
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const Record* left, const Record* right) noexcept {
                       return left->weight > right->weight;
                     });
    UserFreqDirEntry dirEntry{};
    dirEntry.codeHash = codeHash;
    dirEntry.recOff = static_cast<u32>(recOff + records.size());
    dirEntry.recCount = static_cast<u32>(sorted.size());
    if (dirEntry.recCount == 0) {
      continue;
    }
    AppendPod(dir, dirEntry);
    for (const Record* record : sorted) {
      UserFreqRecord output{};
      output.wordHash = record->wordHash;
      output.weight = record->weight;
      output.lastUsed = record->lastUsed;
      output.textOff = static_cast<u32>(textOff + text.size());
      AppendPod(records, output);
      text.push_back(static_cast<char>(record->text.size()));
      text.append(record->text);
    }
  }

  UserFreqHeader header{};
  std::memcpy(header.magic, kUserFreqMagic, sizeof(kUserFreqMagic));
  header.verMajor = kUserFreqVersionMajor;
  header.verMinor = kUserFreqVersionMinor;
  header.dirCount = static_cast<u32>(dir.size() / sizeof(UserFreqDirEntry));
  header.entryCount = static_cast<u32>(records.size() / sizeof(UserFreqRecord));
  header.dirOff = static_cast<u32>(dirOff);
  header.recOff = static_cast<u32>(recOff);
  header.textOff = static_cast<u32>(textOff);
  header.textBytes = static_cast<u32>(text.size());

  out.clear();
  out.reserve(textOff + text.size());
  AppendPod(out, header);
  out.append(dir);
  out.append(records);
  out.append(text);
  // CRC 覆盖 [40, end)
  const u32 crc = out.size() > 40 ? Crc32(out.data() + 40, out.size() - 40) : 0u;
  PatchU32(out, offsetof(UserFreqHeader, payloadCrc32), crc);
}

void UserFreqStore::FlushNow() noexcept {
  if (m_path.empty()) {
    return;
  }
  std::string bytes;
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_dirty && FileExists(m_path)) {
      m_lastWriteMs = NowMonotonicMs();
      return;
    }
    SerializeTo(bytes);
    m_dirty = false;
    m_lastWriteMs = NowMonotonicMs();
  }
  if (bytes.empty()) {
    return;
  }
  const std::wstring tempPath = m_path + L"." + MakeTempName(L"tmp-");
  if (!WriteFileAll(tempPath, ByteSpan(reinterpret_cast<const u8*>(bytes.data()), bytes.size()))) {
    NA_LOG_EP(ErrorCode::PermissionDenied, "userfreq temp write failed", tempPath.c_str());
    std::lock_guard<std::mutex> lock(m_mutex);
    m_dirty = true;
    return;
  }
  if (!AtomicReplace(tempPath, m_path)) {
    NA_LOG_EP(ErrorCode::AtomicReplaceFailed, "userfreq atomic replace failed", m_path.c_str());
    (void)DeleteFileQuiet(tempPath);
    std::lock_guard<std::mutex> lock(m_mutex);
    m_dirty = true;
  }
}

void UserFreqStore::FlushAsync() noexcept {
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_flushRequested = true;
  }
  m_cv.notify_all();
}

u32 UserFreqStore::CountEntriesLocked() const noexcept {
  u32 total = 0;
  for (const auto& [codeHash, node] : m_nodes) {
    total += static_cast<u32>(node.records.size());
  }
  return total;
}

u32 UserFreqStore::EntryCount() const noexcept {
  std::lock_guard<std::mutex> lock(m_mutex);
  return CountEntriesLocked();
}

u32 UserFreqStore::CodeCount() const noexcept {
  std::lock_guard<std::mutex> lock(m_mutex);
  return static_cast<u32>(m_nodes.size());
}

}  // namespace core
}  // namespace noadime
