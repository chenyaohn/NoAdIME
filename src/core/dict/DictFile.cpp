// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/dict/DictFile.h"

#include <cstring>

#include "common/FileUtil.h"
#include "common/Log.h"

namespace noadime {
namespace core {
namespace {

bool IsPowerOfTwo(u32 value) noexcept { return value != 0 && (value & (value - 1)) == 0; }

}  // namespace

u32 DictFile::ComputeHeaderCrc(const DictHeader& header) noexcept {
  return Crc32(&header, 112);
}

bool DictFile::ValidateHeader(const ByteSpan bytes, u64 fileSize, DictHeader& header) noexcept {
  if (!ReadPod<DictHeader>(bytes, 0, header)) {
    return false;
  }
  if (std::memcmp(header.magic, kDictMagic, sizeof(kDictMagic)) != 0) {
    return false;
  }
  if (header.verMajor != kDictVersionMajor) {
    return false;
  }
  if (header.headerSize != kDictHeaderSize) {
    return false;
  }
  if (header.fileSize != fileSize) {
    return false;
  }
  if (header.headerCrc32 != ComputeHeaderCrc(header)) {
    return false;
  }
  if (header.entryCount == 0 || header.slotCount == 0 || header.keyCount == 0) {
    return false;
  }
  if (!IsPowerOfTwo(header.slotCount)) {
    return false;
  }
  if (header.postingCount < header.entryCount) {
    return false;
  }

  // 偏移自洽（全部落在 [0, fileSize - 4) 内，尾部保留 4 字节 CRC）
  const u64 limit = fileSize >= kDictEndCrcBytes ? fileSize - kDictEndCrcBytes : 0;
  const auto inRange = [limit](u64 offset, u64 length) noexcept {
    return offset <= limit && length <= (limit - offset);
  };
  const u64 entryCount = header.entryCount;
  const u64 slotCount = header.slotCount;
  if (!inRange(header.wordPoolOff, header.wordPoolBytes)) {
    return false;
  }
  if (!inRange(header.wordLenOff, entryCount * 1u)) {
    return false;
  }
  if (!inRange(header.wordOffOff, entryCount * 4u)) {
    return false;
  }
  if (!inRange(header.weightOff, entryCount * 4u)) {
    return false;
  }
  if (!inRange(header.postingOff, header.postingBytes)) {
    return false;
  }
  if (!inRange(header.slotOff, slotCount * 4u)) {
    return false;
  }
  if (!inRange(header.keyPoolOff, header.keyPoolBytes)) {
    return false;
  }
  return true;
}

bool DictFile::Open(const std::wstring& path) noexcept {
  Close();
  if (!m_map.Open(path)) {
    m_lastError = ErrorCode::FileNotFound;
    return false;
  }
  const u64 fileSize = static_cast<u64>(m_map.size());
  if (fileSize < kDictHeaderSize + kDictEndCrcBytes) {
    m_map.Close();
    m_lastError = ErrorCode::DictCorrupt;
    return false;
  }
  if (!ValidateHeader(m_map.Bytes(), fileSize, m_header)) {
    m_map.Close();
    m_lastError = ErrorCode::DictCorrupt;
    return false;
  }
  m_valid = true;
  m_lastError = ErrorCode::Ok;
  return true;
}

void DictFile::Close() noexcept {
  m_map.Close();
  m_header = DictHeader{};
  m_valid = false;
}

PostingSpan DictFile::LookupExact(StringView letters) const noexcept {
  if (!m_valid || letters.empty()) {
    return PostingSpan{};
  }
  const ByteSpan bytes = m_map.Bytes();
  const u32 mask = m_header.slotCount - 1;
  const u32 hash = DictHashKey(letters);
  for (u32 probe = 0; probe < m_header.slotCount; ++probe) {
    const u32 slotIndex = (hash + probe) & mask;
    u32 relative = 0;
    if (!ReadU32(bytes, m_header.slotOff + static_cast<std::size_t>(slotIndex) * 4u, relative)) {
      return PostingSpan{};
    }
    if (relative == 0) {
      return PostingSpan{};  // 空槽：探测终止
    }
    PostingBlock block{};
    if (!ReadPod<PostingBlock>(bytes, m_header.postingOff + relative, block)) {
      return PostingSpan{};
    }
    const StringView key =
        m_map.CStringAt(static_cast<std::size_t>(m_header.keyPoolOff) + block.keyOff);
    if (key != letters) {
      continue;
    }
    if (block.wordCount == 0) {
      return PostingSpan{};
    }
    const std::size_t idsOffset =
        static_cast<std::size_t>(m_header.postingOff) + block.wordIdsOff;
    if (!m_map.InBounds(idsOffset, static_cast<std::size_t>(block.wordCount) * 4u)) {
      return PostingSpan{};
    }
    PostingSpan span{};
    span.wordIds = reinterpret_cast<const u32*>(m_map.data() + idsOffset);
    span.count = block.wordCount;
    return span;
  }
  return PostingSpan{};
}

std::string_view DictFile::Word(u32 id) const noexcept {
  if (!m_valid || id >= m_header.entryCount) {
    return std::string_view();
  }
  const ByteSpan bytes = m_map.Bytes();
  u8 length = 0;
  if (!ReadPod<u8>(bytes, m_header.wordLenOff + id, length)) {
    return std::string_view();
  }
  u32 offset = 0;
  if (!ReadU32(bytes, m_header.wordOffOff + static_cast<std::size_t>(id) * 4u, offset)) {
    return std::string_view();
  }
  const std::size_t absolute = static_cast<std::size_t>(m_header.wordPoolOff) + offset;
  const ByteSpan slice = m_map.Slice(absolute, length);
  if (slice.empty()) {
    return std::string_view();
  }
  return std::string_view(reinterpret_cast<const char*>(slice.data()), slice.size());
}

u32 DictFile::Weight(u32 id) const noexcept {
  if (!m_valid || id >= m_header.entryCount) {
    return 0;
  }
  u32 weight = 0;
  if (!ReadU32(m_map.Bytes(), m_header.weightOff + static_cast<std::size_t>(id) * 4u, weight)) {
    return 0;
  }
  return weight;
}

bool DictFile::VerifyPayloadCrc() const noexcept {
  if (!m_valid) {
    return false;
  }
  const ByteSpan bytes = m_map.Bytes();
  if (bytes.size() < kDictHeaderSize + kDictEndCrcBytes) {
    return false;
  }
  const std::size_t payloadLength = bytes.size() - kDictHeaderSize - kDictEndCrcBytes;
  const u32 expected = Crc32(bytes.data() + kDictHeaderSize, payloadLength);
  u32 stored = 0;
  if (!ReadU32(bytes, bytes.size() - kDictEndCrcBytes, stored)) {
    return false;
  }
  return stored == expected;
}

bool DictFile::SelfCheck(u32 sampleCount) const noexcept {
  if (!m_valid) {
    return false;
  }
  if (!VerifyPayloadCrc()) {
    return false;
  }
  if (sampleCount == 0) {
    return true;
  }
  // 抽样：按槽号确定性取样，验证 posting → word 回读链路。
  const u32 step = m_header.slotCount > sampleCount ? (m_header.slotCount / sampleCount) : 1u;
  u32 checked = 0;
  for (u32 slot = 0; slot < m_header.slotCount && checked < sampleCount; slot += step) {
    u32 relative = 0;
    if (!ReadU32(m_map.Bytes(), m_header.slotOff + static_cast<std::size_t>(slot) * 4u, relative) ||
        relative == 0) {
      continue;
    }
    PostingBlock block{};
    if (!ReadPod<PostingBlock>(m_map.Bytes(), m_header.postingOff + relative, block)) {
      return false;
    }
    if (block.wordCount == 0) {
      continue;
    }
    u32 wordId = kInvalidId;
    if (!ReadU32(m_map.Bytes(),
                 static_cast<std::size_t>(m_header.postingOff) + block.wordIdsOff, wordId)) {
      return false;
    }
    if (Word(wordId).empty()) {
      return false;
    }
    ++checked;
  }
  return checked > 0;
}

}  // namespace core
}  // namespace noadime
