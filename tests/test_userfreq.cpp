// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 用户词频（4.5 / Q-3）：bump、落盘、重开、损坏降级。

#include <windows.h>

#include <cstdio>
#include <string>

#include "TestEnv.h"
#include "TestFramework.h"
#include "common/FileUtil.h"
#include "core/user/UserFreqStore.h"

using noadime::core::UserFreqStore;
using noadime::core::UserWordSpan;

namespace {

/// 进程内自增序号：同一进程里多次取名字必须互不相同。
unsigned int g_tempSeq = 0;

/// 生成**本次运行唯一**的临时文件路径。
///
/// 为什么要唯一（用例幂等要求）：
///   1. 同名文件会让"上一轮残留"决定本轮结果 —— 上一轮若被中断留下半截 bin，
///      本轮 `Open` 会去加载它，`EntryCount()` 直接不为 0；
///   2. 更硬的一条：本沙箱里**刚链接出来的可执行文件**对 `DeleteFileW`
///      返回 `ERROR_ACCESS_DENIED(5)`（同一路径用 `cmd del /f` 却成功），
///      于是"先删既有、再新建"这条路第一次运行必失败、第二次才通，
///      用例因此**只能过一遍**。
///   唯一化之后不需要"先删"，也就不依赖删除权限。
std::wstring TempPath(const char* stem) {
  const std::wstring dir = noadime::JoinPath(noadime::test::InstallDir(), L"tmp");
  (void)noadime::EnsureDirectory(dir);
  const unsigned long pid = static_cast<unsigned long>(::GetCurrentProcessId());
  const unsigned int seq = ++g_tempSeq;
  char name[160] = {};
  std::snprintf(name, sizeof(name), "%s-p%lu-n%u.bin", stem, pid, seq);
  const std::string narrow(name);
  return noadime::JoinPath(dir, std::wstring(narrow.begin(), narrow.end()));
}

/// 删除临时文件：**失败只记 warning，不判失败**。
///
/// 清理是测试卫生，不是被测行为；把它变成断言会让"环境不允许删文件"
/// 伪装成产品缺陷（本沙箱的 `ERROR_ACCESS_DENIED(5)` 正是这种情况）。
void RemoveTemp(const std::wstring& path) {
  if (::DeleteFileW(path.c_str()) != FALSE) {
    return;
  }
  const DWORD err = ::GetLastError();
  if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
    return;  // 本来就不存在：正常情况，不打扰
  }
  std::fprintf(stderr, "warning: temp cleanup skipped (err=%lu): %ls\n",
               static_cast<unsigned long>(err), path.c_str());
}

}  // namespace

NA_TEST_CASE(userfreq_bump_and_lookup) {
  const std::wstring path = TempPath("userfreq-basic");

  UserFreqStore store;
  NA_REQUIRE(store.Open(path));
  NA_CHECK_EQ(store.EntryCount(), 0u);

  const noadime::u64 code = UserFreqStore::HashCode("nihao");
  store.Bump(code, "你好");
  store.Bump(code, "你好");
  store.Bump(code, "拟好");
  NA_CHECK_EQ(store.EntryCount(), 2u);

  const UserWordSpan span = store.LookupByCode(code);
  NA_REQUIRE(span.count == 2u);
  // bump 两次的词应排在前面（权重降序）。
  NA_CHECK_EQ(std::string(span.data[0].text, span.data[0].textLen), std::string("你好"));
  NA_CHECK(span.data[0].weight > span.data[1].weight);
  store.Close();
  RemoveTemp(path);
}

NA_TEST_CASE(userfreq_persists_across_reopen) {
  const std::wstring path = TempPath("userfreq-persist");

  const noadime::u64 code = UserFreqStore::HashCode("shijie");
  {
    UserFreqStore store;
    NA_REQUIRE(store.Open(path));
    store.Bump(code, "世界");
    store.Bump(code, "师姐");
    store.FlushNow();
    NA_CHECK(!store.IsDegraded());
    NA_CHECK_EQ(store.EntryCount(), 2u);
  }
  {
    UserFreqStore store;
    NA_REQUIRE(store.Open(path));
    NA_CHECK_EQ(store.EntryCount(), 2u);
    const UserWordSpan span = store.LookupByCode(code);
    NA_CHECK_EQ(span.count, 2u);
    store.Close();
  }
  RemoveTemp(path);
}

NA_TEST_CASE(userfreq_corrupt_file_degrades_silently) {
  const std::wstring path = TempPath("userfreq-corrupt");
  const char garbage[] = "NOAUFREQ-but-broken-payload-0000000000";
  NA_REQUIRE(noadime::WriteFileAll(
      path, noadime::ByteSpan(reinterpret_cast<const noadime::u8*>(garbage), sizeof(garbage) - 1)));

  UserFreqStore store;
  const bool opened = store.Open(path);
  // 打开可以"成功"（新建空表），但必须进入降级态，且不崩溃。
  if (opened) {
    NA_CHECK(store.IsDegraded());
    NA_CHECK_EQ(store.EntryCount(), 0u);
    store.Bump(UserFreqStore::HashCode("ni"), "你");
    NA_CHECK_EQ(store.EntryCount(), 1u);
    store.Close();
  }
  RemoveTemp(path);
}

NA_TEST_CASE(userfreq_unknown_code_returns_empty_span) {
  const std::wstring path = TempPath("userfreq-empty");
  UserFreqStore store;
  NA_REQUIRE(store.Open(path));
  const UserWordSpan span = store.LookupByCode(0x1234567890ABCDEFull);
  NA_CHECK(span.empty());
  NA_CHECK_EQ(span.count, 0u);
  store.Close();
  RemoveTemp(path);
}

NA_TEST_CASE(userfreq_hash_is_stable) {
  // 查询侧与存储侧必须用同一个哈希（否则 bump 的记录永远查不到）。
  NA_CHECK_EQ(UserFreqStore::HashCode("nihao"), UserFreqStore::HashCode("nihao"));
  NA_CHECK(UserFreqStore::HashCode("nihao") != UserFreqStore::HashCode("nihaoo"));
}
