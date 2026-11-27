// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/dict/DictCompiler.h"

#include <algorithm>
#include <cstring>

#include "common/Constants.h"
#include "common/FileUtil.h"
#include "common/Hash.h"
#include "common/Log.h"
#include "core/dict/DictFormat.h"

namespace noadime {
namespace core {
namespace {

u32 NextPowerOfTwo(u32 value) noexcept {
  u32 result = 1;
  while (result < value) {
    result <<= 1;
  }
  return result == 0 ? 1u : result;
}

/// 按装载率把键数换算成 2 的幂槽数（0.78 装载）。
u32 SlotsForKeyCount(u32 keyCount) noexcept {
  const u64 needed = (static_cast<u64>(keyCount) * 100ull) /
                     static_cast<u64>(kSlotLoadFactorPercent) + 1ull;
  if (needed > 0x40000000ull) {
    return 0x40000000u;
  }
  return NextPowerOfTwo(static_cast<u32>(needed));
}

}  // namespace

void DictCompiler::AddEntry(const RawEntry& entry) noexcept {
  if (entry.word.empty() || entry.pinyin.empty()) {
    return;
  }
  if (entry.word.size() > static_cast<std::size_t>(kMaxWordBytes)) {
    return;
  }
  const auto found = m_wordIds.find(entry.word);
  u32 wordId = kInvalidId;
  if (found != m_wordIds.end()) {
    wordId = found->second;
    // 同词取最高权重
    if (entry.weight > m_words[wordId].weight) {
      m_words[wordId].weight = entry.weight;
    }
  } else {
    wordId = static_cast<u32>(m_words.size());
    WordRec record;
    record.text = entry.word;
    record.weight = entry.weight;
    m_words.push_back(std::move(record));
    m_wordIds.emplace(entry.word, wordId);
  }
  std::vector<u32>& bucket = m_postings[entry.pinyin];
  if (std::find(bucket.begin(), bucket.end(), wordId) == bucket.end()) {
    bucket.push_back(wordId);
  }
}

bool DictCompiler::AddScheme(const SchemeSource& source) noexcept {
  m_schemeSource = source;
  m_hasScheme = !source.syllables.empty();
  return m_hasScheme;
}

void DictCompiler::SetSourceFlags(u32 flags, StringView note) noexcept {
  m_sourceFlags = flags;
  std::memset(m_sourceNote, 0, sizeof(m_sourceNote));
  const std::size_t length = note.size() < sizeof(m_sourceNote) ? note.size() : sizeof(m_sourceNote);
  if (length > 0) {
    std::memcpy(m_sourceNote, note.data(), length);
  }
}

u32 DictCompiler::PostingCount() const noexcept {
  u32 total = 0;
  for (const auto& [letters, ids] : m_postings) {
    total += static_cast<u32>(ids.size());
  }
  return total;
}

ErrorCode DictCompiler::Build(std::string& out) noexcept {
  out.clear();
  const u32 entryCount = EntryCount();
  const u32 keyCount = KeyCount();
  if (entryCount == 0 || keyCount == 0) {
    return ErrorCode::CompileFailed;
  }
  const u32 slotCount = SlotsForKeyCount(keyCount);

  // ---------------------------------------------------------------------
  // 词条池：按 wordId 顺序连续存放
  // ---------------------------------------------------------------------
  std::string wordPool;
  wordPool.reserve(static_cast<std::size_t>(entryCount) * 6u);
  std::string wordLen(entryCount, '\0');
  std::string wordOff;
  wordOff.reserve(static_cast<std::size_t>(entryCount) * 4u);
  std::string weights;
  weights.reserve(static_cast<std::size_t>(entryCount) * 4u);

  for (u32 id = 0; id < entryCount; ++id) {
    const WordRec& word = m_words[id];
    const u32 offset = static_cast<u32>(wordPool.size());
    wordPool.append(word.text);
    wordLen[id] = static_cast<char>(word.text.size());
    AppendPod(wordOff, offset);
    AppendPod(weights, word.weight);
  }

  // ---------------------------------------------------------------------
  // posting 区：16 字节保留 + 每键一个块（按 key 字典序，构建可复现）+ word_ids
  // ---------------------------------------------------------------------
  const std::size_t blockCount = m_postings.size();
  const std::size_t postingHeaderBytes = kPostingFirstOffset + blockCount * sizeof(PostingBlock);
  std::string ids;
  std::string keyPool;

  std::vector<u32> blockRelative(blockCount, 0);
  std::vector<u32> blockKeyOff(blockCount, 0);
  std::vector<u32> blockWordCount(blockCount, 0);
  std::vector<u32> blockIdsOff(blockCount, 0);

  u32 index = 0;
  u32 relativeCursor = static_cast<u32>(postingHeaderBytes);
  bool multiPinyin = false;
  for (const auto& posting : m_postings) {
    const std::string& letters = posting.first;
    const std::vector<u32>& wordIds = posting.second;
    // posting 内按权重降序（稳定，权重相同保持加入顺序）
    std::vector<u32> sorted = wordIds;
    std::stable_sort(sorted.begin(), sorted.end(), [this](u32 left, u32 right) noexcept {
      return m_words[left].weight > m_words[right].weight;
    });
    const u32 keyOffset = static_cast<u32>(keyPool.size());
    keyPool.append(letters);
    keyPool.push_back('\0');
    blockKeyOff[index] = keyOffset;
    blockWordCount[index] = static_cast<u32>(sorted.size());
    blockIdsOff[index] = relativeCursor;
    blockRelative[index] = static_cast<u32>(kPostingFirstOffset + index * sizeof(PostingBlock));
    for (const u32 wordId : sorted) {
      AppendPod(ids, wordId);
    }
    relativeCursor += static_cast<u32>(sorted.size() * 4u);
    ++index;
  }
  // 同词多拼音检测（flags.bit2 / posting.flags.bit1）
  if (PostingCount() > entryCount) {
    multiPinyin = true;
  }

  // ---------------------------------------------------------------------
  // 布局：header | wordPool | wordLen | wordOff | weights | posting | slot | keyPool | crc
  // ---------------------------------------------------------------------
  std::string file;
  file.reserve(kDictHeaderSize + wordPool.size() + wordLen.size() + wordOff.size() +
               weights.size() + postingHeaderBytes + ids.size() +
               static_cast<std::size_t>(slotCount) * 4u + keyPool.size() + 4u);

  DictHeader header{};
  std::memcpy(header.magic, kDictMagic, sizeof(kDictMagic));
  header.verMajor = kDictVersionMajor;
  header.verMinor = kDictVersionMinor;
  header.headerSize = kDictHeaderSize;
  header.flags = kDictFlagWordsDeduped;
  if (multiPinyin) {
    header.flags |= kDictFlagMultiPinyin;
  }
  header.entryCount = entryCount;
  header.postingCount = PostingCount();
  header.keyCount = keyCount;
  header.slotCount = slotCount;
  header.buildTimeUnix = m_buildTimeUnix;
  header.sourceFlags = m_sourceFlags;
  std::memcpy(header.sourceNote, m_sourceNote, sizeof(m_sourceNote));

  AppendPod(file, header);

  header.wordPoolOff = static_cast<u32>(file.size());
  header.wordPoolBytes = static_cast<u32>(wordPool.size());
  file.append(wordPool);
  AppendPadding(file, 4);

  header.wordLenOff = static_cast<u32>(file.size());
  file.append(wordLen);
  AppendPadding(file, 4);

  header.wordOffOff = static_cast<u32>(file.size());
  file.append(wordOff);
  AppendPadding(file, 4);

  header.weightOff = static_cast<u32>(file.size());
  file.append(weights);
  AppendPadding(file, 4);

  header.postingOff = static_cast<u32>(file.size());
  file.append(static_cast<std::size_t>(kPostingFirstOffset), '\0');
  {
    std::string blockData(blockCount * sizeof(PostingBlock), '\0');
    for (std::size_t i = 0; i < blockCount; ++i) {
      PostingBlock block{};
      block.keyOff = blockKeyOff[i];
      block.wordCount = blockWordCount[i];
      block.wordIdsOff = blockIdsOff[i];
      block.flags = kPostingFlagSortedDesc;
      if (multiPinyin) {
        block.flags |= kPostingFlagMultiPinyin;
      }
      std::memcpy(blockData.data() + i * sizeof(PostingBlock), &block, sizeof(PostingBlock));
    }
    file.append(blockData);
  }
  file.append(ids);
  header.postingBytes = static_cast<u32>(file.size() - header.postingOff);
  AppendPadding(file, 4);

  // 槽表：开放寻址线性探测，值 = posting 块相对偏移（0 = 空）
  header.slotOff = static_cast<u32>(file.size());
  const std::size_t slotValuesOffset = file.size();
  file.append(static_cast<std::size_t>(slotCount) * 4u, '\0');
  {
    index = 0;
    for (const auto& posting : m_postings) {
      const std::string& letters = posting.first;
      const u32 mask = slotCount - 1;
      u32 slot = Fnv1a32(letters) & mask;
      for (u32 probe = 0; probe < slotCount; ++probe) {
        u32 existing = 0;
        std::memcpy(&existing, file.data() + slotValuesOffset + static_cast<std::size_t>(slot) * 4u,
                    4);
        if (existing == 0) {
          break;
        }
        slot = (slot + 1) & mask;
      }
      const u32 value = blockRelative[index];
      std::memcpy(file.data() + slotValuesOffset + static_cast<std::size_t>(slot) * 4u, &value, 4);
      ++index;
    }
  }
  AppendPadding(file, 4);

  header.keyPoolOff = static_cast<u32>(file.size());
  header.keyPoolBytes = static_cast<u32>(keyPool.size());
  file.append(keyPool);

  // 尾部 CRC（覆盖 [128, fileSize-4)）
  const u64 fileSize = static_cast<u64>(file.size()) + kDictEndCrcBytes;
  header.fileSize = fileSize;
  header.headerCrc32 = Crc32(&header, 112);
  std::memcpy(file.data(), &header, sizeof(DictHeader));
  const u32 payloadCrc = Crc32(file.data() + kDictHeaderSize, file.size() - kDictHeaderSize);
  AppendPod(file, payloadCrc);

  out.swap(file);
  return ErrorCode::Ok;
}

ErrorCode DictCompiler::WriteFile(const std::wstring& path) noexcept {
  std::string bytes;
  const ErrorCode code = Build(bytes);
  if (code != ErrorCode::Ok) {
    return code;
  }
  (void)EnsureDirectory(ParentDirectory(path));
  if (!WriteFileAll(path, ByteSpan(reinterpret_cast<const u8*>(bytes.data()), bytes.size()))) {
    return ErrorCode::PermissionDenied;
  }
  return ErrorCode::Ok;
}

ErrorCode DictCompiler::WriteSchemeFile(const std::wstring& path) noexcept {
  if (!m_hasScheme) {
    return ErrorCode::CompileFailed;
  }
  std::string bytes;
  std::string error;
  if (!SchemeCompiler::Build(m_schemeSource, bytes, error)) {
    NA_LOG_EC(ErrorCode::CompileFailed, "scheme compile failed", "count",
              static_cast<long long>(error.size()));
    return ErrorCode::CompileFailed;
  }
  (void)EnsureDirectory(ParentDirectory(path));
  if (!WriteFileAll(path, ByteSpan(reinterpret_cast<const u8*>(bytes.data()), bytes.size()))) {
    return ErrorCode::PermissionDenied;
  }
  return ErrorCode::Ok;
}

}  // namespace core
}  // namespace noadime
