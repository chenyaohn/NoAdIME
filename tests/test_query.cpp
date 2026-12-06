// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 查询主流程（4.3 / D11 双路解释）+ 排序 / 去重 / 截断。
//
// D11 验收判据（R10，可判定）：20 个高频全拼词（**必须含 tang/mang/lang/gang/bang/
// pang/dang/fang/yang/wang**）查询后，**首屏前 3 位不得出现另一路解释的候选**。
//
// 判定原理：`tang` 的双拼解是 (t,a)=ta + (n,g)=neng → 字母串 `taneng`；按 D4
// "整串字母做索引键"，词库里没有 `taneng` 这个整词条目 → posting 为空 → 零污染。

#include <string>
#include <vector>

#include "TestEnv.h"
#include "TestFramework.h"
#include "common/Settings.h"
#include "core/dict/DictSnapshot.h"
#include "core/engine/EngineHost.h"
#include "core/query/QueryService.h"

using noadime::core::CandidateList;
using noadime::core::EngineHost;
using noadime::core::Origin;
using noadime::core::QueryService;
using noadime::core::Tier;

namespace {

const char* const kHighFrequencyFullPinyin[] = {
    "tang",   "mang",   "lang",   "gang",    "bang",    "pang",    "dang",
    "fang",   "yang",   "wang",   "nihao",   "zhongguo", "shijie", "women",
    "zhongwen", "shurufa", "mingtian", "beijing", "shanghai", "tiaojian",
};

bool EngineReady() {
  return noadime::test::SchemeReady() && EngineHost::Instance().EnsureLoaded();
}

}  // namespace

NA_TEST_CASE(query_d11_twenty_words_no_cross_path_pollution) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable (scheme.bin or main.dict missing)");
  }
  EngineHost& host = EngineHost::Instance();
  QueryService query(host);
  int contaminated = 0;
  for (const char* code : kHighFrequencyFullPinyin) {
    const CandidateList list = query.Query(code);
    if (list.count <= 0) {
      std::printf("  no candidates for %s\n", code);
      NA_CHECK(list.count > 0);
      continue;
    }
    const int inspected = list.count < 3 ? list.count : 3;
    for (int i = 0; i < inspected; ++i) {
      if (list.items[i].origin != Origin::FullPinyin) {
        ++contaminated;
        std::printf("  contamination: code=%s index=%d origin=%d\n", code, i,
                    static_cast<int>(list.items[i].origin));
      }
    }
  }
  NA_CHECK_EQ(contaminated, 0);
}

NA_TEST_CASE(query_ac03_full_pinyin_nihao) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  const CandidateList list = query.Query("nihao");
  NA_REQUIRE(list.count > 0);
  NA_CHECK_EQ(std::string(list.items[0].text, list.items[0].textLen), std::string("你好"));
  NA_CHECK(list.items[0].origin == Origin::FullPinyin);
  NA_CHECK(list.items[0].tier == Tier::Exact);
}

NA_TEST_CASE(query_ac04_shuangpin_nihk) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  const CandidateList list = query.Query("nihk");
  NA_REQUIRE(list.count > 0);
  NA_CHECK_EQ(std::string(list.items[0].text, list.items[0].textLen), std::string("你好"));
  NA_CHECK(list.items[0].origin == Origin::Shuangpin);
  NA_CHECK(list.items[0].tier == Tier::Exact);
}

NA_TEST_CASE(query_scheme_settings_gate_each_path) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  QueryService::KeyEntry keys[8]{};

  noadime::InputSettings shuangpinOnly;
  shuangpinOnly.fullPinyin = false;
  shuangpinOnly.shuangpin = true;
  query.ApplySettings(shuangpinOnly);
  const int shuangpinCount = query.BuildKeysDual("ni", keys, 8);
  NA_REQUIRE(shuangpinCount == 1);
  NA_CHECK(keys[0].origin == Origin::Shuangpin);

  noadime::InputSettings fullOnly;
  fullOnly.fullPinyin = true;
  fullOnly.shuangpin = false;
  query.ApplySettings(fullOnly);
  const int fullCount = query.BuildKeysDual("nihk", keys, 8);
  for (int i = 0; i < fullCount; ++i) {
    NA_CHECK(keys[i].origin == Origin::FullPinyin);
  }
}

NA_TEST_CASE(query_dual_path_hits_are_deduplicated) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  // `n`：全拼路（n 前缀补全）与双拼路（单键 pending 补全）都可能命中同一批词，
  // 去重后同一文本只能出现一次。
  const CandidateList list = query.Query("ni");
  NA_REQUIRE(list.count > 0);
  int duplicates = 0;
  for (int i = 0; i < list.count; ++i) {
    for (int j = i + 1; j < list.count; ++j) {
      if (list.items[i].textHash == list.items[j].textHash) {
        ++duplicates;
      }
    }
  }
  NA_CHECK_EQ(duplicates, 0);
}

NA_TEST_CASE(query_taneng_produces_no_posting) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  const noadime::core::DictSnapshotPtr snapshot = EngineHost::Instance().Snapshot();
  NA_REQUIRE(snapshot != nullptr);
  // D4：整串字母做索引键 → 错误解码串查不到任何 posting（这是 D11 零污染的基础）。
  NA_CHECK(snapshot->LookupExact("taneng").empty());
  NA_CHECK(!snapshot->LookupExact("tang").empty());
}

NA_TEST_CASE(query_result_is_truncated_and_paged) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  const CandidateList list = query.Query("n");
  NA_CHECK(list.count <= noadime::kMaxCandidates);
  if (list.count > 0) {
    NA_CHECK(list.totalPages >= 1);
    NA_CHECK(list.totalPages <= noadime::kMaxPages);
  }
}

NA_TEST_CASE(query_exact_tier_never_after_fuzzy) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  const CandidateList list = query.Query("zhi");
  NA_REQUIRE(list.count > 0);
  for (int i = 1; i < list.count; ++i) {
    NA_CHECK(static_cast<int>(list.items[i - 1].tier) <= static_cast<int>(list.items[i].tier));
  }
}

NA_TEST_CASE(query_empty_and_garbage_inputs_are_safe) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  NA_CHECK_EQ(query.Query("").count, 0);
  NA_CHECK_EQ(query.Query("'").count, 0);
  // 纯非法键（大写、数字）被规范化后不产生候选，也不崩溃。
  const CandidateList upper = query.Query("NIHAO");
  NA_CHECK(upper.count >= 0);
}

// 开发期缝（`EngineHost::SetPathsForTools`）的**唯一硬约束**：
// 加载完成后必须拒绝改路径，且不得偷偷把已加载状态换掉。
//
// 为什么这条必须有测试：这个 API 只为 `tools/bench` 存在（`Paths::Get()` 只认 exe
// 同级目录，没有注入就没法对着任意词库跑同一份生产代码）。它是唯一一个能"换词库"的
// 入口，一旦有人以为可以运行期热切词库去调它，就会与热重载/查询并发撞车。
// 所以行为固定为：**首次 EnsureLoaded 之前有效，之后一律 false 且无副作用**。
NA_TEST_CASE(engine_paths_injection_only_before_load) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  EngineHost& host = EngineHost::Instance();
  // 先确保已加载（幂等；若前面的用例已加载，这里直接返回 true）。
  NA_REQUIRE(host.EnsureLoaded());

  const noadime::core::DictSnapshotPtr before = host.Snapshot();
  const bool beforeValid = before != nullptr && before->IsValid();
  const noadime::u32 beforeEntries = beforeValid ? before->EntryCount() : 0u;
  const std::wstring beforeMain = host.DataPathsRef().mainDict;

  // 指向一个不存在的目录/词库：如果它真被接受了，后续任何查询都会降级为空快照。
  noadime::DataPaths bogus{};
  bogus.installDir = L"Z:\\noadime-does-not-exist";
  bogus.dictDir = bogus.installDir;
  bogus.mainDict = L"Z:\\noadime-does-not-exist\\main.dict";
  bogus.schemeBin = L"Z:\\noadime-does-not-exist\\scheme.bin";
  bogus.memoryOnly = true;

  NA_CHECK(host.SetPathsForTools(bogus) == false);

  // 副作用检查：快照没被换手、entries 不变、路径没被改写。
  const noadime::core::DictSnapshotPtr after = host.Snapshot();
  NA_CHECK(after.get() == before.get());
  NA_CHECK_EQ(after != nullptr ? after->EntryCount() : 0u, beforeEntries);
  NA_CHECK(host.DataPathsRef().mainDict == beforeMain);

  // 拒绝之后引擎仍然可用（不是"拒绝的同时把状态搞坏了"）。
  QueryService query(host);
  NA_CHECK(query.Query("nihao").count > 0);
}
