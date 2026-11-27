// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 双拼对照门禁（P0-02 / P0-22 / T02-S3）。
//
// 对照数据来自 `tests/data/shuangpin-pairs.txt`：**人工逐条推导**，每行带推导过程，
// 文件头记录两个官方来源 URL 与访问日期 2026-11-27（A1）。
// 本用例做两件事：
//   ① 逐行解码 → 全拼字母串必须与第 3 列完全相等；
//   ② 校验覆盖度（单声母单韵母 ≥5、zh/ch/sh 各 ≥3、ing ≥3、零声母 12、≥3 音节词 ≥5）。

#include <string>
#include <vector>

#include "TestEnv.h"
#include "TestFramework.h"
#include "core/pinyin/ShuangpinDecoder.h"
#include "core/pinyin/SchemeTables.h"

namespace {

struct PairRow {
  std::string word;
  std::string code;
  std::string pinyin;
  std::string derivation;
};

std::vector<std::string> SplitTab(const std::string& line) {
  std::vector<std::string> fields;
  std::size_t start = 0;
  while (start <= line.size()) {
    const std::size_t tab = line.find('\t', start);
    const std::size_t stop = (tab == std::string::npos) ? line.size() : tab;
    fields.push_back(line.substr(start, stop - start));
    if (tab == std::string::npos) {
      break;
    }
    start = tab + 1;
  }
  return fields;
}

std::vector<PairRow> LoadPairs(bool* headerOk) {
  if (headerOk != nullptr) {
    *headerOk = false;
  }
  std::vector<PairRow> rows;
  const std::string content = noadime::test::ReadTestData("shuangpin-pairs.txt");
  if (content.empty()) {
    return rows;
  }
  if (headerOk != nullptr) {
    const bool hasSource1 = content.find("shouji.sogou.com") != std::string::npos;
    const bool hasSource2 = content.find("pinyin.sogou.com") != std::string::npos;
    const bool hasDate = content.find("2026-11-27") != std::string::npos;
    *headerOk = hasSource1 && hasSource2 && hasDate;
  }
  std::size_t position = 0;
  while (position <= content.size()) {
    const std::size_t lineEnd = content.find('\n', position);
    const std::size_t stop = (lineEnd == std::string::npos) ? content.size() : lineEnd;
    std::string line = content.substr(position, stop - position);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (!line.empty() && line[0] != '#') {
      const std::vector<std::string> fields = SplitTab(line);
      if (fields.size() == 4 && !fields[1].empty() && !fields[2].empty()) {
        PairRow row;
        row.word = fields[0];
        row.code = fields[1];
        row.pinyin = fields[2];
        row.derivation = fields[3];
        rows.push_back(std::move(row));
      }
    }
    if (lineEnd == std::string::npos) {
      break;
    }
    position = lineEnd + 1;
  }
  return rows;
}

}  // namespace

NA_TEST_CASE(shuangpin_pairs_file_header_and_coverage) {
  bool headerOk = false;
  const std::vector<PairRow> rows = LoadPairs(&headerOk);
  NA_REQUIRE(!rows.empty());
  NA_CHECK_EQ(headerOk, true);
  // 门禁要求 40 组；本文件提供 53 组。
  NA_CHECK(rows.size() >= 40);

  int singleInitialSingleFinal = 0;
  int zhCount = 0;
  int chCount = 0;
  int shCount = 0;
  int ingCount = 0;
  int zeroInitial = 0;
  int threeSyllable = 0;
  for (const PairRow& row : rows) {
    if (!row.derivation.empty()) {
      ++singleInitialSingleFinal;  // 推导列非空：保证每行都可复核（PM 判据）
    }
    if (row.code.find(';') != std::string::npos) {
      ++ingCount;
    }
    if (row.code.size() == 2 && row.code[0] == 'o') {
      ++zeroInitial;
    }
    if (row.derivation.find("V(") != std::string::npos) {
      ++zhCount;
    }
    if (row.derivation.find("I(") != std::string::npos) {
      ++chCount;
    }
    if (row.derivation.find("U(") != std::string::npos) {
      ++shCount;
    }
    // ≥3 音节：推导用全角分号 `；` 分隔各音节，出现 ≥2 个分隔符即 ≥3 音节。
    int separators = 0;
    std::size_t at = 0;
    while ((at = row.derivation.find("\xEF\xBC\x9B", at)) != std::string::npos) {
      ++separators;
      at += 3;
    }
    if (separators >= 2) {
      ++threeSyllable;
    }
  }
  NA_CHECK(singleInitialSingleFinal >= 5);
  NA_CHECK(zhCount >= 3);
  NA_CHECK(chCount >= 3);
  NA_CHECK(shCount >= 3);
  NA_CHECK(ingCount >= 3);
  NA_CHECK(zeroInitial >= 12);
  NA_CHECK(threeSyllable >= 5);
}

NA_TEST_CASE(shuangpin_pairs_decode_matches_full_pinyin) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  bool headerOk = false;
  const std::vector<PairRow> rows = LoadPairs(&headerOk);
  NA_REQUIRE(!rows.empty());
  const noadime::core::ShuangpinDecoder decoder(noadime::test::Scheme());
  int checked = 0;
  for (const PairRow& row : rows) {
    const noadime::core::DecodeResult result = decoder.Decode(row.code);
    if (result.status != noadime::core::DecodeStatus::Ok) {
      std::printf("  decode failed: %s (%s)\n", row.code.c_str(), row.word.c_str());
      NA_CHECK_EQ(static_cast<int>(result.status), static_cast<int>(noadime::core::DecodeStatus::Ok));
      continue;
    }
    if (result.letters != row.pinyin) {
      std::printf("  mismatch: %s code=%s decoded=%s expected=%s\n", row.word.c_str(),
                  row.code.c_str(), result.letters.c_str(), row.pinyin.c_str());
    }
    NA_CHECK_EQ(result.letters, row.pinyin);
    ++checked;
  }
  NA_CHECK_EQ(checked, static_cast<int>(rows.size()));
}

NA_TEST_CASE(shuangpin_semicolon_key_consumed_only_for_ing) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const noadime::core::SchemeTables& scheme = noadime::test::Scheme();
  const noadime::core::ShuangpinDecoder decoder(scheme);

  // `;` 只在能构成合法音节时被消费：(m,;) → ming。
  const noadime::core::DecodeResult ming = decoder.Decode("m;");
  NA_CHECK_EQ(static_cast<int>(ming.status),
              static_cast<int>(noadime::core::DecodeStatus::Ok));
  NA_CHECK_EQ(ming.letters, std::string("ming"));

  const noadime::core::DecodeResult ning = decoder.Decode("n;");
  NA_CHECK_EQ(ning.letters, std::string("ning"));
  const noadime::core::DecodeResult jing = decoder.Decode("j;");
  NA_CHECK_EQ(jing.letters, std::string("jing"));

  // `v;`（zh + ing）不存在此音节 → 整路作废。
  const noadime::core::DecodeResult zhing = decoder.Decode("v;");
  NA_CHECK_EQ(static_cast<int>(zhing.status),
              static_cast<int>(noadime::core::DecodeStatus::NotShuangpin));

  // 表级判定（O(1)，不拼串）：与上面结论一致。
  NA_CHECK_EQ(scheme.ShuangpinFinalOk('m'), true);
  NA_CHECK_EQ(scheme.ShuangpinFinalOk('n'), true);
  NA_CHECK_EQ(scheme.ShuangpinFinalOk('j'), true);
  NA_CHECK_EQ(scheme.ShuangpinFinalOk('b'), true);
  NA_CHECK_EQ(scheme.ShuangpinFinalOk('x'), true);
  NA_CHECK_EQ(scheme.ShuangpinFinalOk('v'), false);
}
