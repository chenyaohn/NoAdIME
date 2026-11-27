// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_DICTFORMAT_H_
#define NOADIME_CORE_DICTFORMAT_H_

#include <cstddef>

#include "common/Hash.h"
#include "common/Types.h"

// ===========================================================================
// 二进制格式的**唯一真相**（ARCHITECTURE 4.2 / 13.3 / 13.4）
//
// 本文件集中定义：
//   - main.dict / user.dict（词典）
//   - userfreq.bin（用户词频）
//   - scheme.bin（拼音方案）
// 所有结构体均以 `#pragma pack(push,1)` 固定布局，并用 static_assert 校验
// 字段偏移，任何布局漂移都会在编译期暴露。
// ===========================================================================

namespace noadime {
namespace core {

// ---------------------------------------------------------------------------
// main.dict / user.dict
// ---------------------------------------------------------------------------

inline constexpr char kDictMagic[8] = {'N', 'O', 'A', 'D', 'D', 'I', 'C', 'T'};
inline constexpr u16 kDictVersionMajor = 1;
inline constexpr u16 kDictVersionMinor = 0;
inline constexpr u32 kDictHeaderSize = 128;
inline constexpr u32 kDictEndCrcBytes = 4;

/// Header.flags 位定义（4.2）。
inline constexpr u32 kDictFlagWordsDeduped = 1u << 0;
inline constexpr u32 kDictFlagSharedSuffix = 1u << 1;
inline constexpr u32 kDictFlagMultiPinyin = 1u << 2;

/// PostingBlock.flags 位定义。
inline constexpr u32 kPostingFlagSortedDesc = 1u << 0;
inline constexpr u32 kPostingFlagMultiPinyin = 1u << 1;

/// Header.source_flags 位定义（4.2）。
inline constexpr u32 kSourceBase = 1u << 0;
inline constexpr u32 kSource8105 = 1u << 1;
inline constexpr u32 kSourceOthers = 1u << 2;
inline constexpr u32 kSourceUserImport = 1u << 3;

/// posting 区首个块的相对偏移：0 保留为"空槽"含义（4.2）。
inline constexpr u32 kPostingFirstOffset = 16;

#pragma pack(push, 1)

/// 词典文件头（128 字节，小端）。
struct DictHeader {
  char magic[8];         // 0   "NOADDICT"
  u16 verMajor;          // 8
  u16 verMinor;          // 10
  u32 headerSize;        // 12  128
  u32 flags;             // 16
  u32 reserved0;         // 20
  u64 fileSize;          // 24
  u32 entryCount;        // 32  词条（word）数
  u32 postingCount;      // 36  词条-拼音对数
  u32 keyCount;          // 40  不同拼音键数
  u32 slotCount;         // 44  哈希槽数（2 的幂）
  u32 wordPoolOff;       // 48
  u32 wordPoolBytes;     // 52
  u32 wordLenOff;        // 56  u8[entryCount]
  u32 wordOffOff;        // 60  u32[entryCount]
  u32 weightOff;         // 64  u32[entryCount]
  u32 postingOff;        // 68
  u32 postingBytes;      // 72
  u32 slotOff;           // 76  u32[slotCount]
  u32 keyPoolOff;        // 80
  u32 keyPoolBytes;      // 84
  u32 buildTimeUnix;     // 88
  u32 sourceFlags;       // 92
  char sourceNote[16];   // 96  UTF-8，无终止符要求（不足补 0）
  u32 headerCrc32;       // 112 覆盖 [0,112)
  u32 reserved1;         // 116
  u32 reserved2;         // 120
  u32 reserved3;         // 124
};

/// posting 块头（16 字节）。槽内存放"相对 postingOff 的偏移"，0 = 空槽。
struct PostingBlock {
  u32 keyOff;      // 拼音键在 key_pool 的偏移（'\0' 结尾）
  u32 wordCount;   // 该键下的词条数
  u32 wordIdsOff;  // u32[wordCount] 相对 postingOff 的偏移
  u32 flags;       // bit0 已按权重降序；bit1 含多音
};

#pragma pack(pop)

static_assert(sizeof(DictHeader) == kDictHeaderSize, "DictHeader must be exactly 128 bytes");
static_assert(offsetof(DictHeader, magic) == 0, "DictHeader.magic offset");
static_assert(offsetof(DictHeader, verMajor) == 8, "DictHeader.verMajor offset");
static_assert(offsetof(DictHeader, verMinor) == 10, "DictHeader.verMinor offset");
static_assert(offsetof(DictHeader, headerSize) == 12, "DictHeader.headerSize offset");
static_assert(offsetof(DictHeader, flags) == 16, "DictHeader.flags offset");
static_assert(offsetof(DictHeader, reserved0) == 20, "DictHeader.reserved0 offset");
static_assert(offsetof(DictHeader, fileSize) == 24, "DictHeader.fileSize offset");
static_assert(offsetof(DictHeader, entryCount) == 32, "DictHeader.entryCount offset");
static_assert(offsetof(DictHeader, postingCount) == 36, "DictHeader.postingCount offset");
static_assert(offsetof(DictHeader, keyCount) == 40, "DictHeader.keyCount offset");
static_assert(offsetof(DictHeader, slotCount) == 44, "DictHeader.slotCount offset");
static_assert(offsetof(DictHeader, wordPoolOff) == 48, "DictHeader.wordPoolOff offset");
static_assert(offsetof(DictHeader, wordPoolBytes) == 52, "DictHeader.wordPoolBytes offset");
static_assert(offsetof(DictHeader, wordLenOff) == 56, "DictHeader.wordLenOff offset");
static_assert(offsetof(DictHeader, wordOffOff) == 60, "DictHeader.wordOffOff offset");
static_assert(offsetof(DictHeader, weightOff) == 64, "DictHeader.weightOff offset");
static_assert(offsetof(DictHeader, postingOff) == 68, "DictHeader.postingOff offset");
static_assert(offsetof(DictHeader, postingBytes) == 72, "DictHeader.postingBytes offset");
static_assert(offsetof(DictHeader, slotOff) == 76, "DictHeader.slotOff offset");
static_assert(offsetof(DictHeader, keyPoolOff) == 80, "DictHeader.keyPoolOff offset");
static_assert(offsetof(DictHeader, keyPoolBytes) == 84, "DictHeader.keyPoolBytes offset");
static_assert(offsetof(DictHeader, buildTimeUnix) == 88, "DictHeader.buildTimeUnix offset");
static_assert(offsetof(DictHeader, sourceFlags) == 92, "DictHeader.sourceFlags offset");
static_assert(offsetof(DictHeader, sourceNote) == 96, "DictHeader.sourceNote offset");
static_assert(offsetof(DictHeader, headerCrc32) == 112, "DictHeader.headerCrc32 offset");
static_assert(offsetof(DictHeader, reserved3) == 124, "DictHeader.reserved3 offset");
static_assert(sizeof(PostingBlock) == 16, "PostingBlock must be exactly 16 bytes");
static_assert(offsetof(PostingBlock, keyOff) == 0, "PostingBlock.keyOff offset");
static_assert(offsetof(PostingBlock, wordCount) == 4, "PostingBlock.wordCount offset");
static_assert(offsetof(PostingBlock, wordIdsOff) == 8, "PostingBlock.wordIdsOff offset");
static_assert(offsetof(PostingBlock, flags) == 12, "PostingBlock.flags offset");

/// 词典哈希（槽定位与查找共用；必须与构建期完全一致）。
[[nodiscard]] inline u32 DictHashKey(StringView letters) noexcept { return Fnv1a32(letters); }

// ---------------------------------------------------------------------------
// userfreq.bin（ARCHITECTURE 4.5 / 13.4）
// ---------------------------------------------------------------------------

inline constexpr char kUserFreqMagic[8] = {'N', 'O', 'A', 'U', 'F', 'R', 'E', 'Q'};
inline constexpr u16 kUserFreqVersionMajor = 1;
inline constexpr u16 kUserFreqVersionMinor = 0;
inline constexpr u32 kUserFreqHeaderSize = 64;

#pragma pack(push, 1)

struct UserFreqHeader {
  char magic[8];        // 0
  u16 verMajor;         // 8
  u16 verMinor;         // 10
  u32 entryCount;       // 12  记录总数（≤ kUserFreqMaxEntries）
  u32 dirCount;         // 16  不同 code_hash 数
  u32 dirOff;           // 20
  u32 recOff;           // 24
  u32 textOff;          // 28
  u32 textBytes;        // 32
  u32 payloadCrc32;     // 36  覆盖 [40, fileSize)
  u32 reserved0;        // 40
  u32 reserved1;        // 44
  u32 reserved2;        // 48
  u32 reserved3;        // 52
  u32 reserved4;        // 56
  u32 reserved5;        // 60
};

/// Dir 项（16 字节），按 codeHash 升序；records 在 rec 区连续。
struct UserFreqDirEntry {
  u64 codeHash;  // 0
  u32 recOff;    // 8  绝对文件偏移
  u32 recCount;  // 12
};

/// Record（20 字节），块内按 weight 降序。
struct UserFreqRecord {
  u64 wordHash;   // 0
  u32 weight;     // 8
  u32 lastUsed;   // 12  单调递增计数（LRU 依据）
  u32 textOff;    // 16  绝对偏移：1 字节长度 + UTF-8 文本
};

#pragma pack(pop)

static_assert(sizeof(UserFreqHeader) == kUserFreqHeaderSize, "UserFreqHeader must be 64 bytes");
static_assert(offsetof(UserFreqHeader, entryCount) == 12, "UserFreqHeader.entryCount offset");
static_assert(offsetof(UserFreqHeader, dirCount) == 16, "UserFreqHeader.dirCount offset");
static_assert(offsetof(UserFreqHeader, dirOff) == 20, "UserFreqHeader.dirOff offset");
static_assert(offsetof(UserFreqHeader, recOff) == 24, "UserFreqHeader.recOff offset");
static_assert(offsetof(UserFreqHeader, textOff) == 28, "UserFreqHeader.textOff offset");
static_assert(offsetof(UserFreqHeader, textBytes) == 32, "UserFreqHeader.textBytes offset");
static_assert(offsetof(UserFreqHeader, payloadCrc32) == 36, "UserFreqHeader.payloadCrc32 offset");
static_assert(sizeof(UserFreqDirEntry) == 16, "UserFreqDirEntry must be 16 bytes");
static_assert(sizeof(UserFreqRecord) == 20, "UserFreqRecord must be 20 bytes");
static_assert(offsetof(UserFreqRecord, wordHash) == 0, "UserFreqRecord.wordHash offset");
static_assert(offsetof(UserFreqRecord, weight) == 8, "UserFreqRecord.weight offset");
static_assert(offsetof(UserFreqRecord, lastUsed) == 12, "UserFreqRecord.lastUsed offset");
static_assert(offsetof(UserFreqRecord, textOff) == 16, "UserFreqRecord.textOff offset");

// ---------------------------------------------------------------------------
// scheme.bin（ARCHITECTURE 13.3）
// ---------------------------------------------------------------------------

inline constexpr char kSchemeMagic[8] = {'N', 'O', 'A', 'D', 'S', 'C', 'H', '1'};
inline constexpr u16 kSchemeVersionMajor = 1;
inline constexpr u16 kSchemeVersionMinor = 0;
inline constexpr u32 kSchemeHeaderSize = 16;

/// scheme.bin 节类型（13.3）。
enum class SchemeSection : u32 {
  SyllableList = 1,
  SyllableHash = 2,
  SyllableSplit = 3,
  FuzzyMap = 4,
  PrefixIndex = 5,
  ShuangpinTable = 6,
  ShuangpinMeta = 7,
};

inline constexpr u32 kSchemeSectionCount = 7;

/// 双拼表为 32×32（a-z + ';' 共 27 个有效键，按 32 对齐；A1 衍生设计变更）。
inline constexpr int kShuangpinTableRows = 32;
inline constexpr int kShuangpinTableCols = 32;

/// 字母键数量（a-z）。
inline constexpr int kAlphaKeyCount = 26;

/// 分号在双拼表中的索引（'ing' 韵母键，见 A1 / 4.6）。
/// 注意：此处只是**字符索引**，键位映射本身只从 scheme.bin 读取。
inline constexpr int kSemicolonKeyIndex = 26;

/// 前缀索引覆盖的首字母数量（a-z）。
inline constexpr int kPrefixIndexCount = kAlphaKeyCount;

#pragma pack(push, 1)

struct SchemeHeader {
  char magic[8];      // 0
  u16 verMajor;       // 8
  u16 verMinor;       // 10
  u32 sectionCount;   // 12
};

struct SchemeSectionDir {
  u32 type;   // SchemeSection
  u32 off;
  u32 bytes;
};

struct SchemeSyllableSplit {
  u8 initialLen;
  u8 finalLen;
  u16 syllId;
};

struct SchemeFuzzyEntry {
  u16 alt[3];   // 备选音节 ID（0 表示空位）
  u8 altCount;  // 0..3
  u8 reserved;  // 0
};

struct SchemePrefixEntry {
  u16 start;
  u16 count;
};

struct SchemeShuangpinMeta {
  u8 zeroInitialKey;
  u8 maxCodeLen;
  u8 reserved0;
  u8 reserved1;
};

#pragma pack(pop)

static_assert(sizeof(SchemeHeader) == kSchemeHeaderSize, "SchemeHeader must be 16 bytes");
static_assert(offsetof(SchemeHeader, sectionCount) == 12, "SchemeHeader.sectionCount offset");
static_assert(sizeof(SchemeSectionDir) == 12, "SchemeSectionDir must be 12 bytes");
static_assert(sizeof(SchemeSyllableSplit) == 4, "SchemeSyllableSplit must be 4 bytes");
static_assert(sizeof(SchemeFuzzyEntry) == 8, "SchemeFuzzyEntry must be 8 bytes");
static_assert(offsetof(SchemeFuzzyEntry, alt) == 0, "SchemeFuzzyEntry.alt offset");
static_assert(offsetof(SchemeFuzzyEntry, altCount) == 6, "SchemeFuzzyEntry.altCount offset");
static_assert(sizeof(SchemePrefixEntry) == 4, "SchemePrefixEntry must be 4 bytes");
static_assert(sizeof(SchemeShuangpinMeta) == 4, "SchemeShuangpinMeta must be 4 bytes");

/// scheme.bin 尾部 CRC 字节数。
inline constexpr u32 kSchemeEndCrcBytes = 4;

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_DICTFORMAT_H_
