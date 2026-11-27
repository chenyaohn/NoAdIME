// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tools/dictc/Preview.h"

#include <cstring>
#include <iostream>
#include <string>

namespace noadime {
namespace tools {
namespace {

/// 错误码 → ASCII 名称（CLI 输出统一用 ASCII，避免控制台代码页问题）。
const char* CodeName(ErrorCode code) noexcept {
  return ErrorCodeName(code);
}

}  // namespace

void Preview::Print(const ImportStats& stats, std::FILE* out) noexcept {
  if (out == nullptr) {
    return;
  }
  std::fprintf(out, "---- import preview ----\n");
  std::fprintf(out, "parsed            : %u\n", stats.parsedEntries);
  std::fprintf(out, "accepted          : %u\n", stats.acceptedEntries);
  std::fprintf(out, "new               : %u\n", stats.newEntries);
  std::fprintf(out, "updated           : %u\n", stats.updatedEntries);
  std::fprintf(out, "skipped(duplicate): %u\n", stats.skippedDuplicates);
  std::fprintf(out, "rejected          : %u\n", stats.rejectedEntries);
  std::fprintf(out, "total after merge : %u\n", stats.totalAfterMerge);
  if (stats.firstErrorCode != ErrorCode::Ok) {
    std::fprintf(out, "first error       : %s at line %u (%s)\n", CodeName(stats.firstErrorCode),
                 stats.firstErrorLine, stats.firstErrorDetail.c_str());
  }
  std::fprintf(out, "------------------------\n");
  std::fflush(out);
}

bool Preview::Confirm(bool assumeYes) noexcept {
  if (assumeYes) {
    std::fputs("--yes given, skipping confirmation\n", stdout);
    std::fflush(stdout);
    return true;
  }
  std::fputs("Type 'y' to write these entries into user.dict, anything else to abort: ", stdout);
  std::fflush(stdout);
  std::string line;
  if (!std::getline(std::cin, line)) {
    return false;  // EOF：视为取消
  }
  return line.size() == 1 && (line[0] == 'y' || line[0] == 'Y');
}

}  // namespace tools
}  // namespace noadime
