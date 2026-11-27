// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tools/dictc/DiagCommand.h"

#include <cstdio>

#include <set>
#include <string>

#include "common/ErrorCode.h"
#include "common/FileUtil.h"
#include "common/Time.h"
#include "core/dict/DictFile.h"
#include "core/pinyin/SchemeTables.h"

namespace noadime {
namespace tools {

int DiagCommand::Run(const std::wstring& dictPath, const std::wstring& schemePath) noexcept {
  core::DictFile file;
  if (!file.Open(dictPath)) {
    std::fprintf(stderr, "error: cannot open dictionary (%s)\n",
                 ErrorCodeName(file.LastError()));
    return static_cast<int>(ErrorCode::DictCorrupt);
  }

  const core::DictHeader& header = file.Header();
  std::printf("dictionary: %ls\n", dictPath.c_str());
  std::printf("  size            : %llu bytes\n",
              static_cast<unsigned long long>(FileSize(dictPath)));
  std::printf("  version         : %u.%u\n", static_cast<unsigned>(header.verMajor),
              static_cast<unsigned>(header.verMinor));
  std::printf("  entries         : %u\n", file.EntryCount());
  std::printf("  postings        : %u\n", file.PostingCount());
  std::printf("  keys            : %u\n", file.KeyCount());
  std::printf("  slots           : %u\n", file.SlotCount());
  std::printf("  flags           : 0x%08X\n", header.flags);
  std::printf("  source flags    : 0x%08X\n", header.sourceFlags);
  std::printf("  source note     : %.16s\n", header.sourceNote);
  std::printf("  build time      : %lld\n", static_cast<long long>(header.buildTimeUnix));
  std::printf("  payload crc ok  : %s\n", file.VerifyPayloadCrc() ? "yes" : "NO");

  // 抽样词条（最多 8 条）。
  int sampled = 0;
  std::printf("  sample entries  :\n");
  file.ForEachEntry([&sampled](StringView letters, std::string_view word, u32 weight) {
    if (sampled < 8) {
      std::printf("    %-24.*s %-12.*s %u\n", static_cast<int>(letters.size()), letters.data(),
                  static_cast<int>(word.size()), word.data(), weight);
    }
    ++sampled;
  });

  // 未识别音节：与导入校验使用同一个 `Segmentable` 判定。
  core::SchemeTables scheme;
  if (!scheme.Open(schemePath)) {
    std::printf("  scheme.bin      : not found (segmentation check skipped)\n");
    file.Close();
    return static_cast<int>(ErrorCode::Ok);
  }
  std::printf("  syllables       : %u\n", static_cast<unsigned>(scheme.SyllableCount()));

  std::set<std::string> bad;
  file.ForEachEntry([&scheme, &bad](StringView letters, std::string_view, u32) {
    if (bad.size() >= 32) {
      return;
    }
    if (!letters.empty() && !scheme.Segmentable(letters)) {
      bad.insert(std::string(letters));
    }
  });
  if (bad.empty()) {
    std::printf("  unsegmentable   : none\n");
  } else {
    std::printf("  unsegmentable   : %zu (showing up to 32)\n", bad.size());
    for (const std::string& key : bad) {
      std::printf("    %s\n", key.c_str());
    }
  }

  file.Close();
  return static_cast<int>(ErrorCode::Ok);
}

}  // namespace tools
}  // namespace noadime
