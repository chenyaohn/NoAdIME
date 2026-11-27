// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// 真实词库体量的性能测量工具（开发期工具，**不随安装包分发**）。
//
// 度量对象：加载开销、单次查询延迟分布、常驻/上界内存。
// 为什么必须是独立可执行文件而不是单测：单测用的是 TestEnv 现场生成的小 dict
// （几十条），而 P95 与内存两条判据只有在真实词库（>50 万条 / 30 MB）上才有意义。
//
// 走的是与 TSF DLL **完全相同**的生产路径：EngineHost::EnsureLoaded + QueryService::Query。
// 不做任何"为测量而设"的分支——否则量出来的数不代表产品行为。

#include <windows.h>
#include <psapi.h>
#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <string>
#include <vector>

#include "common/Paths.h"
#include "core/engine/EngineHost.h"
#include "core/query/QueryService.h"

#pragma comment(lib, "psapi.lib")

namespace {

struct MemSnapshot {
  unsigned long long workingSet = 0;
  unsigned long long peakWorkingSet = 0;
  unsigned long long commit = 0;
};

bool ReadMemory(MemSnapshot* out) {
  if (out == nullptr) {
    return false;
  }
  PROCESS_MEMORY_COUNTERS_EX counters{};
  counters.cb = sizeof(counters);
  if (::GetProcessMemoryInfo(::GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                             sizeof(counters)) == FALSE) {
    return false;
  }
  out->workingSet = static_cast<unsigned long long>(counters.WorkingSetSize);
  out->peakWorkingSet = static_cast<unsigned long long>(counters.PeakWorkingSetSize);
  out->commit = static_cast<unsigned long long>(counters.PagefileUsage);
  return true;
}

double ToMiB(unsigned long long bytes) {
  return static_cast<double>(bytes) / (1024.0 * 1024.0);
}

void PrintMemory(const char* tag, const MemSnapshot& mem) {
  std::printf("%-24s workingSet %8.2f MiB   peak %8.2f MiB   commit %8.2f MiB\n", tag,
              ToMiB(mem.workingSet), ToMiB(mem.peakWorkingSet), ToMiB(mem.commit));
}

/// 线性插值分位数（样本已升序）。
double Percentile(const std::vector<double>& sorted, double p) {
  if (sorted.empty()) {
    return 0.0;
  }
  const double index = p * static_cast<double>(sorted.size() - 1);
  const std::size_t lo = static_cast<std::size_t>(index);
  const std::size_t hi = lo + 1 < sorted.size() ? lo + 1 : lo;
  const double fraction = index - static_cast<double>(lo);
  return sorted[lo] * (1.0 - fraction) + sorted[hi] * fraction;
}

std::wstring DirectoryOf(const std::wstring& path) {
  const std::size_t slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

bool FileExists(const std::wstring& path) {
  const DWORD attributes = ::GetFileAttributesW(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

/// 20 条常用码。其中 `a` / `shi` / `zhong` 是倒排链最长的单字/短码，
/// 故意留在集合里当**最坏档**：只挑长码会把 P95 系统性低估。
const char* const kDefaultCodes[] = {
    "a",     "shi",    "zhong",   "de",       "yi",     "bu",    "ren",     "zai",
    "nihao", "shijie", "women",   "shenme",   "weishenme", "mingtian", "jintian",
    "pengyou", "gongzuo", "dianhua", "laoshi", "xuexiao",
};

int LoadCodes(const std::wstring& path, std::vector<std::string>* out) {
  std::ifstream input(path);
  if (!input.is_open()) {
    return -1;
  }
  std::string line;
  while (std::getline(input, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
      line.pop_back();
    }
    if (line.empty() || line[0] == '#') {
      continue;
    }
    out->push_back(line);
  }
  return static_cast<int>(out->size());
}

void Usage() {
  std::printf(
      "usage: noa-bench --dict <path-to-main.dict> [--scheme <path-to-scheme.bin>]\n"
      "                 [--codes <file>] [--iterations N] [--sweep]\n"
      "\n"
      "  --dict        required. real main.dict to measure.\n"
      "  --scheme      default: <dir-of-dict>\\scheme.bin\n"
      "  --codes       one code per line; default: 20 built-in common codes.\n"
      "  --iterations  queries per code; default 200.\n"
      "  --sweep       also enumerate every 1..3 letter code (18,278 queries) to\n"
      "                approximate the long-running working-set ceiling.\n");
}

}  // namespace

int main() {
  int argc = 0;
  LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
  if (argv == nullptr) {
    std::printf("error: CommandLineToArgvW failed\n");
    return 2;
  }

  std::wstring dictPath;
  std::wstring schemePath;
  std::wstring codesPath;
  int iterations = 200;
  bool sweep = false;
  bool wantHelp = false;
  bool badArgument = false;

  for (int i = 1; i < argc; ++i) {
    const std::wstring arg = argv[i];
    if (arg == L"--dict" && i + 1 < argc) {
      dictPath = argv[++i];
    } else if (arg == L"--scheme" && i + 1 < argc) {
      schemePath = argv[++i];
    } else if (arg == L"--codes" && i + 1 < argc) {
      codesPath = argv[++i];
    } else if (arg == L"--iterations" && i + 1 < argc) {
      iterations = _wtoi(argv[++i]);
    } else if (arg == L"--sweep") {
      sweep = true;
    } else if (arg == L"--help" || arg == L"-h" || arg == L"/?") {
      wantHelp = true;
    } else {
      badArgument = true;
    }
  }
  ::LocalFree(argv);

  if (wantHelp) {
    Usage();
    return 0;
  }
  if (badArgument || dictPath.empty() || iterations <= 0) {
    if (badArgument) {
      std::printf("error: unknown argument\n");
    } else if (dictPath.empty()) {
      std::printf("error: --dict is required\n");
    } else {
      std::printf("error: --iterations must be positive\n");
    }
    Usage();
    return 2;
  }

  if (schemePath.empty()) {
    const std::wstring dir = DirectoryOf(dictPath);
    schemePath = dir.empty() ? std::wstring(L"scheme.bin") : dir + L"\\scheme.bin";
  }
  if (!FileExists(dictPath)) {
    std::printf("error: --dict not found\n");
    return 3;
  }

  // 关键：把路径**注入** EngineHost，再从它身上跑生产查询路径。
  // 不这么做就只能把 exe 放到词库同级目录，工具就不可复用。
  noadime::common::DataPaths paths{};
  paths.installDir = DirectoryOf(dictPath);
  paths.dictDir = paths.installDir;
  paths.mainDict = dictPath;
  paths.schemeBin = schemePath;
  // dataRoot 留空 + memoryOnly：不建文件监听线程、不写用户词频/日志，
  // 让测量只反映"词库 + 查询"本身，不被旁路线程和磁盘写干扰。
  paths.memoryOnly = true;

  noadime::core::EngineHost& host = noadime::core::EngineHost::Instance();
  if (!host.SetPathsForTools(paths)) {
    std::printf("error: engine already loaded, refusing to switch library\n");
    return 4;
  }

  std::vector<std::string> codes;
  if (!codesPath.empty()) {
    if (LoadCodes(codesPath, &codes) <= 0) {
      std::printf("error: --codes file missing or empty\n");
      return 3;
    }
  } else {
    for (const char* code : kDefaultCodes) {
      codes.emplace_back(code);
    }
  }
  const int codeCount = static_cast<int>(codes.size());

  std::printf("dict         : %ls\n", dictPath.c_str());
  std::printf("scheme       : %ls%s\n", schemePath.c_str(),
              FileExists(schemePath) ? "" : "  (MISSING)");

  MemSnapshot before;
  (void)ReadMemory(&before);
  PrintMemory("before load", before);

  const auto loadStart = std::chrono::steady_clock::now();
  const bool loaded = host.EnsureLoaded();
  const auto loadEnd = std::chrono::steady_clock::now();
  const double loadMs = std::chrono::duration<double, std::milli>(loadEnd - loadStart).count();

  MemSnapshot after;
  (void)ReadMemory(&after);
  PrintMemory("after load", after);
  std::printf("EnsureLoaded : %s   elapsed %.1f ms\n", loaded ? "ok" : "FAILED", loadMs);
  std::printf("memory delta : workingSet %+.2f MiB   commit %+.2f MiB\n",
              ToMiB(after.workingSet) - ToMiB(before.workingSet),
              ToMiB(after.commit) - ToMiB(before.commit));

  const noadime::core::DictSnapshotPtr snapshot = host.Snapshot();
  const bool valid = snapshot != nullptr && snapshot->IsValid();
  std::printf("snapshot     : %s   entries %u   hasUser %d\n", valid ? "valid" : "INVALID",
              valid ? snapshot->EntryCount() : 0u,
              valid ? (snapshot->HasUser() ? 1 : 0) : 0);
  std::printf("scheme       : syllables %d   maxSyllableLength %d\n",
              host.Scheme().SyllableCount(), host.Scheme().MaxSyllableLength());
  std::printf("codes        : %d   iterations/code %d\n\n", codeCount, iterations);
  std::fflush(stdout);

  noadime::core::QueryService query(host);

  // 冷查询单独报，不混进分布：首次调用要吃 std::string / pool 的首次扩容。
  if (!codes.empty()) {
    const auto coldStart = std::chrono::steady_clock::now();
    const noadime::core::CandidateList cold = query.Query(noadime::StringView(codes[0]));
    const auto coldEnd = std::chrono::steady_clock::now();
    std::printf("cold Query(\"%s\") %.1f us   candidates %d\n", codes[0].c_str(),
                std::chrono::duration<double, std::micro>(coldEnd - coldStart).count(),
                cold.count);
  }

  // 预热：让容量先长到位，避免把首次扩容算进分布。
  for (int i = 0; i < 200; ++i) {
    (void)query.Query(noadime::StringView(codes[static_cast<std::size_t>(i) %
                                                 static_cast<std::size_t>(codeCount)]));
  }

  std::vector<double> samples;
  samples.reserve(static_cast<std::size_t>(codeCount) * static_cast<std::size_t>(iterations));
  int zeroCandidateQueries = 0;
  int maxCandidates = 0;

  for (int iter = 0; iter < iterations; ++iter) {
    for (int c = 0; c < codeCount; ++c) {
      const auto start = std::chrono::steady_clock::now();
      const noadime::core::CandidateList list = query.Query(noadime::StringView(codes[c]));
      const auto end = std::chrono::steady_clock::now();
      samples.push_back(std::chrono::duration<double, std::micro>(end - start).count());
      if (list.count == 0) {
        ++zeroCandidateQueries;
      }
      if (list.count > maxCandidates) {
        maxCandidates = list.count;
      }
    }
  }

  std::sort(samples.begin(), samples.end());
  double sum = 0.0;
  for (const double value : samples) {
    sum += value;
  }
  const double mean = sum / static_cast<double>(samples.size());
  const double p95 = Percentile(samples, 0.95);

  std::printf("\nsamples %zu (%d codes x %d rounds), microseconds\n", samples.size(), codeCount,
              iterations);
  std::printf("  min %.1f   p50 %.1f   p95 %.1f   p99 %.1f   max %.1f   mean %.1f\n",
              samples.front(), Percentile(samples, 0.50), p95, Percentile(samples, 0.99),
              samples.back(), mean);
  std::printf("  zero-candidate queries %d / %zu   max candidates per query %d\n",
              zeroCandidateQueries, samples.size(), maxCandidates);

  MemSnapshot measured;
  (void)ReadMemory(&measured);
  PrintMemory("after query batch", measured);

  MemSnapshot ceiling = measured;
  if (sweep) {
    // 穷举全部 1..3 字母码（26 + 676 + 17576 = 18,278 次）。
    // 目的：逼近"长跑宿主把词库大部分页都踩过"之后的 working set 上界。
    // 只跑 20 个词会系统性低估这个上界（mmap 惰性映射，没踩到的页不进 working set）。
    int swept = 0;
    const auto sweepStart = std::chrono::steady_clock::now();
    for (int len = 1; len <= 3; ++len) {
      long long combos = 1;
      for (int k = 0; k < len; ++k) {
        combos *= 26;
      }
      for (long long i = 0; i < combos; ++i) {
        std::string code(static_cast<std::size_t>(len), 'a');
        long long value = i;
        for (int k = 0; k < len; ++k) {
          code[static_cast<std::size_t>(k)] = static_cast<char>('a' + value % 26);
          value /= 26;
        }
        (void)query.Query(noadime::StringView(code));
        ++swept;
      }
    }
    const auto sweepEnd = std::chrono::steady_clock::now();
    const double sweepMs = std::chrono::duration<double, std::milli>(sweepEnd - sweepStart).count();
    (void)ReadMemory(&ceiling);
    std::printf("\nkey sweep %d codes (all 1..3 letters), %.0f ms total, %.1f us each\n", swept,
                sweepMs, sweepMs * 1000.0 / static_cast<double>(swept));
    PrintMemory("after key sweep", ceiling);
  }

  std::printf(
      "\ncriteria: p95 < 30 ms = %s (%.3f ms)   peak working set < 50 MiB = %s (%.2f MiB)\n",
      p95 < 30000.0 ? "PASS" : "FAIL", p95 / 1000.0,
      ToMiB(ceiling.peakWorkingSet) < 50.0 ? "PASS" : "FAIL", ToMiB(ceiling.peakWorkingSet));
  std::printf("note: workingSet counts only touched mmap pages (file-backed, reclaimable);\n");
  std::printf("      commit (%.2f MiB) is the real resident cost. Single-threaded, warm cache,\n",
              ToMiB(ceiling.commit));
  std::printf("      idle machine: this is a best case, not a worst case.\n");
  std::fflush(stdout);
  return 0;
}
