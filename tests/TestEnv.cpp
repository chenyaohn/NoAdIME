// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "TestEnv.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "common/FileUtil.h"
#include "common/Log.h"
#include "common/Paths.h"
#include "common/Utf.h"
#include "core/dict/DictCompiler.h"
#include "core/dict/DictFormat.h"
#include "core/dict/DictValidator.h"
#include "core/pinyin/SchemeCompiler.h"
#include "core/pinyin/SchemeTables.h"

#ifndef NA_TEST_SCHEME_DIR
#define NA_TEST_SCHEME_DIR "D:/code/NoAdIME/data/scheme"
#endif
#ifndef NA_TEST_DATA_DIR
#define NA_TEST_DATA_DIR "D:/code/NoAdIME/tests/data"
#endif

namespace noadime {
namespace test {
namespace {

bool g_initialized = false;
bool g_schemeReady = false;
core::SchemeTables g_scheme;
std::wstring g_installDir;

/// 模块内静态对象地址（用于取测试 EXE 所在目录）。
const char kModuleAnchor = 0;

/// 样例词库：覆盖 D11 的 20 个高频全拼词 + 分号分支用词。
struct SampleEntry {
  const char* word;
  const char* pinyin;
  u32 weight;
};

constexpr SampleEntry kSampleEntries[] = {
    // ── D11 双路污染验收的 20 个高频全拼词（含 tang/mang/lang/gang/bang/pang/dang/fang/yang/wang）
    {"唐", "tang", 900000},
    {"忙", "mang", 890000},
    {"浪", "lang", 880000},
    {"钢", "gang", 870000},
    {"帮", "bang", 860000},
    {"旁", "pang", 850000},
    {"当", "dang", 840000},
    {"方", "fang", 830000},
    {"样", "yang", 820000},
    {"望", "wang", 810000},
    {"你好", "nihao", 800000},
    {"中国", "zhongguo", 790000},
    {"世界", "shijie", 780000},
    {"我们", "women", 770000},
    {"中文", "zhongwen", 760000},
    {"输入法", "shurufa", 750000},
    {"明天", "mingtian", 740000},
    {"北京", "beijing", 730000},
    {"上海", "shanghai", 720000},
    {"条件", "tiaojian", 710000},
    // ── 分号 / 单音节用例
    {"明", "ming", 700000},
    {"名", "ming", 690000},
    {"命", "ming", 680000},
    {"宁", "ning", 670000},
    {"京", "jing", 660000},
    {"请", "qing", 650000},
    {"行", "xing", 640000},
    {"冰", "bing", 630000},
    {"你", "ni", 620000},
    {"好", "hao", 610000},
    {"妈", "ma", 600000},
    {"他", "ta", 590000},
    {"不", "bu", 580000},
    {"的", "de", 570000},
    {"大", "da", 560000},
    {"河", "he", 550000},
    {"中", "zhong", 540000},
    {"这", "zhe", 530000},
    {"只", "zhi", 520000},
    {"张", "zhang", 510000},
    {"吃", "chi", 500000},
    {"长", "chang", 490000},
    {"车", "che", 480000},
    {"出", "chu", 470000},
    {"是", "shi", 460000},
    {"上", "shang", 450000},
    {"书", "shu", 440000},
    {"说", "shuo", 430000},
    // ── 零声母 12 例
    {"阿", "a", 420000},
    {"爱", "ai", 410000},
    {"安", "an", 400000},
    {"昂", "ang", 390000},
    {"奥", "ao", 380000},
    {"鹅", "e", 370000},
    {"诶", "ei", 360000},
    {"恩", "en", 350000},
    {"鞥", "eng", 340000},
    {"二", "er", 330000},
    {"哦", "o", 320000},
    {"偶", "ou", 310000},
    // ── 词条 + 模糊/错拼用例
    {"学习", "xuexi", 300000},
    {"西安", "xian", 290000},
    {"女儿", "nver", 280000},
    {"拼音", "pinyin", 270000},
    {"双拼", "shuangpin", 260000},
    {"键盘", "jianpan", 250000},
    {"候选", "houxuan", 240000},
    {"词库", "ciku", 230000},
    {"计算机", "jisuanji", 220000},
    {"字", "zi", 210000},
    {"词", "ci", 200000},
    {"支", "zhi", 190000},
    {"女", "nv", 180000},
    {"路", "lu", 170000},
    {"牛", "niu", 160000},
    {"林", "lin", 150000},
    {"星", "xing", 140000},
};

}  // namespace

const std::wstring& InstallDir() noexcept {
  return g_installDir;
}

bool SchemeReady() noexcept {
  return g_schemeReady;
}

const core::SchemeTables& Scheme() noexcept {
  return g_scheme;
}

std::string ReadTestData(const char* name) noexcept {
  if (name == nullptr) {
    return std::string();
  }
  // 宏是窄串（CMake 传参限制），路径只含 ASCII，转宽即可。
  std::wstring path;
  (void)common::Utf8ToUtf16(StringView(NA_TEST_DATA_DIR), path);
  path += L"/";
  const std::string narrow(name);
  path.append(narrow.begin(), narrow.end());
  std::string out;
  if (!ReadFileAtMost(path, 8ull * 1024ull * 1024ull, out, nullptr)) {
    return std::string();
  }
  return out;
}

std::wstring WriteTempDict(const char* fileName, const char* entries) noexcept {
  if (fileName == nullptr) {
    return std::wstring();
  }
  const std::wstring dir = JoinPath(g_installDir, L"tmp");
  if (!EnsureDirectory(dir)) {
    return std::wstring();
  }
  const std::string name(fileName);
  std::wstring path = JoinPath(dir, std::wstring(name.begin(), name.end()));

  core::DictCompiler compiler;
  compiler.SetSourceFlags(core::kSourceUserImport, "test");
  u32 line = 0;
  const StringView content(entries != nullptr ? entries : "");
  std::size_t position = 0;
  while (position < content.size()) {
    const std::size_t lineEnd = content.find('\n', position);
    const std::size_t end = (lineEnd == StringView::npos) ? content.size() : lineEnd;
    const StringView row = content.substr(position, end - position);
    ++line;
    if (!row.empty()) {
      std::size_t tab1 = row.find('\t');
      std::size_t tab2 = (tab1 == StringView::npos) ? StringView::npos : row.find('\t', tab1 + 1);
      if (tab1 != StringView::npos) {
        core::RawEntry entry;
        entry.word.assign(row.substr(0, tab1));
        const StringView pinyin =
            (tab2 == StringView::npos) ? row.substr(tab1 + 1)
                                       : row.substr(tab1 + 1, tab2 - tab1 - 1);
        if (core::DictValidator::NormalizePinyin(pinyin, entry.pinyin) && !entry.pinyin.empty()) {
          entry.weight = 1;
          if (tab2 != StringView::npos) {
            entry.weight = static_cast<u32>(std::strtoul(
                std::string(row.substr(tab2 + 1)).c_str(), nullptr, 10));
          }
          entry.sourceLine = line;
          compiler.AddEntry(entry);
        }
      }
    }
    if (lineEnd == StringView::npos) {
      break;
    }
    position = lineEnd + 1;
  }
  std::string bytes;
  if (compiler.Build(bytes) != ErrorCode::Ok) {
    return std::wstring();
  }
  if (!WriteFileAll(path, ByteSpan(reinterpret_cast<const u8*>(bytes.data()), bytes.size()))) {
    return std::wstring();
  }
  return path;
}

bool InitEnvironment() noexcept {
  if (g_initialized) {
    return true;
  }
  g_initialized = true;
  g_installDir = Paths::ModuleDir(&kModuleAnchor);
  Paths::ResetCacheForTests();

  const std::wstring dictDir = JoinPath(g_installDir, L"dict");
  const std::wstring dataDir = JoinPath(g_installDir, L"data");
  if (!EnsureDirectory(dictDir) || !EnsureDirectory(dataDir)) {
    std::printf("  ENV: cannot create dict/data directories next to test exe\n");
    return false;
  }

  Logger& logger = Logger::Instance();
  logger.SetLogPath(JoinPath(JoinPath(dataDir, L"logs"), L"noadime-test.log"));
  logger.SetMinLevel(LogLevel::Error);

  // 1) scheme.bin（构建期编译路径的真实调用）
  const std::wstring schemeOut = JoinPath(dictDir, L"scheme.bin");
  std::string schemeError;
  std::wstring schemeDir;
  (void)common::Utf8ToUtf16(StringView(NA_TEST_SCHEME_DIR), schemeDir);
  if (!core::SchemeCompiler::CompileToFile(schemeDir, schemeOut,
                                           schemeError)) {
    std::printf("  ENV: scheme compile failed: %s\n", schemeError.c_str());
  } else if (!g_scheme.Open(schemeOut)) {
    std::printf("  ENV: scheme.bin open failed\n");
  } else {
    g_schemeReady = true;
  }

  // 2) main.dict（样例词库）
  core::DictCompiler compiler;
  compiler.SetSourceFlags(core::kSourceBase | core::kSource8105 | core::kSourceOthers, "tests");
  u32 line = 0;
  for (const SampleEntry& sample : kSampleEntries) {
    core::RawEntry entry;
    entry.word = sample.word;
    entry.pinyin = sample.pinyin;
    entry.weight = sample.weight;
    entry.sourceLine = ++line;
    compiler.AddEntry(entry);
  }
  std::string bytes;
  if (compiler.Build(bytes) != ErrorCode::Ok) {
    std::printf("  ENV: sample dictionary compile failed\n");
  } else if (!WriteFileAll(JoinPath(dictDir, L"main.dict"),
                           ByteSpan(reinterpret_cast<const u8*>(bytes.data()), bytes.size()))) {
    std::printf("  ENV: sample dictionary write failed\n");
  }

  // 3) 短语样例（空表也能跑）
  const std::wstring phrases = JoinPath(dataDir, L"custom_phrases.txt");
  if (!FileExists(phrases)) {
    static const u8 kEmpty[1] = {0};
    (void)WriteFileAll(phrases, ByteSpan(kEmpty, 0));
  }
  return g_schemeReady;
}

}  // namespace test
}  // namespace noadime
