// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 模糊音与错拼变体（5.2 / 5.3）：7 组规则 ×3 例、三类错拼 ×3 例、误纠控制。

#include <string>
#include <vector>

#include "TestEnv.h"
#include "TestFramework.h"
#include "core/pinyin/SchemeTables.h"
#include "core/pinyin/Segmenter.h"
#include "core/pinyin/VariantGen.h"

using noadime::core::SegResult;
using noadime::core::Segmenter;
using noadime::core::VariantGen;

namespace {

bool Contains(const std::string* items, int count, const char* needle) {
  for (int i = 0; i < count; ++i) {
    if (items[i] == needle) {
      return true;
    }
  }
  return false;
}

/// 生成某字母串的模糊变体集合。
int FuzzyOf(const char* letters, std::string* out, int maxOut) {
  const Segmenter segmenter(noadime::test::Scheme());
  const VariantGen generator(noadime::test::Scheme());
  const SegResult segmentation = segmenter.Segment(letters);
  return generator.FuzzyVariants(segmentation, out, maxOut);
}

}  // namespace

NA_TEST_CASE(fuzzy_seven_rules) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  std::string out[noadime::kMaxFuzzyVariants];

  // 1) zh ↔ z：zhi → zi
  int count = FuzzyOf("zhi", out, noadime::kMaxFuzzyVariants);
  NA_CHECK(Contains(out, count, "zi"));
  // 2) ch ↔ c：chi → ci
  count = FuzzyOf("chi", out, noadime::kMaxFuzzyVariants);
  NA_CHECK(Contains(out, count, "ci"));
  // 3) sh ↔ s：shi → si
  count = FuzzyOf("shi", out, noadime::kMaxFuzzyVariants);
  NA_CHECK(Contains(out, count, "si"));
  // 4) n ↔ l：ni → li
  count = FuzzyOf("ni", out, noadime::kMaxFuzzyVariants);
  NA_CHECK(Contains(out, count, "li"));
  // 5) in ↔ ing：xin → xing
  count = FuzzyOf("xin", out, noadime::kMaxFuzzyVariants);
  NA_CHECK(Contains(out, count, "xing"));
  // 6) en ↔ eng：fen → feng
  count = FuzzyOf("fen", out, noadime::kMaxFuzzyVariants);
  NA_CHECK(Contains(out, count, "feng"));
  // 7) an ↔ ang：xian → xiang（韵母后缀替换，不要求整音节相等）
  count = FuzzyOf("xian", out, noadime::kMaxFuzzyVariants);
  NA_CHECK(Contains(out, count, "xiang"));
}

NA_TEST_CASE(fuzzy_variants_exclude_original_and_are_bounded) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  std::string out[noadime::kMaxFuzzyVariants];
  const int count = FuzzyOf("zhi", out, noadime::kMaxFuzzyVariants);
  NA_CHECK(count >= 1);
  NA_CHECK(count <= noadime::kMaxFuzzyVariants);
  NA_CHECK(!Contains(out, count, "zhi"));
}

NA_TEST_CASE(typo_three_kinds) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const VariantGen generator(noadime::test::Scheme());
  std::string out[noadime::kMaxTypoVariants];

  // 三重误纠控制 (c)：变体必须"可被音节表完全分段"，否则丢弃（5.3）。
  // 因此下面每个期望值都必须是**真实可分段**的串，而不是任意单字符编辑。

  // ① 相邻颠倒：tian( ti+an ) 末两字符互换 → tina( ti+na )
  int count = generator.TypoVariants("tian", out, noadime::kMaxTypoVariants);
  NA_CHECK(Contains(out, count, "tina"));

  // ② 漏字母：ming → min
  count = generator.TypoVariants("ming", out, noadime::kMaxTypoVariants);
  NA_CHECK(Contains(out, count, "min"));

  // ③ 多字母：ming 末位补一个能作音节首的字母 → minga( ming+a )
  count = generator.TypoVariants("ming", out, noadime::kMaxTypoVariants);
  NA_CHECK(Contains(out, count, "minga"));

  // 反例（误纠控制 c 的可判定形式）：mign / mingg 都分不出音节，必须被丢弃。
  count = generator.TypoVariants("ming", out, noadime::kMaxTypoVariants);
  NA_CHECK(!Contains(out, count, "mign"));
  NA_CHECK(!Contains(out, count, "mingg"));
}

NA_TEST_CASE(typo_variants_respect_limits_and_segmentability) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const VariantGen generator(noadime::test::Scheme());
  const Segmenter segmenter(noadime::test::Scheme());
  std::string out[noadime::kMaxTypoVariants];
  const int count = generator.TypoVariants("zhongguo", out, noadime::kMaxTypoVariants);
  NA_CHECK(count <= noadime::kMaxTypoVariants);
  // 注意：zhongguo = z h o n g g u o = **8** 个字母（不是 9）。
  const std::string original = "zhongguo";
  const int originalLength = static_cast<int>(original.size());
  for (int i = 0; i < count; ++i) {
    const int length = static_cast<int>(out[i].size());
    const int delta = length > originalLength ? length - originalLength
                                              : originalLength - length;
    NA_CHECK(delta <= 1);
    NA_CHECK(segmenter.Segment(out[i]).complete);
    NA_CHECK(out[i] != "zhongguo");
  }
}

NA_TEST_CASE(typo_variants_are_empty_for_short_input) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const VariantGen generator(noadime::test::Scheme());
  std::string out[noadime::kMaxTypoVariants];
  // 单字母不做错拼扩展（误纠控制）。
  NA_CHECK_EQ(generator.TypoVariants("a", out, noadime::kMaxTypoVariants), 0);
}
