// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 自定义短语（7.1 / U4）：三列解析、行号定位、同编码多行、重复 last-wins、含 TAB 拒绝。

#include <string>

#include "TestEnv.h"
#include "TestFramework.h"
#include "common/FileUtil.h"
#include "core/phrase/PhraseStore.h"

using noadime::core::PhraseLoadResult;
using noadime::core::PhraseSpan;
using noadime::core::PhraseStore;

namespace {

std::wstring WritePhraseFile(const char* name, const char* content) {
  const std::wstring dir = noadime::JoinPath(noadime::test::InstallDir(), L"tmp");
  (void)noadime::EnsureDirectory(dir);
  const std::string narrow(name);
  const std::wstring path = noadime::JoinPath(dir, std::wstring(narrow.begin(), narrow.end()));
  if (!noadime::WriteFileAll(
          path, noadime::ByteSpan(reinterpret_cast<const noadime::u8*>(content),
                                  std::char_traits<char>::length(content)))) {
    return std::wstring();
  }
  return path;
}

}  // namespace

NA_TEST_CASE(phrase_loads_three_columns) {
  const char kContent[] =
      "# comment\n"
      "\n"
      "你好世界\tnhsj\t100\n"
      "中国共产党\tzgcd\t50\n";
  const std::wstring path = WritePhraseFile("phrases-ok.txt", kContent);
  NA_REQUIRE(!path.empty());
  const PhraseLoadResult result = PhraseStore::Load(path);
  NA_CHECK_EQ(static_cast<int>(result.code), static_cast<int>(noadime::ErrorCode::Ok));
  NA_REQUIRE(result.table != nullptr);
  NA_CHECK_EQ(result.table->Count(), 2u);

  const PhraseSpan span = result.table->Lookup("nhsj");
  NA_REQUIRE(span.count == 1u);
  NA_CHECK_EQ(span.data[0].text, std::string("你好世界"));
  NA_CHECK_EQ(span.data[0].weight, 100u);
}

NA_TEST_CASE(phrase_rejects_tab_inside_phrase_with_line_number) {
  // 第 2 行有 4 列 → 整文件拒绝，并定位到第 2 行。
  const char kContent[] =
      "好\thao\t1\n"
      "坏\t词\tha\t1\n";
  const std::wstring path = WritePhraseFile("phrases-badtabs.txt", kContent);
  NA_REQUIRE(!path.empty());
  const PhraseLoadResult result = PhraseStore::Load(path);
  NA_CHECK(result.code != noadime::ErrorCode::Ok);
  NA_CHECK_EQ(result.line, 2u);
  NA_CHECK(result.table == nullptr);
}

NA_TEST_CASE(phrase_rejects_bad_weight_and_bad_code) {
  const char kWeight[] = "好\thao\tnot-a-number\n";
  const std::wstring pathWeight = WritePhraseFile("phrases-badweight.txt", kWeight);
  NA_REQUIRE(!pathWeight.empty());
  NA_CHECK(PhraseStore::Load(pathWeight).code != noadime::ErrorCode::Ok);

  const char kCode[] = "好\th4o\t1\n";
  const std::wstring pathCode = WritePhraseFile("phrases-badcode.txt", kCode);
  NA_REQUIRE(!pathCode.empty());
  NA_CHECK(PhraseStore::Load(pathCode).code != noadime::ErrorCode::Ok);
}

NA_TEST_CASE(phrase_same_code_multiple_rows_and_last_wins) {
  const char kContent[] =
      "你好\tnh\t10\n"
      "拟好\tnh\t90\n"
      "你好\tnh\t99\n";
  const std::wstring path = WritePhraseFile("phrases-dups.txt", kContent);
  NA_REQUIRE(!path.empty());
  const PhraseLoadResult result = PhraseStore::Load(path);
  NA_REQUIRE(result.code == noadime::ErrorCode::Ok);
  NA_REQUIRE(result.table != nullptr);
  // 同编码多行合法：两条不同短语都保留，按权重降序。
  const PhraseSpan span = result.table->Lookup("nh");
  NA_CHECK_EQ(span.count, 2u);
  if (span.count == 2) {
    NA_CHECK(span.data[0].weight >= span.data[1].weight);
    // 重复短语 last-wins：权重被后一行覆盖为 99。
    NA_CHECK_EQ(span.data[0].weight, 99u);
  }
}

NA_TEST_CASE(phrase_missing_file_reports_not_found) {
  const std::wstring dir = noadime::JoinPath(noadime::test::InstallDir(), L"tmp");
  const std::wstring path = noadime::JoinPath(dir, L"phrases-absent.txt");
  (void)noadime::DeleteFileQuiet(path);
  const PhraseLoadResult result = PhraseStore::Load(path);
  NA_CHECK_EQ(static_cast<int>(result.code), static_cast<int>(noadime::ErrorCode::FileNotFound));
}
