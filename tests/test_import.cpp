// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 导入解析与事务（6.1~6.3 / T02-S5）：合法/非法样例、四类计数、原子替换。

#include <string>

#include "TestEnv.h"
#include "TestFramework.h"
#include "common/FileUtil.h"
#include "core/dict/DictFile.h"
#include "core/dict/DictValidator.h"
#include "core/pinyin/SchemeTables.h"
#include "tools/dictc/AtomicReplace.h"
#include "tools/dictc/parsers/ParserRegistry.h"
#include "tools/dictc/parsers/PlainTextParser.h"
#include "tools/dictc/parsers/RimeYamlParser.h"

using noadime::core::DictValidator;
using noadime::tools::ParseContext;
using noadime::tools::ParseOutcome;
using noadime::tools::ParserRegistry;
using noadime::tools::PlainTextParser;
using noadime::tools::RimeYamlParser;

namespace {

ParseOutcome ParsePlain(const char* text, noadime::u32 maxEntries = noadime::kImportMaxEntries) {
  ParseContext context;
  context.content = noadime::StringView(text);
  context.scheme = noadime::test::SchemeReady() ? &noadime::test::Scheme() : nullptr;
  context.maxEntries = maxEntries;
  return PlainTextParser().Parse(context);
}

ParseOutcome ParseYaml(const char* text) {
  ParseContext context;
  context.content = noadime::StringView(text);
  context.scheme = noadime::test::SchemeReady() ? &noadime::test::Scheme() : nullptr;
  return RimeYamlParser().Parse(context);
}

}  // namespace

NA_TEST_CASE(import_plain_text_accepts_valid_rows) {
  const char kValid[] =
      "# comment line\n"
      "\n"
      "你好\tnihao\t100\n"
      "世界 shijie 90\n"          // 空格分隔
      "中国\tzhongguo\n"          // 权重省略 → 默认 1
      "西安\txi'an\t50\n";        // 隔音符被折叠
  const ParseOutcome outcome = ParsePlain(kValid);
  NA_CHECK_EQ(static_cast<int>(outcome.code), static_cast<int>(noadime::ErrorCode::Ok));
  NA_CHECK_EQ(static_cast<int>(outcome.entries.size()), 4);
  NA_REQUIRE(outcome.entries.size() == 4);
  NA_CHECK_EQ(outcome.entries[0].word, std::string("你好"));
  NA_CHECK_EQ(outcome.entries[0].pinyin, std::string("nihao"));
  NA_CHECK_EQ(outcome.entries[0].weight, 100u);
  NA_CHECK_EQ(outcome.entries[1].weight, 90u);
  NA_CHECK_EQ(outcome.entries[2].weight, 1u);
  NA_CHECK_EQ(outcome.entries[3].pinyin, std::string("xian"));
  NA_CHECK_EQ(outcome.skippedLines, 2u);  // 注释 + 空行
}

NA_TEST_CASE(import_rejects_ten_kinds_of_invalid_input) {
  // ① 只有一列
  NA_CHECK_EQ(static_cast<int>(ParsePlain("你好\n").code),
              static_cast<int>(noadime::ErrorCode::BadEncoding));
  // ② 拼音含非 a-z 字符
  NA_CHECK_EQ(static_cast<int>(ParsePlain("你\tn1-hao\t1\n").code),
              static_cast<int>(noadime::ErrorCode::BadPinyin));
  // ③ 拼音列为空（分隔符连写 → 解析器只看到 2 列或空拼音）
  NA_CHECK(ParsePlain("你\t\t1\n").code != noadime::ErrorCode::Ok);
  // ④ 权重非数字
  NA_CHECK_EQ(static_cast<int>(ParsePlain("你\tni\tabc\n").code),
              static_cast<int>(noadime::ErrorCode::BadWeight));
  // ⑤ 权重越界（> 4,000,000,000）
  NA_CHECK_EQ(static_cast<int>(ParsePlain("你\tni\t4000000001\n").code),
              static_cast<int>(noadime::ErrorCode::BadWeight));
  // ⑥ 非法 UTF-8 字节
  const char kBadUtf8[] = "你\tni\t1\n\xFF\xFE\n";
  NA_CHECK_EQ(static_cast<int>(ParsePlain(kBadUtf8).code),
              static_cast<int>(noadime::ErrorCode::BadEncoding));
  // ⑦ 条目数超限（maxEntries=1）
  NA_CHECK_EQ(static_cast<int>(ParsePlain("你\tni\t1\n我\two\t1\n", 1).code),
              static_cast<int>(noadime::ErrorCode::TooManyEntries));
  // ⑧ Rime YAML 缺少 `...` 词条区
  NA_CHECK_EQ(static_cast<int>(ParseYaml("---\nname: test\n").code),
              static_cast<int>(noadime::ErrorCode::UnsupportedFormat));
  // ⑨ `.scel` 显式拒绝
  noadime::ErrorCode reason = noadime::ErrorCode::Ok;
  NA_CHECK(ParserRegistry::Instance().Pick(L"x.scel", "", &reason) == nullptr);
  NA_CHECK_EQ(static_cast<int>(reason),
              static_cast<int>(noadime::ErrorCode::UnsupportedFormat));
  // ⑩ 未知扩展名同样拒绝（不猜格式）
  reason = noadime::ErrorCode::Ok;
  NA_CHECK(ParserRegistry::Instance().Pick(L"x.dat", "", &reason) == nullptr);
  NA_CHECK_EQ(static_cast<int>(reason),
              static_cast<int>(noadime::ErrorCode::UnsupportedFormat));
}

NA_TEST_CASE(import_validator_rejects_bad_entries) {
  DictValidator validator;
  validator.SetScheme(noadime::test::SchemeReady() ? &noadime::test::Scheme() : nullptr);

  noadime::core::RawEntry emptyWord;
  emptyWord.pinyin = "ni";
  noadime::core::ParseError error;
  NA_CHECK(validator.Validate(emptyWord, &error) != noadime::ErrorCode::Ok);

  noadime::core::RawEntry tooLong;
  tooLong.word.assign(300, 'a');
  tooLong.pinyin = "ni";
  validator.Reset();
  NA_CHECK(validator.Validate(tooLong, &error) != noadime::ErrorCode::Ok);

  noadime::core::RawEntry controlChar;
  controlChar.word = std::string("a\x01" "b", 3);
  controlChar.pinyin = "ni";
  validator.Reset();
  NA_CHECK(validator.Validate(controlChar, &error) != noadime::ErrorCode::Ok);

  noadime::core::RawEntry badPinyin;
  badPinyin.word = "你";
  badPinyin.pinyin = "zzzz";
  validator.Reset();
  if (noadime::test::SchemeReady()) {
    NA_CHECK(validator.Validate(badPinyin, &error) != noadime::ErrorCode::Ok);
  }
}

NA_TEST_CASE(import_yaml_reads_only_entry_section) {
  const char kYaml[] =
      "---\n"
      "name: test\n"
      "version: \"1.0\"\n"
      "columns:\n"
      "  - text\n"
      "  - code\n"
      "...\n"
      "你好	nihao	10\n"
      "世界	shijie	9\n";
  const ParseOutcome outcome = ParseYaml(kYaml);
  NA_CHECK_EQ(static_cast<int>(outcome.code), static_cast<int>(noadime::ErrorCode::Ok));
  NA_CHECK_EQ(static_cast<int>(outcome.entries.size()), 2);
  NA_REQUIRE(outcome.entries.size() == 2);
  NA_CHECK_EQ(outcome.entries[0].word, std::string("你好"));
  NA_CHECK_EQ(outcome.entries[1].pinyin, std::string("shijie"));
}

NA_TEST_CASE(import_atomic_replace_keeps_old_file_on_failure) {
  const std::wstring path = noadime::test::WriteTempDict("atomic.dict", "你\tni\t1\n");
  NA_REQUIRE(!path.empty());
  const noadime::u64 before = noadime::FileSize(path);
  NA_CHECK(before > 0);

  // 提交垃圾字节：自检必须失败，且目标文件保持原样。
  const char garbage[] = "not a dictionary";
  const noadime::ErrorCode code = noadime::tools::AtomicReplace::Commit(
      path,
      noadime::ByteSpan(reinterpret_cast<const noadime::u8*>(garbage), sizeof(garbage) - 1),
      noadime::ParentDirectory(path));
  NA_CHECK_EQ(static_cast<int>(code), static_cast<int>(noadime::ErrorCode::CompileFailed));
  NA_CHECK_EQ(noadime::FileSize(path), before);

  // 目标文件仍然可打开（没被写坏）。
  noadime::core::DictFile file;
  NA_CHECK(file.Open(path));
  file.Close();
}

NA_TEST_CASE(import_atomic_replace_succeeds_with_valid_bytes) {
  const std::wstring path = noadime::test::WriteTempDict("atomic-ok.dict", "你\tni\t1\n");
  NA_REQUIRE(!path.empty());
  const std::wstring source = noadime::test::WriteTempDict("atomic-src.dict", "我\two\t2\n");
  NA_REQUIRE(!source.empty());

  std::string bytes;
  NA_REQUIRE(noadime::ReadFileAtMost(source, noadime::kImportMaxBytes, bytes, nullptr));
  const noadime::ErrorCode code = noadime::tools::AtomicReplace::Commit(
      path, noadime::ByteSpan(reinterpret_cast<const noadime::u8*>(bytes.data()), bytes.size()),
      noadime::ParentDirectory(path));
  NA_CHECK_EQ(static_cast<int>(code), static_cast<int>(noadime::ErrorCode::Ok));

  noadime::core::DictFile file;
  NA_REQUIRE(file.Open(path));
  NA_CHECK(!file.LookupExact("wo").empty());
  file.Close();
}
