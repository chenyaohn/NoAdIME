// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tools/dictc/ImportCommand.h"

#include <cstdio>

#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/Constants.h"
#include "common/FileUtil.h"
#include "common/Log.h"
#include "common/Paths.h"
#include "core/dict/DictCompiler.h"
#include "core/dict/DictFile.h"
#include "core/dict/DictFormat.h"
#include "core/dict/DictValidator.h"
#include "core/pinyin/SchemeTables.h"
#include "tools/dictc/AtomicReplace.h"
#include "tools/dictc/Preview.h"
#include "tools/dictc/parsers/ParserRegistry.h"

namespace noadime {
namespace tools {
namespace {

/// 既有 user.dict 的内存索引：编码 → (词 → 权重)。
using ExistingIndex = std::map<std::string, std::map<std::string, u32>>;

int Fail(ErrorCode code, const char* message) noexcept {
  std::fprintf(stderr, "error: %s (%s)\n", message, ErrorCodeName(code));
  std::fflush(stderr);
  NA_LOG_E(code, message);
  return static_cast<int>(code);
}

void LoadExisting(const std::wstring& path, ExistingIndex* index) noexcept {
  if (index == nullptr) {
    return;
  }
  core::DictFile file;
  if (!file.Open(path)) {
    return;  // 不存在或损坏：按"空索引"处理（损坏不会拖累导入）
  }
  file.ForEachEntry([index](StringView letters, std::string_view word, u32 weight) {
    if (letters.empty() || word.empty()) {
      return;
    }
    (*index)[std::string(letters)][std::string(word)] = weight;
  });
  file.Close();
}

}  // namespace

int ImportCommand::Run(const std::wstring& inputPath, bool assumeYes) noexcept {
  // ── [1] 预检
  if (inputPath.empty()) {
    return Fail(ErrorCode::Usage, "missing input file path");
  }
  if (!FileExists(inputPath)) {
    return Fail(ErrorCode::FileNotFound, "input file not found");
  }
  const u64 size = FileSize(inputPath);
  if (size == 0) {
    return Fail(ErrorCode::UnsupportedFormat, "input file is empty");
  }
  if (size > kImportMaxBytes) {
    return Fail(ErrorCode::FileTooLarge, "input file exceeds 100 MB");
  }

  std::string content;
  bool tooLarge = false;
  if (!ReadFileAtMost(inputPath, kImportMaxBytes, content, &tooLarge)) {
    if (tooLarge) {
      return Fail(ErrorCode::FileTooLarge, "input file exceeds 100 MB");
    }
    return Fail(ErrorCode::PermissionDenied, "cannot read input file");
  }

  // ── [1b] 解析器分派（扩展名 + 头部嗅探）
  const StringView head(content.data(), content.size() < 4096 ? content.size() : 4096);
  ErrorCode reason = ErrorCode::Ok;
  const IDictParser* parser = ParserRegistry::Instance().Pick(inputPath, head, &reason);
  if (parser == nullptr) {
    if (reason == ErrorCode::UnsupportedFormat) {
      return Fail(ErrorCode::UnsupportedFormat,
                  "unsupported format (scel is not supported; use .txt or Rime .yaml)");
    }
    return Fail(reason, "no parser available");
  }

  // ── 阶段表：解析
  const common::DataPaths& paths = common::Paths::Get();
  core::SchemeTables scheme;
  const bool hasScheme = scheme.Open(paths.schemeBin);
  if (!hasScheme) {
    std::fprintf(stderr, "warning: scheme.bin not found, pinyin segmentation check is skipped\n");
  }

  ParseContext context;
  context.content = StringView(content.data(), content.size());
  context.scheme = hasScheme ? &scheme : nullptr;
  context.maxEntries = kImportMaxEntries;

  const ParseOutcome parsed = parser->Parse(context);
  ImportStats stats;
  stats.parsedEntries = static_cast<u32>(parsed.entries.size());
  if (!parsed.Ok()) {
    stats.rejectedEntries = stats.parsedEntries;
    if (!parsed.errors.empty()) {
      stats.firstErrorLine = parsed.errors.front().line;
      stats.firstErrorCode = parsed.errors.front().code;
      stats.firstErrorDetail = parsed.errors.front().detail;
    } else {
      stats.firstErrorCode = parsed.code;
    }
    Preview::Print(stats, stdout);
    return Fail(parsed.code, parsed.truncatedByLimit ? "entry count exceeds 2000000"
                                                     : "parse failed");
  }

  // ── [3] 三层校验（整批拒绝）
  core::DictValidator validator;
  validator.SetScheme(hasScheme ? &scheme : nullptr);
  core::ParseError firstError;
  const ErrorCode validation = validator.ValidateBatch(parsed.entries, &firstError);
  if (validation != ErrorCode::Ok) {
    stats.acceptedEntries = 0;
    stats.rejectedEntries = stats.parsedEntries;
    stats.firstErrorLine = firstError.line;
    stats.firstErrorCode = validation;
    stats.firstErrorDetail = firstError.detail;
    Preview::Print(stats, stdout);
    return Fail(validation, "validation failed; nothing was written");
  }
  stats.acceptedEntries = stats.parsedEntries;

  // ── [4] 与既有 user.dict 去重合并
  ExistingIndex existing;
  LoadExisting(paths.userDict, &existing);

  std::map<std::string, std::map<std::string, u32>> merged;
  for (const auto& entry : parsed.entries) {
    auto& byWord = merged[entry.pinyin];
    const auto found = byWord.find(entry.word);
    if (found == byWord.end()) {
      byWord.emplace(entry.word, entry.weight);
    } else if (entry.weight > found->second) {
      found->second = entry.weight;
    }
  }
  for (const auto& codePair : merged) {
    const auto existingCode = existing.find(codePair.first);
    for (const auto& wordPair : codePair.second) {
      if (existingCode == existing.end()) {
        ++stats.newEntries;
        continue;
      }
      const auto existingWord = existingCode->second.find(wordPair.first);
      if (existingWord == existingCode->second.end()) {
        ++stats.newEntries;
      } else if (wordPair.second > existingWord->second) {
        ++stats.updatedEntries;
      } else {
        ++stats.skippedDuplicates;
      }
    }
  }

  // 合并既有条目（保留旧数据：导入是"叠加"而非"替换"，N-17/A5 语义）。
  core::DictCompiler compiler;
  compiler.SetSourceFlags(core::kSourceUserImport, "user-import");
  for (const auto& codePair : existing) {
    for (const auto& wordPair : codePair.second) {
      core::RawEntry entry;
      entry.word = wordPair.first;
      entry.pinyin = codePair.first;
      entry.weight = wordPair.second;
      compiler.AddEntry(entry);
    }
  }
  for (const auto& codePair : merged) {
    for (const auto& wordPair : codePair.second) {
      core::RawEntry entry;
      entry.word = wordPair.first;
      entry.pinyin = codePair.first;
      entry.weight = wordPair.second;
      compiler.AddEntry(entry);
    }
  }
  stats.totalAfterMerge = compiler.EntryCount();

  if (stats.totalAfterMerge > kImportMaxEntries) {
    stats.firstErrorCode = ErrorCode::TooManyEntries;
    Preview::Print(stats, stdout);
    return Fail(ErrorCode::TooManyEntries, "merged entry count exceeds 2000000");
  }

  // ── [5] 编译（内存）→ 预览 → 二次确认
  std::string bytes;
  const ErrorCode compiled = compiler.Build(bytes);
  if (compiled != ErrorCode::Ok) {
    stats.firstErrorCode = compiled;
    Preview::Print(stats, stdout);
    return Fail(compiled, "dictionary compilation failed");
  }

  Preview::Print(stats, stdout);
  if (!Preview::Confirm(assumeYes)) {
    std::fputs("aborted by user; nothing was written\n", stdout);
    std::fflush(stdout);
    return static_cast<int>(ErrorCode::ConfirmRequired);
  }

  // ── [6] 自检 + 原子替换 + 通知重载
  if (!EnsureDirectory(ParentDirectory(paths.userDict))) {
    return Fail(ErrorCode::PermissionDenied, "cannot create dict directory");
  }
  const ErrorCode committed = AtomicReplace::Commit(paths.userDict, ByteSpan(
                                                           reinterpret_cast<const u8*>(bytes.data()),
                                                           bytes.size()),
                                                     ParentDirectory(paths.userDict));
  if (committed != ErrorCode::Ok) {
    return Fail(committed, "atomic replace failed; existing user.dict is unchanged");
  }

  std::printf("imported ok: %u entries in user.dict (%zu bytes)\n", stats.totalAfterMerge,
              bytes.size());
  std::fflush(stdout);
  return static_cast<int>(ErrorCode::Ok);
}

}  // namespace tools
}  // namespace noadime
