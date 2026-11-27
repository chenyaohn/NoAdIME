// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tools/dictc/BuildCommand.h"

#include <cstdio>
#include <cstdlib>

#include <map>
#include <string>
#include <vector>

#include "common/Constants.h"
#include "common/ErrorCode.h"
#include "common/FileUtil.h"
#include "common/Log.h"
#include "common/Time.h"
#include "common/Utf.h"
#include "core/dict/DictCompiler.h"
#include "core/dict/DictFormat.h"
#include "core/dict/DictValidator.h"
#include "core/pinyin/SchemeCompiler.h"
#include "core/pinyin/SchemeTables.h"
#include "tools/dictc/parsers/ParserRegistry.h"

namespace noadime {
namespace tools {
namespace {

/// `sources.txt` 的一行（管道分隔，便于人工维护与脚本解析）。
struct SourceSpec {
  std::string name;
  std::string url;
  std::string commit;
  std::string relativePath;
  u32 entryBaseline = 0;
  u32 weightScale = 1;
  std::string license;
};

std::string TrimAscii(StringView text) noexcept {
  std::size_t begin = 0;
  std::size_t end = text.size();
  while (begin < end && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r')) {
    ++begin;
  }
  while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r')) {
    --end;
  }
  return std::string(text.substr(begin, end - begin));
}

std::vector<SourceSpec> ParseSources(const std::string& content, std::string* error) noexcept {
  std::vector<SourceSpec> specs;
  std::size_t position = 0;
  u32 lineNumber = 0;
  while (position <= content.size()) {
    const std::size_t lineEnd = content.find('\n', position);
    const std::size_t end = (lineEnd == std::string::npos) ? content.size() : lineEnd;
    const StringView line(content.data() + position, end - position);
    ++lineNumber;
    const std::string trimmed = TrimAscii(line);
    if (!trimmed.empty() && trimmed[0] != '#') {
      std::vector<std::string> fields;
      std::size_t start = 0;
      while (start <= trimmed.size()) {
        const std::size_t bar = trimmed.find('|', start);
        const std::size_t stop = (bar == std::string::npos) ? trimmed.size() : bar;
        fields.push_back(TrimAscii(StringView(trimmed).substr(start, stop - start)));
        if (bar == std::string::npos) {
          break;
        }
        start = bar + 1;
      }
      if (fields.size() < 7) {
        if (error != nullptr) {
          *error = "sources.txt line " + std::to_string(lineNumber) + " has fewer than 7 fields";
        }
        return {};
      }
      SourceSpec spec;
      spec.name = fields[0];
      spec.url = fields[1];
      spec.commit = fields[2];
      spec.relativePath = fields[3];
      spec.weightScale = static_cast<u32>(std::strtoul(fields[5].c_str(), nullptr, 10));
      if (spec.weightScale == 0) {
        spec.weightScale = 1;
      }
      spec.entryBaseline = static_cast<u32>(std::strtoul(fields[4].c_str(), nullptr, 10));
      spec.license = fields[6];
      specs.push_back(std::move(spec));
    }
    if (lineEnd == std::string::npos) {
      break;
    }
    position = lineEnd + 1;
  }
  return specs;
}

}  // namespace

int BuildCommand::Run(const Options& options) noexcept {
  // ── 1) 方案表：data/scheme/*.txt → scheme.bin
  if (!EnsureDirectory(options.outDir)) {
    std::fprintf(stderr, "error: cannot create output directory\n");
    return static_cast<int>(ErrorCode::PermissionDenied);
  }
  const std::wstring schemeOut = JoinPath(options.outDir, L"scheme.bin");
  std::string schemeError;
  if (!core::SchemeCompiler::CompileToFile(options.schemeDir, schemeOut, schemeError)) {
    std::fprintf(stderr, "error: scheme compile failed: %s\n", schemeError.c_str());
    NA_LOG_E(ErrorCode::CompileFailed, "scheme compile failed");
    return static_cast<int>(ErrorCode::CompileFailed);
  }
  std::printf("scheme.bin written (%llu bytes)\n",
              static_cast<unsigned long long>(FileSize(schemeOut)));

  // ── 2) 源清单
  std::string sourcesContent;
  if (!ReadFileAtMost(options.sourcesFile, 1024u * 1024u, sourcesContent, nullptr)) {
    std::fprintf(stderr, "error: cannot read %ls\n", options.sourcesFile.c_str());
    return static_cast<int>(ErrorCode::FileNotFound);
  }
  std::string specError;
  const std::vector<SourceSpec> specs = ParseSources(sourcesContent, &specError);
  if (!specError.empty()) {
    std::fprintf(stderr, "error: %s\n", specError.c_str());
    return static_cast<int>(ErrorCode::UnsupportedFormat);
  }
  if (specs.empty()) {
    std::fprintf(stderr, "error: sources.txt lists no dictionaries\n");
    return static_cast<int>(ErrorCode::UnsupportedFormat);
  }

  // ── 3) 逐源解析（缺源即失败：不允许"静默少编一个源"，A2 要求零裁剪可证伪）
  core::SchemeTables scheme;
  const bool hasScheme = scheme.Open(schemeOut);
  core::DictCompiler compiler;
  compiler.SetSourceFlags(core::kSourceBase | core::kSource8105 | core::kSourceOthers, "rime-ice");
  compiler.SetBuildTime(static_cast<u32>(common::NowUnixMs() / 1000ull));

  u32 sourceFlags = 0;
  std::vector<std::string> notes;
  // sources.txt 的 path 字段是**仓库根相对路径**：data/scheme → data → 仓库根。
  const std::wstring repoRoot = ParentDirectory(ParentDirectory(options.schemeDir));
  for (const SourceSpec& spec : specs) {
    const std::wstring fullPath = JoinPath(
        repoRoot, std::wstring(spec.relativePath.begin(), spec.relativePath.end()));
    std::string content;
    if (!ReadFileAtMost(fullPath, kImportMaxBytes, content, nullptr)) {
      std::fprintf(stderr,
                   "error: source '%s' not found at '%s'\n"
                   "       run scripts\\fetch-dict.cmd first (pinned commit %s)\n",
                   spec.name.c_str(), spec.relativePath.c_str(), spec.commit.c_str());
      return static_cast<int>(ErrorCode::FileNotFound);
    }
    ParseContext context;
    context.content = StringView(content.data(), content.size());
    context.scheme = hasScheme ? &scheme : nullptr;
    const IDictParser* parser =
        ParserRegistry::Instance().Pick(fullPath, context.content, nullptr);
    if (parser == nullptr) {
      std::fprintf(stderr, "error: source '%s' has an unsupported format\n", spec.name.c_str());
      return static_cast<int>(ErrorCode::UnsupportedFormat);
    }
    const ParseOutcome parsed = parser->Parse(context);
    if (!parsed.Ok()) {
      std::fprintf(stderr, "error: source '%s' parse failed at line %u\n", spec.name.c_str(),
                   parsed.errors.empty() ? 0u : parsed.errors.front().line);
      return static_cast<int>(parsed.code);
    }
    const u32 parsedCount = static_cast<u32>(parsed.entries.size());
    for (const auto& entry : parsed.entries) {
      core::RawEntry scaled = entry;
      const u64 scaledWeight = static_cast<u64>(entry.weight) * spec.weightScale;
      scaled.weight = scaledWeight > kMaxWeight ? kMaxWeight : static_cast<u32>(scaledWeight);
      compiler.AddEntry(scaled);
    }
    if (spec.name == "base") {
      sourceFlags |= core::kSourceBase;
    } else if (spec.name == "8105") {
      sourceFlags |= core::kSource8105;
    } else {
      sourceFlags |= core::kSourceOthers;
    }

    char buffer[256] = {};
    const bool below = parsedCount < spec.entryBaseline;
    std::snprintf(buffer, sizeof(buffer), "%s: parsed=%u baseline=%u%s commit=%s wordonly=%u", spec.name.c_str(),
                  parsedCount, spec.entryBaseline, below ? " (BELOW-BASELINE)" : "",
                  spec.commit.c_str(), parsed.wordOnlyLines);
    notes.emplace_back(buffer);
    std::printf("%s\n", buffer);
    if (below) {
      // A2 补充：上游删词 → 必须人工确认，不能"看起来没裁"就放过。
      std::fprintf(stderr,
                   "warning: '%s' is below entry_baseline (%u < %u); "
                   "confirm upstream did not drop entries\n",
                   spec.name.c_str(), parsedCount, spec.entryBaseline);
    }
    if (spec.entryBaseline == 0 && parsedCount > 0) {
      // 0 是"尚未登记基线"的占位值：此时 A2 判据（实际 − 基线 ≥ 0）恒真，等于没判。
      // 必须提示回填，否则"零裁剪"不可证伪。
      std::fprintf(stderr,
                   "warning: '%s' has no entry_baseline (0 = placeholder); "
                   "backfill column 5 of sources.txt with parsed=%u\n",
                   spec.name.c_str(), parsedCount);
    }
  }
  compiler.SetSourceFlags(sourceFlags, "rime-ice");

  // ── 4) 编译 main.dict
  std::string bytes;
  const ErrorCode built = compiler.Build(bytes);
  if (built != ErrorCode::Ok) {
    std::fprintf(stderr, "error: dictionary compile failed (%s)\n", ErrorCodeName(built));
    return static_cast<int>(built);
  }
  const std::wstring dictOut = JoinPath(options.outDir, L"main.dict");
  if (!WriteFileAll(dictOut, ByteSpan(reinterpret_cast<const u8*>(bytes.data()), bytes.size()))) {
    std::fprintf(stderr, "error: cannot write main.dict\n");
    return static_cast<int>(ErrorCode::PermissionDenied);
  }

  // ── 5) 体积报告（**非门禁**，裁决 A2）
  const u64 dictBytes = FileSize(dictOut);
  const u64 schemeBytes = FileSize(schemeOut);
  const bool exceedsTarget = dictBytes > kDictTargetBytes;
  // 汇总行必须同时打印 entries 与 postings：
  //   **A2 的判据是 `parsed − entry_baseline ≥ 0`，不是 `entries − baseline`。**
  //   一个词有多个读音时只占 1 条 entry、但会产生多条 posting，
  //   跨源重复行也会在编译期合并，所以 entries < parsed 是正常的（本词库差 2,170）。
  //   只打 entries 会让人误算出负数、误判成"上游删词"。
  std::printf(
      "main.dict: %llu bytes, entries=%u, postings=%u, keys=%u "
      "(target %llu bytes, %s)\n",
      static_cast<unsigned long long>(dictBytes), compiler.EntryCount(),
      compiler.PostingCount(), compiler.KeyCount(),
      static_cast<unsigned long long>(kDictTargetBytes),
      exceedsTarget ? "EXCEEDS-TARGET (exempt, not a failure)" : "within target");
  if (exceedsTarget) {
    NA_LOG_IC(ErrorCode::Ok, "dictionary exceeds target size; exemption recorded", "bytes",
              static_cast<long long>(dictBytes));
  }

  // ── 6) BUILD-NOTES.txt（体积 + 三源条目数 + 零裁剪声明）
  std::wstring notesPath = JoinPath(options.outDir, L"BUILD-NOTES.txt");
  std::string noteText;
  noteText += "NoAdIME dictionary build notes\n";
  noteText += "==============================\n\n";
  noteText += "trim: none (--no-trim)\n";
  noteText += "entries: " + std::to_string(compiler.EntryCount()) + "\n";
  noteText += "keys: " + std::to_string(compiler.KeyCount()) + "\n";
  noteText += "main.dict bytes: " + std::to_string(dictBytes) + "\n";
  noteText += "scheme.bin bytes: " + std::to_string(schemeBytes) + "\n";
  noteText += std::string("target bytes: ") + std::to_string(kDictTargetBytes) + "\n";
  if (exceedsTarget) {
    noteText +=
        "exemption: main.dict exceeds the 30 MB target; per DECISIONS A2 no entries were\n"
        "           trimmed. This is a target value, not a gate.\n";
  }
  noteText += "\nsources:\n";
  for (const std::string& note : notes) {
    noteText += "  " + note + "\n";
  }
  if (!WriteFileAll(notesPath, ByteSpan(reinterpret_cast<const u8*>(noteText.data()),
                                        noteText.size()))) {
    std::fprintf(stderr, "warning: cannot write BUILD-NOTES.txt\n");
  }
  return static_cast<int>(ErrorCode::Ok);
}

}  // namespace tools
}  // namespace noadime
