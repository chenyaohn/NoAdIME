// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 二进制格式往返（13.1 / T02-S2）：偏移、CRC、查询、损坏降级。

#include <cstring>
#include <string>

#include "TestEnv.h"
#include "TestFramework.h"
#include "common/FileUtil.h"
#include "core/dict/DictCompiler.h"
#include "core/dict/DictFile.h"
#include "core/dict/DictFormat.h"

using noadime::core::DictCompiler;
using noadime::core::DictFile;
using noadime::core::RawEntry;

namespace {

RawEntry MakeEntry(const char* word, const char* pinyin, noadime::u32 weight) {
  RawEntry entry;
  entry.word = word;
  entry.pinyin = pinyin;
  entry.weight = weight;
  return entry;
}

std::string BuildSample() {
  DictCompiler compiler;
  compiler.SetSourceFlags(noadime::core::kSourceUserImport, "test");
  compiler.AddEntry(MakeEntry("你好", "nihao", 100));
  compiler.AddEntry(MakeEntry("你", "ni", 50));
  compiler.AddEntry(MakeEntry("好", "hao", 40));
  // 同词多拼音：共享同一 word_id。
  compiler.AddEntry(MakeEntry("行", "xing", 30));
  compiler.AddEntry(MakeEntry("行", "hang", 30));
  std::string bytes;
  return (compiler.Build(bytes) == noadime::ErrorCode::Ok) ? bytes : std::string();
}

}  // namespace

NA_TEST_CASE(format_header_offsets_and_crc) {
  const std::string bytes = BuildSample();
  NA_REQUIRE(!bytes.empty());
  NA_REQUIRE(bytes.size() >= sizeof(noadime::core::DictHeader));

  noadime::core::DictHeader header{};
  std::memcpy(&header, bytes.data(), sizeof(header));
  NA_CHECK_EQ(std::memcmp(header.magic, noadime::core::kDictMagic, 8), 0);
  NA_CHECK_EQ(header.verMajor, noadime::core::kDictVersionMajor);
  NA_CHECK_EQ(header.headerSize, noadime::core::kDictHeaderSize);
  NA_CHECK_EQ(static_cast<noadime::u64>(header.fileSize), static_cast<noadime::u64>(bytes.size()));
  NA_CHECK_EQ(header.entryCount, 4u);   // 你好 / 你 / 好 / 行（同词多拼音共享 word_id）
  NA_CHECK_EQ(header.keyCount, 5u);     // nihao / ni / hao / xing / hang
  NA_CHECK_EQ(header.postingCount, 5u);
  NA_CHECK_EQ(DictFile::ComputeHeaderCrc(header), header.headerCrc32);
}

NA_TEST_CASE(format_roundtrip_lookup) {
  const std::string bytes = BuildSample();
  NA_REQUIRE(!bytes.empty());
  const std::wstring path =
      noadime::test::WriteTempDict("format-roundtrip.dict", "你好\tnihao\t100\n");
  NA_REQUIRE(!path.empty());
  // WriteTempDict 已经生成合法文件；这里换成我们自己构造的字节，确保字节级一致。
  NA_REQUIRE(noadime::WriteFileAll(
      path, noadime::ByteSpan(reinterpret_cast<const noadime::u8*>(bytes.data()), bytes.size())));

  DictFile file;
  NA_REQUIRE(file.Open(path));
  NA_CHECK(file.IsValid());
  NA_CHECK(file.VerifyPayloadCrc());
  NA_CHECK(file.SelfCheck(32));

  const noadime::core::PostingSpan nihao = file.LookupExact("nihao");
  NA_CHECK_EQ(nihao.count, 1u);
  if (nihao.count == 1) {
    NA_CHECK_EQ(std::string(file.Word(nihao.wordIds[0])), std::string("你好"));
    NA_CHECK_EQ(file.Weight(nihao.wordIds[0]), 100u);
  }

  // 同词多拼音：xing 与 hang 都指向同一个"行"。
  const noadime::core::PostingSpan xing = file.LookupExact("xing");
  const noadime::core::PostingSpan hang = file.LookupExact("hang");
  NA_CHECK_EQ(xing.count, 1u);
  NA_CHECK_EQ(hang.count, 1u);
  if (xing.count == 1 && hang.count == 1) {
    NA_CHECK_EQ(xing.wordIds[0], hang.wordIds[0]);
  }
  NA_CHECK(file.LookupExact("does-not-exist").empty());
  file.Close();
}

NA_TEST_CASE(format_posting_is_sorted_by_weight_desc) {
  DictCompiler compiler;
  compiler.AddEntry(MakeEntry("A", "ce", 10));
  compiler.AddEntry(MakeEntry("B", "ce", 90));
  compiler.AddEntry(MakeEntry("C", "ce", 50));
  std::string bytes;
  NA_REQUIRE(compiler.Build(bytes) == noadime::ErrorCode::Ok);

  const std::wstring path =
      noadime::test::WriteTempDict("format-order.dict", "A\tce\t1\n");
  NA_REQUIRE(!path.empty());
  NA_REQUIRE(noadime::WriteFileAll(
      path, noadime::ByteSpan(reinterpret_cast<const noadime::u8*>(bytes.data()), bytes.size())));
  DictFile file;
  NA_REQUIRE(file.Open(path));
  const noadime::core::PostingSpan span = file.LookupExact("ce");
  NA_CHECK_EQ(span.count, 3u);
  for (noadime::u32 i = 1; i < span.count; ++i) {
    NA_CHECK(file.Weight(span.wordIds[i - 1]) >= file.Weight(span.wordIds[i]));
  }
  file.Close();
}

NA_TEST_CASE(format_corrupted_payload_is_detected) {
  std::string bytes = BuildSample();
  NA_REQUIRE(bytes.size() > 200);
  // 破坏词条池中间的一个字节（不动头部），尾 CRC 必须能发现。
  bytes[bytes.size() / 2] = static_cast<char>(bytes[bytes.size() / 2] ^ 0x5A);
  const std::wstring path = noadime::test::WriteTempDict("format-corrupt.dict", "x\ty\t1\n");
  NA_REQUIRE(!path.empty());
  NA_REQUIRE(noadime::WriteFileAll(
      path, noadime::ByteSpan(reinterpret_cast<const noadime::u8*>(bytes.data()), bytes.size())));

  DictFile file;
  const bool opened = file.Open(path);
  if (opened) {
    // 头仍然合法，但尾部 CRC 必须报错（不允许"静默接受损坏文件"）。
    NA_CHECK_EQ(file.VerifyPayloadCrc(), false);
    file.Close();
  }
}

NA_TEST_CASE(format_rejects_non_dict_bytes) {
  const std::wstring path = noadime::test::WriteTempDict("format-garbage.dict", "x\ty\t1\n");
  NA_REQUIRE(!path.empty());
  const char garbage[] = "THIS IS NOT A DICTIONARY FILE, IT IS JUST TEXT.";
  NA_REQUIRE(noadime::WriteFileAll(
      path, noadime::ByteSpan(reinterpret_cast<const noadime::u8*>(garbage), sizeof(garbage) - 1)));
  DictFile file;
  NA_CHECK_EQ(file.Open(path), false);
}
