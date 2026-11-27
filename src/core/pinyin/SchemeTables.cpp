// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/pinyin/SchemeTables.h"

#include <cstring>

#include "common/Hash.h"
#include "common/Log.h"

namespace noadime {
namespace core {
namespace {

constexpr char kModule[] = "schemetables";
constexpr u16 kFuzzyMaxAlternatives = 3;

/// 音节表区：`u16 count` + `u16 offs[count]` + 字符串区（偏移相对节起点）。
constexpr u32 kListCountBytes = 2;

}  // namespace

int SchemeTables::KeyIndex(char key) noexcept {
  if (key >= 'a' && key <= 'z') {
    return key - 'a';
  }
  if (key == ';') {
    return kSemicolonKeyIndex;
  }
  return -1;
}

char SchemeTables::KeyFromIndex(int index) noexcept {
  if (index >= 0 && index < kAlphaKeyCount) {
    return static_cast<char>('a' + index);
  }
  if (index == kSemicolonKeyIndex) {
    return ';';
  }
  return '\0';
}

bool SchemeTables::ParseSections() noexcept {
  const ByteSpan bytes = m_map.Bytes();
  SchemeHeader header{};
  if (!ReadPod<SchemeHeader>(bytes, 0, header)) {
    return false;
  }
  if (std::memcmp(header.magic, kSchemeMagic, sizeof(kSchemeMagic)) != 0) {
    return false;
  }
  if (header.verMajor != kSchemeVersionMajor) {
    return false;
  }
  if (header.sectionCount != kSchemeSectionCount) {
    return false;
  }
  if (bytes.size() < kSchemeHeaderSize + kSchemeEndCrcBytes) {
    return false;
  }
  const std::size_t limit = bytes.size() - kSchemeEndCrcBytes;
  for (u32 i = 0; i < header.sectionCount; ++i) {
    SchemeSectionDir dir{};
    if (!ReadPod<SchemeSectionDir>(
            bytes, kSchemeHeaderSize + static_cast<std::size_t>(i) * sizeof(SchemeSectionDir),
            dir)) {
      return false;
    }
    if (static_cast<std::size_t>(dir.off) > limit ||
        static_cast<std::size_t>(dir.bytes) > limit - dir.off) {
      return false;
    }
    Section section;
    section.off = dir.off;
    section.bytes = dir.bytes;
    section.present = true;
    switch (static_cast<SchemeSection>(dir.type)) {
      case SchemeSection::SyllableList:
        m_syllableList = section;
        break;
      case SchemeSection::SyllableHash:
        m_syllableHash = section;
        break;
      case SchemeSection::SyllableSplit:
        m_syllableSplit = section;
        break;
      case SchemeSection::FuzzyMap:
        m_fuzzyMap = section;
        break;
      case SchemeSection::PrefixIndex:
        m_prefixIndex = section;
        break;
      case SchemeSection::ShuangpinTable:
        m_shuangpinTable = section;
        break;
      case SchemeSection::ShuangpinMeta:
        m_shuangpinMeta = section;
        break;
      default:
        break;  // 未知节：容忍（向前兼容）
    }
  }
  return m_syllableList.present && m_syllableHash.present && m_shuangpinTable.present;
}

void SchemeTables::ComputeDerived() noexcept {
  // 音节最大长度（分段与双拼末键补全的上限）
  m_maxSyllableLength = 0;
  for (u16 id = 1; id <= m_syllableCount; ++id) {
    const StringView text = Syllable(id);
    if (static_cast<int>(text.size()) > m_maxSyllableLength) {
      m_maxSyllableLength = static_cast<int>(text.size());
    }
  }
  if (m_maxSyllableLength <= 0) {
    m_maxSyllableLength = 1;
  }
  // 双拼表实际使用的最大键索引（27 为上限：a-z + ';'）
  m_maxKeyIndex = kAlphaKeyCount - 1;
  const ByteSpan bytes = m_map.Bytes();
  u8 rows = 0;
  u8 cols = 0;
  if (ReadPod<u8>(bytes, m_shuangpinTable.off, rows) &&
      ReadPod<u8>(bytes, m_shuangpinTable.off + 1, cols) && rows > 0 && cols > 0) {
    const std::size_t cells = static_cast<std::size_t>(rows) * cols;
    if (m_shuangpinTable.bytes >= 2 + cells * 2) {
      int highest = -1;
      for (std::size_t i = 0; i < cells; ++i) {
        u16 syllId = 0;
        if (!ReadU16(bytes, m_shuangpinTable.off + 2 + i * 2, syllId)) {
          continue;
        }
        if (syllId != 0) {
          const int row = static_cast<int>(i / cols);
          const int col = static_cast<int>(i % cols);
          if (row > highest) {
            highest = row;
          }
          if (col > highest) {
            highest = col;
          }
        }
      }
      if (highest >= 0) {
        m_maxKeyIndex = highest;
      }
    }
  }
}

bool SchemeTables::Open(const std::wstring& path) noexcept {
  Close();
  if (!m_map.Open(path)) {
    NA_LOG_EP(ErrorCode::FileNotFound, "scheme.bin open failed", path.c_str());
    return false;
  }
  if (!ParseSections()) {
    NA_LOG_EP(ErrorCode::DictCorrupt, "scheme.bin header invalid", path.c_str());
    m_map.Close();
    return false;
  }
  const ByteSpan bytes = m_map.Bytes();
  if (!ReadU16(bytes, m_syllableList.off, m_syllableCount) || m_syllableCount == 0) {
    m_map.Close();
    return false;
  }
  if (m_syllableList.bytes < kListCountBytes + static_cast<u32>(m_syllableCount) * 2u) {
    m_map.Close();
    return false;
  }
  if (!ReadU32(bytes, m_syllableHash.off, m_hashSlots) || m_hashSlots == 0) {
    m_map.Close();
    return false;
  }
  if (m_fuzzyMap.present) {
    (void)ReadU16(bytes, m_fuzzyMap.off, m_fuzzyCount);
  }
  if (m_shuangpinMeta.present) {
    (void)ReadPod<u8>(bytes, m_shuangpinMeta.off, m_zeroInitialKey);
  }
  m_valid = true;
  ComputeDerived();
  return true;
}

void SchemeTables::Close() noexcept {
  m_map.Close();
  m_syllableList = Section{};
  m_syllableHash = Section{};
  m_syllableSplit = Section{};
  m_fuzzyMap = Section{};
  m_prefixIndex = Section{};
  m_shuangpinTable = Section{};
  m_shuangpinMeta = Section{};
  m_syllableCount = 0;
  m_hashSlots = 0;
  m_fuzzyCount = 0;
  m_maxSyllableLength = 0;
  m_maxKeyIndex = 0;
  m_zeroInitialKey = 0;
  m_valid = false;
}

StringView SchemeTables::Syllable(u16 syllId) const noexcept {
  if (!m_valid || syllId == 0 || syllId > m_syllableCount) {
    return StringView{};
  }
  const ByteSpan bytes = m_map.Bytes();
  u16 relative = 0;
  if (!ReadU16(bytes, m_syllableList.off + kListCountBytes +
                           static_cast<std::size_t>(syllId - 1) * 2u,
               relative)) {
    return StringView{};
  }
  return m_map.CStringAt(static_cast<std::size_t>(m_syllableList.off) + relative);
}

u16 SchemeTables::FindSyllable(StringView letters) const noexcept {
  if (!m_valid || letters.empty()) {
    return 0;
  }
  const ByteSpan bytes = m_map.Bytes();
  const u32 mask = m_hashSlots - 1;
  const u32 hash = Fnv1a32(letters);
  // 节区起点是 `u32 slotCount`（见 SchemeCompiler::Build 第 2 步），槽区紧随其后，
  // 因此槽下标必须再加一个 u32。漏掉它会整体错位一格，表现为"部分音节查不到"。
  const std::size_t valuesOff = static_cast<std::size_t>(m_syllableHash.off) + sizeof(u32);
  for (u32 probe = 0; probe < m_hashSlots; ++probe) {
    u32 value = 0;
    if (!ReadU32(bytes, valuesOff + static_cast<std::size_t>((hash + probe) & mask) * 4u,
                 value)) {
      return 0;
    }
    if (value == 0) {
      return 0;
    }
    const u16 syllId = static_cast<u16>(value - 1);
    if (Syllable(syllId) == letters) {
      return syllId;
    }
  }
  return 0;
}

std::span<const u16> SchemeTables::SyllableByPrefix(char first) const noexcept {
  if (!m_valid || !m_prefixIndex.present) {
    return std::span<const u16>{};
  }
  if (first < 'a' || first > 'z') {
    return std::span<const u16>{};
  }
  const ByteSpan bytes = m_map.Bytes();
  SchemePrefixEntry entry{};
  const std::size_t entryOffset =
      m_prefixIndex.off + static_cast<std::size_t>(first - 'a') * sizeof(SchemePrefixEntry);
  if (!ReadPod<SchemePrefixEntry>(bytes, entryOffset, entry)) {
    return std::span<const u16>{};
  }
  const std::size_t idsOffset =
      m_prefixIndex.off + static_cast<std::size_t>(kPrefixIndexCount) * sizeof(SchemePrefixEntry);
  if (!m_map.InBounds(idsOffset + static_cast<std::size_t>(entry.start) * 2u,
                      static_cast<std::size_t>(entry.count) * 2u)) {
    return std::span<const u16>{};
  }
  const u16* data = reinterpret_cast<const u16*>(
      m_map.data() + idsOffset + static_cast<std::size_t>(entry.start) * 2u);
  return std::span<const u16>(data, entry.count);
}

bool SchemeTables::SplitSyllable(u16 syllId, StringView& initial,
                                StringView& final) const noexcept {
  initial = StringView{};
  final = StringView{};
  if (!m_valid || !m_syllableSplit.present || syllId == 0 || syllId > m_syllableCount) {
    return false;
  }
  const ByteSpan bytes = m_map.Bytes();
  SchemeSyllableSplit split{};
  if (!ReadPod<SchemeSyllableSplit>(
          bytes,
          m_syllableSplit.off + 2u + static_cast<std::size_t>(syllId - 1) * sizeof(SchemeSyllableSplit),
          split)) {
    return false;
  }
  const StringView text = Syllable(syllId);
  if (static_cast<int>(text.size()) != static_cast<int>(split.initialLen) + split.finalLen) {
    return false;
  }
  initial = text.substr(0, split.initialLen);
  final = text.substr(split.initialLen);
  return true;
}

// 量纲说明（重要，别写错）：
//   本函数的入参是**已展开的纯字母串**，不是按键串。
//   按键串长度上限是 kMaxCodeLen(32)，但双拼每 2 键最多展开 6 字母
//   （2 字母声母 zh/ch/sh + 4 字母韵母 iang/uang/iong），32 键最多 96 字母。
//   所以可达数组必须按 kMaxLetterLen(=128) 定长，**不能**按 kMaxCodeLen 定长
//   （越界写 = 栈破坏），也**不能**用 `length > kMaxCodeLen 就 return false` 代替
//   （那会把合法的长编码判成不可分段，VariantGen::Accept 随即丢掉错拼候选，
//    缺陷从"崩溃"退化成"长编码纠错静默失效"，更难发现）。
bool SchemeTables::Segmentable(StringView letters) const noexcept {
  if (!m_valid || letters.empty()) {
    return false;
  }
  if (letters.size() > static_cast<std::size_t>(kMaxLetterLen)) {
    return false;
  }
  const std::size_t length = letters.size();
  bool reachable[kMaxLetterLen + 1]{};
  reachable[0] = true;
  for (std::size_t i = 0; i < length; ++i) {
    if (!reachable[i]) {
      continue;
    }
    const int maxLength = MaxSyllableLength();
    for (int len = 1; len <= maxLength; ++len) {
      const std::size_t end = i + static_cast<std::size_t>(len);
      if (end > length) {
        break;
      }
      if (FindSyllable(letters.substr(i, static_cast<std::size_t>(len))) != 0) {
        reachable[end] = true;
      }
    }
  }
  return reachable[length];
}

std::span<const u16> SchemeTables::FuzzyAlternatives(u16 syllId) const noexcept {
  if (!m_valid || !m_fuzzyMap.present || syllId == 0 || syllId > m_fuzzyCount) {
    return std::span<const u16>{};
  }
  const std::size_t entryOffset =
      static_cast<std::size_t>(m_fuzzyMap.off) + 2u +
      static_cast<std::size_t>(syllId - 1) * sizeof(SchemeFuzzyEntry);
  if (!m_map.InBounds(entryOffset, sizeof(SchemeFuzzyEntry))) {
    return std::span<const u16>{};
  }
  // 直接指向 mmap 内存（生命周期与 SchemeTables 绑定，禁止返回局部副本）。
  const u8* base = m_map.data() + entryOffset;
  const u8 count = base[offsetof(SchemeFuzzyEntry, altCount)];
  if (count == 0) {
    return std::span<const u16>{};
  }
  const u8 clamped = count > kFuzzyMaxAlternatives ? kFuzzyMaxAlternatives : count;
  return std::span<const u16>(reinterpret_cast<const u16*>(base), clamped);
}

u16 SchemeTables::DecodeShuangpin(char key1, char key2) const noexcept {
  if (!m_valid || !m_shuangpinTable.present) {
    return 0;
  }
  const int row = KeyIndex(key1);
  const int col = KeyIndex(key2);
  if (row < 0 || col < 0) {
    return 0;
  }
  const ByteSpan bytes = m_map.Bytes();
  u8 rows = 0;
  u8 cols = 0;
  if (!ReadPod<u8>(bytes, m_shuangpinTable.off, rows) ||
      !ReadPod<u8>(bytes, m_shuangpinTable.off + 1, cols)) {
    return 0;
  }
  if (rows <= row || cols <= col) {
    return 0;
  }
  u16 syllId = 0;
  const std::size_t cell = static_cast<std::size_t>(row) * cols + static_cast<std::size_t>(col);
  if (!ReadU16(bytes, m_shuangpinTable.off + 2 + cell * 2u, syllId)) {
    return 0;
  }
  return syllId;
}

}  // namespace core
}  // namespace noadime
