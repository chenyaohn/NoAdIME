// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_CONSTANTS_H_
#define NOADIME_COMMON_CONSTANTS_H_

#include <cstdint>

#include "common/Types.h"

namespace noadime {

// ---------------------------------------------------------------------------
// 输入与候选（ARCHITECTURE 16.2：本文件是唯一常量来源，禁止散落魔数）
// ---------------------------------------------------------------------------

/// 全拼最长编码长度（双拼 ≤ 12 亦被此上限覆盖，见 E-11）。
inline constexpr int kMaxCodeLen = 32;

/// 全拼字母串长度上限。与 kMaxCodeLen 是**不同量纲**，不可互换。
/// 双拼每 2 键最多展开 6 字母（2 字母声母 zh/ch/sh + 4 字母韵母 iang/uang/iong），
/// 32 键最多 96 字母，故取 kMaxCodeLen * 4 留余量。
inline constexpr int kMaxLetterLen = kMaxCodeLen * 4;
static_assert(kMaxLetterLen >= kMaxCodeLen * 3,
              "kMaxLetterLen must cover shuangpin 6-letter expansion");

/// 每页候选数（PRD 5.1）。
inline constexpr int kPageSize = 9;

/// 最大页数（PRD 5.1）。
inline constexpr int kMaxPages = 5;

/// 候选总数上限 = 9 × 5（PRD 5.1）。
inline constexpr int kMaxCandidates = kPageSize * kMaxPages;

/// posting 扫描上限（性能预算内，见 5.5）。
inline constexpr int kScanPerKey = 256;

/// 模糊音变体上限（5.2）。
inline constexpr int kMaxFuzzyVariants = 16;

/// 错拼变体上限（5.3）。
inline constexpr int kMaxTypoVariants = 24;

/// 备选分段上限（Segmenter，见 5.2 "最多 4 种"）。
inline constexpr int kMaxSegmentAlternatives = 4;

/// 编码串允许的最大音节数（32 个 1 字母音节，覆盖 kMaxCodeLen）。
inline constexpr int kMaxSegSyllables = kMaxCodeLen;

/// 短语表条目上限（7.2，5000 行 → < 5 ms）。
inline constexpr int kMaxPhraseEntries = 5000;

// ---------------------------------------------------------------------------
// 词库与导入
// ---------------------------------------------------------------------------

/// 单个词条 UTF-8 字节上限（16.5）。
inline constexpr int kMaxWordBytes = 255;

/// 单条拼音键字母数上限（16.5，与 kMaxCodeLen 一致）。
inline constexpr int kMaxPinyinKeyLen = 32;

/// 权重上界（16.5，0 … 4,000,000,000）。
inline constexpr u32 kMaxWeight = 4000000000u;

/// 词库体积目标值（**非硬门槛**，裁决 A2）。
inline constexpr u64 kDictTargetBytes = 20ull * 1024ull * 1024ull;

/// 导入单文件上限（Q-6）。
inline constexpr u64 kImportMaxBytes = 100ull * 1024ull * 1024ull;

/// 导入条目上限（Q-6）。
inline constexpr u32 kImportMaxEntries = 2000000u;

/// 哈希槽装载率（百分比），用于计算 2 的幂槽数。
inline constexpr int kSlotLoadFactorPercent = 78;

/// 用户词频硬上限（Q-3）。
inline constexpr int kUserFreqMaxEntries = 100000;

/// 用户词频淘汰比例（百分比，Q-3：一次淘汰 5%）。
inline constexpr int kUserFreqEvictPercent = 5;

/// 用户词频落盘延迟（4.5：距上次写 > 3 s）。
inline constexpr int kUserFreqFlushDelayMs = 3000;

/// 用户词频 bump 权重增量。
inline constexpr u32 kUserFreqBumpDelta = 1u;

// ---------------------------------------------------------------------------
// 日志与计时
// ---------------------------------------------------------------------------

/// 单个日志文件上限（N-22）。
inline constexpr u64 kLogMaxBytes = 5ull * 1024ull * 1024ull;

/// Shift 单按切换中英的最大持续时间（PRD 5.3）。
inline constexpr int kShiftToggleMaxMs = 1000;

/// 文件变更防抖（7.2）。
inline constexpr int kDebounceMs = 300;

/// 原子替换重试次数与间隔（FileUtil）。
inline constexpr int kAtomicReplaceRetries = 5;
inline constexpr int kAtomicReplaceRetryDelayMs = 20;

// ---------------------------------------------------------------------------
// 语言与注册（只读常量，供 TSF 层与注册助手共用）
// ---------------------------------------------------------------------------

/// zh-CN LANGID（2.6）。
inline constexpr u32 kLangIdZhCn = 0x00000804u;

/// 分号键的**输入字符**本身（A6 判定输入）。
///
/// 这不是键位映射字面量：它不表示"哪个韵母映射到分号"（那类信息只存在于
/// `scheme.bin`，见 A1）。A6 的判定式是 `(末位键, 本字符)` 能否构成合法音节，
/// 因此本字符必须作为判定的第二个输入出现。
inline constexpr char kSemicolonInputKey = ';';

// ---------------------------------------------------------------------------
// UI 规格（ARCHITECTURE 8.2，@96 dpi 基准；其他 DPI 由 MulDiv 精确缩放）
// ---------------------------------------------------------------------------

inline constexpr int kUiPaddingX = 10;
inline constexpr int kUiPaddingY = 6;
inline constexpr int kUiItemGap = 14;
inline constexpr int kUiNumberGap = 4;
inline constexpr int kUiCornerRadius = 6;
inline constexpr int kUiShadowOffset = 2;
inline constexpr int kUiShadowBlur = 8;
inline constexpr int kUiFontPx = 15;
inline constexpr int kUiMinCandidateWidthPx = 24;
inline constexpr int kUiBadgeTopOffsetPx = 2;
inline constexpr int kUiBorderPx = 1;
inline constexpr int kUiPagerGapPx = 10;
inline constexpr int kUiMaxWindowWidthPx = 700;

/// 配色（0xAARRGGBB）。仅高对比度时替换为系统色（Q-5）。
inline constexpr u32 kUiColorBackground = 0xF2FFFFFFu;
inline constexpr u32 kUiColorBorder = 0xFFD0D0D0u;
inline constexpr u32 kUiColorText = 0xFF202020u;
inline constexpr u32 kUiColorIndexText = 0xFF808080u;
inline constexpr u32 kUiColorBadge = 0xFFC05000u;
inline constexpr u32 kUiColorHighlight = 0xFFE8F0FEu;
inline constexpr u32 kUiColorShadow = 0x40000000u;

}  // namespace noadime

#endif  // NOADIME_COMMON_CONSTANTS_H_
