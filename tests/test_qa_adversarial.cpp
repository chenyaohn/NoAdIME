// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// QA 阶段一「对抗性补测」（docs/qa-report-phase1.md §4）。
//
// 与工程师已写用例的关系：
//   - 已有用例是「每个分支各举一例」，本文件补的是**分支边界矩阵**、
//     **两条实现路径互相印证**（O(1) 快路径 vs 解码器慢路径）、
//     **分配/越界/长度边界**、以及 **D11 双路键集的精确形状**。
//   - 不改动任何已有用例的期望值；本文件只新增。
//
// 判定约定：断言写的是 PRD / ARCHITECTURE / DECISIONS 的口径；若某条断言失败，
// 说明实现与文档不一致（缺陷），不是把断言放宽的理由。

#include <windows.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>

#include "TestEnv.h"
#include "TestFramework.h"
#include "core/engine/EngineHost.h"
#include "core/pinyin/ShuangpinDecoder.h"
#include "core/pinyin/SchemeTables.h"
#include "core/query/Candidate.h"
#include "core/query/QueryService.h"
#include "tsf/KeyHandler.h"

using noadime::core::CandidateList;
using noadime::core::DecodeStatus;
using noadime::core::EngineHost;
using noadime::core::Origin;
using noadime::core::QueryService;
using noadime::core::SchemeTables;
using noadime::core::ShuangpinDecoder;
using noadime::core::Tier;
// Round 2：长度量纲契约的断言要直接用这两个常量（见第五节）。
using noadime::kMaxCandidates;
using noadime::kMaxCodeLen;
using noadime::kMaxLetterLen;
// Round 2-B：数字选词判定层的页/槽契约（见第七节）。
using noadime::kPageSize;
using noadime::u32;
using noadime::tsf::KeyAction;
using noadime::tsf::KeyHandler;
using noadime::tsf::KeyInput;
using noadime::tsf::KeyState;

namespace noadime {
namespace qa {

/// 全局堆分配计数（见下方 operator new/delete 覆盖）。
std::atomic<long long> g_heapAllocations{0};

}  // namespace qa
}  // namespace noadime

// ---------------------------------------------------------------------------
// 全局 operator new/delete 覆盖：只计数，不改变分配行为。
//
// 目的：把「判定路径无堆分配」（不变量 ③）从"读代码觉得没有"变成可判定断言。
// 只在断言区间内读计数差值，因此不会干扰其它用例。
// ---------------------------------------------------------------------------
void* operator new(std::size_t size) {
  ++::noadime::qa::g_heapAllocations;
  void* memory = std::malloc(size == 0 ? 1 : size);
  if (memory == nullptr) {
    throw std::bad_alloc();
  }
  return memory;
}

void* operator new[](std::size_t size) {
  ++::noadime::qa::g_heapAllocations;
  void* memory = std::malloc(size == 0 ? 1 : size);
  if (memory == nullptr) {
    throw std::bad_alloc();
  }
  return memory;
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
  ++::noadime::qa::g_heapAllocations;
  return std::malloc(size == 0 ? 1 : size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  ++::noadime::qa::g_heapAllocations;
  return std::malloc(size == 0 ? 1 : size);
}

void operator delete(void* memory) noexcept {
  std::free(memory);
}
void operator delete[](void* memory) noexcept {
  std::free(memory);
}
void operator delete(void* memory, std::size_t) noexcept {
  std::free(memory);
}
void operator delete[](void* memory, std::size_t) noexcept {
  std::free(memory);
}
void operator delete(void* memory, const std::nothrow_t&) noexcept {
  std::free(memory);
}
void operator delete[](void* memory, const std::nothrow_t&) noexcept {
  std::free(memory);
}

namespace {

/// 中文态默认状态（`scheme` 由调用方决定是否挂上真表）。
KeyState MakeState(int codeLen, char lastKey, int candidateCount, bool withScheme) {
  KeyState state;
  state.chineseMode = true;
  state.composing = codeLen > 0;
  state.codeLen = codeLen;
  state.lastKey = lastKey;
  state.candidateCount = candidateCount;
  state.scheme = (withScheme && noadime::test::SchemeReady()) ? &noadime::test::Scheme() : nullptr;
  return state;
}

KeyInput SemicolonDown() {
  KeyInput input;
  input.vk = VK_OEM_1;
  return input;
}

KeyInput LetterDown(char letter) {
  KeyInput input;
  input.vk = static_cast<noadime::u32>(letter - 'a' + 'A');
  return input;
}

bool EngineReady() {
  return noadime::test::SchemeReady() && EngineHost::Instance().EnsureLoaded();
}

/// 半角 `;` 在中文态下的四个合法落点（A6 分支 1~4）。
bool IsSemicolonOutcome(KeyAction action) {
  return action == KeyAction::AppendCode || action == KeyAction::PunctConvert ||
         action == KeyAction::PunctConvertCommitFirst ||
         action == KeyAction::PunctConvertClearFirst;
}

}  // namespace

// ---------------------------------------------------------------------------
// 一、A6 五分支的边界组合矩阵
// ---------------------------------------------------------------------------

NA_TEST_CASE(qa_keysink_semicolon_five_branch_matrix) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const SchemeTables& scheme = noadime::test::Scheme();
  const char lastKeys[] = {'\0', 'a', 'b', 'm', 'n', 'j', 'v', 'z', ';', 'M', '1'};
  const int candidateCounts[] = {0, 1, 9, 45};

  int appendCode = 0;
  int punctConvert = 0;
  int commitFirst = 0;
  int clearFirst = 0;

  for (int codeLen = 0; codeLen <= 7; ++codeLen) {
    for (const char lastKey : lastKeys) {
      for (const int candidateCount : candidateCounts) {
        const KeyState state = MakeState(codeLen, lastKey, candidateCount, true);
        const KeyAction action = KeyHandler::Decide(SemicolonDown(), state);

        // (a) 五分支穷尽：中文态下 `;` 永远落在四支之一，**绝不 Pass**（≠ 吞键）。
        NA_CHECK(IsSemicolonOutcome(action));
        // (b) `Decide` 必须把 `;` 原样委派给 `DecideSemicolon`（唯一判定源）。
        NA_CHECK(action == KeyHandler::DecideSemicolon(state));

        // (c) 分支 1 的必要条件（逐项独立断言，失败时能定位是哪一项）。
        if (action == KeyAction::AppendCode) {
          ++appendCode;
          NA_CHECK(codeLen > 0);
          NA_CHECK((codeLen % 2) == 1);
          NA_CHECK(scheme.ShuangpinFinalOk(lastKey));
        }
        // (d) codeLen == 0 → 恒为分支 4（直接上屏 `；`）。
        if (codeLen <= 0) {
          NA_CHECK(action == KeyAction::PunctConvert);
        }
        if (action == KeyAction::PunctConvert) {
          ++punctConvert;
          NA_CHECK(codeLen <= 0);
        }
        // (e) 分支 2/3 的回退条件必须与 candidateCount 严格对应。
        if (action == KeyAction::PunctConvertCommitFirst) {
          ++commitFirst;
          NA_CHECK(candidateCount > 0);
          NA_CHECK(codeLen > 0);
        }
        if (action == KeyAction::PunctConvertClearFirst) {
          ++clearFirst;
          NA_CHECK(candidateCount <= 0);
          NA_CHECK(codeLen > 0);
        }
      }
    }
  }

  // 矩阵必须真的覆盖到四个中文态分支（否则上面全是空跑）。
  NA_CHECK(appendCode > 0);
  NA_CHECK(punctConvert > 0);
  NA_CHECK(commitFirst > 0);
  NA_CHECK(clearFirst > 0);
}

NA_TEST_CASE(qa_keysink_semicolon_without_scheme_degrades_to_punct) {
  // `scheme == nullptr`（引擎降级 / scheme.bin 缺失）：分支 1 不可能成立，
  // 但 `;` 仍然必须"有落点"——降级时退化为纯标点，不许 Pass。
  for (int codeLen = 0; codeLen <= 4; ++codeLen) {
    for (const int candidateCount : {0, 3}) {
      const KeyState state = MakeState(codeLen, 'm', candidateCount, false);
      const KeyAction action = KeyHandler::Decide(SemicolonDown(), state);
      NA_CHECK(action != KeyAction::AppendCode);
      NA_CHECK(IsSemicolonOutcome(action));
      if (codeLen <= 0) {
        NA_CHECK(action == KeyAction::PunctConvert);
      } else if (candidateCount > 0) {
        NA_CHECK(action == KeyAction::PunctConvertCommitFirst);
      } else {
        NA_CHECK(action == KeyAction::PunctConvertClearFirst);
      }
    }
  }
}

NA_TEST_CASE(qa_keysink_semicolon_english_mode_always_passes) {
  // 英文态（含 Shift+`;` → `:`）：五个分支都不该接管，必须直通宿主（P0-05）。
  KeyState english = MakeState(3, 'm', 5, true);
  english.chineseMode = false;
  NA_CHECK(KeyHandler::Decide(SemicolonDown(), english) == KeyAction::Pass);
  KeyInput shifted = SemicolonDown();
  shifted.shift = true;
  NA_CHECK(KeyHandler::Decide(shifted, english) == KeyAction::Pass);
  // Ctrl/Alt/Win 在场时同样放行（保护宿主快捷键）。
  KeyInput ctrlSemicolon = SemicolonDown();
  ctrlSemicolon.ctrl = true;
  const KeyState chinese = MakeState(1, 'm', 5, true);
  NA_CHECK(KeyHandler::Decide(ctrlSemicolon, chinese) == KeyAction::Pass);
}

NA_TEST_CASE(qa_keysink_odd_length_is_not_sufficient_for_branch1) {
  // 分支 1 的两个必要条件各自不能单独成立：
  //   奇数长度 + 非法末位键（v = zh，无 zhing）→ 分支 3，不是 1；
  //   偶数长度 + 合法末位键（m 可接 ;）→ 分支 2/3，不是 1。
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const KeyState v = MakeState(1, 'v', 0, true);
  NA_CHECK(KeyHandler::DecideSemicolon(v) == KeyAction::PunctConvertClearFirst);

  const KeyState evenM = MakeState(2, 'm', 0, true);
  NA_CHECK(KeyHandler::DecideSemicolon(evenM) == KeyAction::PunctConvertClearFirst);

  const KeyState evenMWithCandidates = MakeState(4, 'm', 2, true);
  NA_CHECK(KeyHandler::DecideSemicolon(evenMWithCandidates) ==
           KeyAction::PunctConvertCommitFirst);

  // 负数 / 越界 codeLen（防御性）：按"编码为空"处理，不许越界读。
  const KeyState negative = MakeState(-1, 'm', 0, true);
  NA_CHECK(KeyHandler::DecideSemicolon(negative) == KeyAction::PunctConvert);
}

// ---------------------------------------------------------------------------
// 二、`;` 既是分号键又是双拼 `ing` 韵母键：快路径与慢路径必须一致
// ---------------------------------------------------------------------------

NA_TEST_CASE(qa_shuangpin_final_ok_agrees_with_decoder) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const SchemeTables& scheme = noadime::test::Scheme();
  const ShuangpinDecoder decoder(scheme);

  // 分支 1 的判定是 O(1) 查表（`ShuangpinFinalOk`），查询侧却走完整解码器。
  // 两条实现若漂移，表现为"§；进了编码但编码完全无法解释"（死编码）。
  // 这里对全部 27 个键位（a-z + ';'）逐键比对两路结论。
  int accepted = 0;
  for (int index = 0; index < 27; ++index) {
    const char key = SchemeTables::KeyFromIndex(index);
    NA_CHECK(key != '\0');
    const std::string code = std::string(1, key) + std::string(1, ';');
    const auto decoded = decoder.Decode(code);
    const bool fastPath = scheme.ShuangpinFinalOk(key);
    const bool slowPath = (decoded.status == DecodeStatus::Ok && !decoded.letters.empty());
    if (fastPath != slowPath) {
      std::printf("  fast/slow mismatch: key=%c fast=%d slow=%d letters=%s\n", key,
                  fastPath ? 1 : 0, slowPath ? 1 : 0, decoded.letters.c_str());
    }
    NA_CHECK_EQ(fastPath, slowPath);
    if (fastPath) {
      ++accepted;
      // `;` 在搜狗双拼里只映射到 `ing`：解码结果必须以 ing 结尾。
      NA_CHECK(decoded.letters.size() >= 3);
      NA_CHECK_EQ(decoded.letters.substr(decoded.letters.size() - 3), std::string("ing"));
    }
  }
  // 至少 m/n/j/b/p/q/x/y 这 8 个首字母可接 `;`（SchemeTables.h 注释口径）。
  NA_CHECK(accepted >= 8);
  for (const char key : {'m', 'n', 'j', 'b', 'p', 'q', 'x', 'y'}) {
    NA_CHECK_EQ(scheme.ShuangpinFinalOk(key), true);
  }
  // 反例：v(zh) / h / g 后续 `ing` 无此音节。
  for (const char key : {'v', 'h', 'g', 'r', 'z', 'c', 's'}) {
    NA_CHECK_EQ(scheme.ShuangpinFinalOk(key), false);
  }
}

NA_TEST_CASE(qa_semicolon_ing_two_key_chain) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  // 状态机级链式推演（纯函数，逐步手工推进 KeyState）：
  //   `m` → 编码 "m"（1 位）→ `;` 必须进编码 → "m;"（2 位，双拼解 ming）
  //   再按 `;` → 偶数长度 → 不可能再进编码，只能上屏 `；`
  const KeyState afterM = MakeState(1, 'm', 0, true);
  NA_CHECK(KeyHandler::Decide(LetterDown('m'), afterM) == KeyAction::AppendCode);
  NA_CHECK(KeyHandler::DecideSemicolon(afterM) == KeyAction::AppendCode);

  const KeyState afterMSemicolon = MakeState(2, ';', 3, true);
  const KeyAction second = KeyHandler::Decide(SemicolonDown(), afterMSemicolon);
  NA_CHECK(second == KeyAction::PunctConvertCommitFirst);

  // 解码侧确认 "m;" 确实是 ming（编码串可解释，不是死编码）。
  const ShuangpinDecoder decoder(noadime::test::Scheme());
  const auto decoded = decoder.Decode("m;");
  NA_CHECK_EQ(static_cast<int>(decoded.status), static_cast<int>(DecodeStatus::Ok));
  NA_CHECK_EQ(decoded.letters, std::string("ming"));

  // 反向确认：`v`（zh）+ `;` 在分支 3，且解码器同样拒绝 —— 两支口径一致。
  const KeyState afterV = MakeState(1, 'v', 0, true);
  NA_CHECK(KeyHandler::DecideSemicolon(afterV) == KeyAction::PunctConvertClearFirst);
  const auto zhing = decoder.Decode("v;");
  NA_CHECK_EQ(static_cast<int>(zhing.status), static_cast<int>(DecodeStatus::NotShuangpin));
}

// ---------------------------------------------------------------------------
// 三、不变量 ③：判定路径无堆分配
// ---------------------------------------------------------------------------

NA_TEST_CASE(qa_decide_is_allocation_free) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  // 预热：把 scheme 表、静态对象等一次性初始化掉，避免算进首个调用。
  const KeyState warm = MakeState(1, 'm', 3, true);
  (void)KeyHandler::Decide(SemicolonDown(), warm);

  const long long before = noadime::qa::g_heapAllocations.load();
  long long checksum = 0;
  for (int round = 0; round < 64; ++round) {
    for (int codeLen = 0; codeLen <= 5; ++codeLen) {
      for (const char lastKey : {'\0', 'm', 'n', 'v', ';'}) {
        const KeyState state = MakeState(codeLen, lastKey, (round & 1) == 0 ? 0 : 9, true);
        checksum += static_cast<long long>(KeyHandler::DecideSemicolon(state));
        checksum += static_cast<long long>(KeyHandler::Decide(SemicolonDown(), state));
      }
    }
    // 标点键（走 MapVirtualKeyW）与非分号键也一并纳入。
    KeyInput comma;
    comma.vk = VK_OEM_COMMA;
    const KeyState composing = MakeState(3, 'o', 2, true);
    checksum += static_cast<long long>(KeyHandler::Decide(comma, composing));
    checksum += static_cast<long long>(KeyHandler::Decide(LetterDown('a'), composing));
  }
  const long long after = noadime::qa::g_heapAllocations.load();
  std::printf("  allocations during %d decide calls: %lld (checksum=%lld)\n", 64 * (6 * 5 * 2 + 2),
              after - before, checksum);
  if (after != before) {
    std::printf("  FAIL: 判定路径发生 %lld 次堆分配（不变量 ③ 不成立）\n", after - before);
  }
  NA_CHECK_EQ(after, before);
}

// ---------------------------------------------------------------------------
// 四、D11 双路解释：键集的精确形状与 origin tie-break
// ---------------------------------------------------------------------------

NA_TEST_CASE(qa_query_dual_path_keys_exact_shape) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  QueryService::KeyEntry keys[8];
  const ShuangpinDecoder decoder(noadime::test::Scheme());

  // `ni`：两路都解出同一字母串（全拼 ni / 双拼 (n,i)=ni）→ 两条键、字母串相同。
  // 这是 D11 "两路重合" 的**真实**样本（去重后只剩一条候选）。
  const int niCount = query.BuildKeysDual("ni", keys, 8);
  NA_CHECK_EQ(niCount, 2);
  if (niCount == 2) {
    NA_CHECK_EQ(keys[0].letters, std::string("ni"));
    NA_CHECK(keys[0].origin == Origin::FullPinyin);
    NA_CHECK_EQ(keys[1].letters, std::string("ni"));
    NA_CHECK(keys[1].origin == Origin::Shuangpin);
  }

  // `mama`：同样两路重合（双拼 (m,a)+(m,a)）。
  NA_CHECK_EQ(static_cast<int>(decoder.Decode("mama").status),
              static_cast<int>(DecodeStatus::Ok));
  const int mamaCount = query.BuildKeysDual("mama", keys, 8);
  NA_CHECK_EQ(mamaCount, 2);
  if (mamaCount == 2) {
    NA_CHECK_EQ(keys[0].letters, std::string("mama"));
    NA_CHECK_EQ(keys[1].letters, std::string("mama"));
    NA_CHECK(keys[1].origin == Origin::Shuangpin);
  }

  // `xian`：ARCHITECTURE 4.3 / R10 把它举成"两路解出同一字母串"的例子，
  // 实际不成立：双拼里零声母 `an` 的键是 `oj`，`(a,n)` 不是合法键对，
  // 因此双拼路整路作废，只有全拼一条键（结论见报告 §5「建议」）。
  NA_CHECK_EQ(static_cast<int>(decoder.Decode("xian").status),
              static_cast<int>(DecodeStatus::NotShuangpin));
  const int xianCount = query.BuildKeysDual("xian", keys, 8);
  NA_CHECK_EQ(xianCount, 1);
  if (xianCount == 1) {
    NA_CHECK_EQ(keys[0].letters, std::string("xian"));
    NA_CHECK(keys[0].origin == Origin::FullPinyin);
  }

  // `tang`：全拼 tang；双拼 (t,a)=ta + (n,g)=neng → taneng（R10 的推演口径）。
  const int tangCount = query.BuildKeysDual("tang", keys, 8);
  NA_CHECK_EQ(tangCount, 2);
  if (tangCount == 2) {
    NA_CHECK_EQ(keys[0].letters, std::string("tang"));
    NA_CHECK(keys[0].origin == Origin::FullPinyin);
    NA_CHECK_EQ(keys[1].letters, std::string("taneng"));
    NA_CHECK(keys[1].origin == Origin::Shuangpin);
  }

  // `nihk`：全拼不可解（h/k 不是合法音节片段），只有双拼一路 → nihao。
  const int nihkCount = query.BuildKeysDual("nihk", keys, 8);
  NA_CHECK_EQ(nihkCount, 1);
  if (nihkCount == 1) {
    NA_CHECK_EQ(keys[0].letters, std::string("nihao"));
    NA_CHECK(keys[0].origin == Origin::Shuangpin);
  }

  // `m;`：`;` 被双拼消费为 ing → ming；全拼路因含 `;` 整路作废。
  const int mingCount = query.BuildKeysDual("m;", keys, 8);
  NA_CHECK_EQ(mingCount, 1);
  if (mingCount == 1) {
    NA_CHECK_EQ(keys[0].letters, std::string("ming"));
    NA_CHECK(keys[0].origin == Origin::Shuangpin);
  }

  // 空串 / 全非法字符：0 条键，不崩。
  NA_CHECK_EQ(query.BuildKeysDual("", keys, 8), 0);
  NA_CHECK_EQ(query.BuildKeysDual("'''", keys, 8), 0);
}

NA_TEST_CASE(qa_query_origin_tiebreak_prefers_full_pinyin) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  // `ni` 两路解出同一字母串、同权重、同 Tier —— 唯一差别是 origin。
  // 设计口径（D11 / Candidate.h）：Phrase > FullPinyin > Shuangpin。
  // 若实现按"各路独立追加"，同一个词会在这里出现两次（textHash 相同）。
  const CandidateList list = query.Query("ni");
  NA_REQUIRE(list.count > 0);
  int niHits = 0;
  for (int i = 0; i < list.count; ++i) {
    const std::string text(list.items[i].text, list.items[i].textLen);
    if (text == "你") {
      ++niHits;
      NA_CHECK(list.items[i].origin == Origin::FullPinyin);
    }
  }
  NA_CHECK_EQ(niHits, 1);
  // 同权重下的次序键：任何 Shuangpin 候选都不得排在等权重的 FullPinyin 候选之前。
  for (int i = 1; i < list.count; ++i) {
    const auto& prev = list.items[i - 1];
    const auto& cur = list.items[i];
    if (prev.tier == cur.tier && prev.effWeight == cur.effWeight) {
      NA_CHECK(static_cast<int>(prev.origin) <= static_cast<int>(cur.origin));
    }
  }
}

NA_TEST_CASE(qa_query_no_duplicates_and_stable_order_over_all_short_codes) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  const char kAlphabet[] = "abcdefghijklmnopqrstuvwxyz;";

  int codes = 0;
  int withCandidates = 0;
  for (int len = 1; len <= 2; ++len) {
    const int combinations = (len == 1) ? 27 : 27 * 27;
    for (int value = 0; value < combinations; ++value) {
      std::string code;
      int rest = value;
      for (int position = 0; position < len; ++position) {
        code.push_back(kAlphabet[rest % 27]);
        rest /= 27;
      }
      const CandidateList list = query.Query(code);
      ++codes;
      if (list.count > 0) {
        ++withCandidates;
      }
      // ① 去重：同一个词（textHash）不得出现两次（跨路径独立追加会破坏这条）。
      for (int i = 0; i < list.count; ++i) {
        for (int j = i + 1; j < list.count; ++j) {
          if (list.items[i].textHash == list.items[j].textHash) {
            std::printf("  duplicate text in code=%s\n", code.c_str());
            NA_CHECK(list.items[i].textHash != list.items[j].textHash);
          }
        }
      }
      // ② 上限与分页。
      NA_CHECK(list.count <= noadime::kMaxCandidates);
      NA_CHECK_EQ(list.totalPages, (list.count + noadime::kPageSize - 1) / noadime::kPageSize);
      NA_CHECK(list.totalPages <= noadime::kMaxPages);
      // ③ 排序主键单调：(tier, -effWeight, origin)。
      for (int i = 1; i < list.count; ++i) {
        const auto& prev = list.items[i - 1];
        const auto& cur = list.items[i];
        NA_CHECK(static_cast<int>(prev.tier) <= static_cast<int>(cur.tier));
        if (prev.tier == cur.tier) {
          NA_CHECK(prev.effWeight >= cur.effWeight);
          if (prev.effWeight == cur.effWeight) {
            NA_CHECK(static_cast<int>(prev.origin) <= static_cast<int>(cur.origin));
          }
        }
      }
    }
  }
  std::printf("  codes=%d withCandidates=%d\n", codes, withCandidates);
  NA_CHECK_EQ(codes, 27 + 27 * 27);
  NA_CHECK(withCandidates > 0);
}

NA_TEST_CASE(qa_query_exact_tier_outranks_variants_on_all_short_codes) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  // P0-19~P0-22：精确候选序号恒小于纠错候选（全量抽查，不只 `zhi` 一例）。
  const char* const codes[] = {"zhi", "shi", "chi", "zi", "ci", "si", "nihk", "xian", "ming"};
  for (const char* code : codes) {
    const CandidateList list = query.Query(code);
    for (int i = 1; i < list.count; ++i) {
      NA_CHECK(static_cast<int>(list.items[i - 1].tier) <= static_cast<int>(list.items[i].tier));
    }
    for (int i = 0; i < list.count; ++i) {
      if (list.items[i].tier == Tier::Exact) {
        // 精确候选必须排在所有 Fuzzy / Typo 之前。
        for (int j = 0; j < i; ++j) {
          NA_CHECK(list.items[j].tier == Tier::Exact);
        }
      }
    }
  }
}

NA_TEST_CASE(qa_query_illegal_bytes_and_empty_are_safe) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  // 空串 / 单引号 / 非法 UTF-8 / Latin-1 高位字节 / 内嵌 NUL：一律不得崩，且不得凭空出候选。
  NA_CHECK_EQ(query.Query("").count, 0);
  NA_CHECK_EQ(query.Query("'").count, 0);
  NA_CHECK_EQ(query.Query(noadime::StringView("\xFF\xFE\x80", 3)).count, 0);
  NA_CHECK_EQ(query.Query(noadime::StringView("\xC4\xE3", 2)).count, 0);  // "你" 的 GBK 字节
  const std::string withNul("n\0i", 3);
  const CandidateList nul = query.Query(noadime::StringView(withNul.data(), withNul.size()));
  // NUL 被字符集过滤掉 → 等价于查询 "ni"：必须有候选且与 "ni" 完全一致。
  const CandidateList plain = query.Query("ni");
  NA_CHECK(nul.count > 0);
  NA_CHECK_EQ(nul.count, plain.count);
  // 大写必须降格（等价全小写），不能产生空结果。
  const CandidateList upper = query.Query("NIHAO");
  const CandidateList lower = query.Query("nihao");
  NA_CHECK(upper.count > 0);
  NA_CHECK_EQ(upper.count, lower.count);
  if (upper.count > 0 && lower.count > 0) {
    NA_CHECK_EQ(std::string(upper.items[0].text, upper.items[0].textLen),
                std::string(lower.items[0].text, lower.items[0].textLen));
  }
  // 超长编码（远超 kMaxCodeLen=32）：不得崩、不得越界、结果仍受上限约束。
  const std::string longCode(200, 'a');
  const CandidateList longList = query.Query(noadime::StringView(longCode.data(), longCode.size()));
  NA_CHECK(longList.count >= 0);
  NA_CHECK(longList.count <= noadime::kMaxCandidates);
  // 32 字符的双拼键串会解出 >>32 字母的全拼串（`vh` × 16 → zhuang × 16 = 96 字母），
  // 这是 kMaxCodeLen 与"解码后字母数"之间的第一条越界线索（见报告 §5）。
  const std::string shuangpinWide = std::string("vhvhvhvhvhvhvhvhvhvhvhvhvhvhvhvh");
  QueryService::KeyEntry wideKeys[8];
  const int wideCount = query.BuildKeysDual(noadime::StringView(shuangpinWide.data(), shuangpinWide.size()),
                                            wideKeys, 8);
  int widest = 0;
  for (int i = 0; i < wideCount; ++i) {
    const int length = static_cast<int>(wideKeys[i].letters.size());
    if (length > widest) {
      widest = length;
    }
    std::printf("  long code key[%d] len=%d origin=%d\n", i, length,
                static_cast<int>(wideKeys[i].origin));
  }
  NA_CHECK(wideCount >= 1);
  NA_CHECK(widest > noadime::kMaxCodeLen);
}

NA_TEST_CASE(qa_query_semicolon_in_full_pinyin_code_kills_candidate_list) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());
  // 行为记录（见报告 §5「一般」缺陷）：A6 分支 1 只看"末位键 + 长度奇偶"，
  // 不看**整串编码能否按双拼解释**。全拼用户打 `min` 后按 `;`：
  //   `min`（有候选） → 追加 `;` → 编码 "min;" → 双拼解 mi+ning = "miming"
  //   → 全拼路因含 `;` 整路作废 → 整串零候选 → 候选窗隐藏（E-12）。
  const CandidateList before = query.Query("min");
  NA_CHECK(before.count > 0);
  QueryService::KeyEntry keys[8];
  const int minSemicolonCount = query.BuildKeysDual("min;", keys, 8);
  for (int i = 0; i < minSemicolonCount; ++i) {
    std::printf("  min; key[%d] = %s origin=%d\n", i, keys[i].letters.c_str(),
                static_cast<int>(keys[i].origin));
  }
  NA_CHECK_EQ(minSemicolonCount, 1);
  NA_CHECK(keys[0].origin == Origin::Shuangpin);
  // 编码串整体被双拼解释成"另一个词"（mi + ning），全拼路因含 `;` 整路作废。
  NA_CHECK(keys[0].letters != std::string("min"));
  const CandidateList after = query.Query("min;");
  std::printf("  Query(\"min\").count=%d -> Query(\"min;\").count=%d (shuangpin key = %s)\n",
              before.count, after.count, keys[0].letters.c_str());
  NA_CHECK_EQ(after.count, 0);
}

// ---------------------------------------------------------------------------
// 五、长度量纲契约：`kMaxCodeLen`（按键数）vs `kMaxLetterLen`（字母数）
//
// Round 2 背景（docs/qa-report-phase1.md §5 致命 #1、§8.3）：
//   阶段一实测 `Segmentable` 对 > 32 字母的入参**越界写定长栈缓冲**（CWE-121，
//   x86 Release 实测 STATUS_STACK_BUFFER_OVERRUN；x64 Release 是静默越界）。
//   修法**不是**按 `kMaxCodeLen` 截断 —— 那会让合法长双拼编码（32 键理论最多展开
//   96 字母 = 16 对 × 6 字母；实测最坏值见 qa_max_shuangpin_expansion_fits_letter_bound）
//   经 VariantGen::Accept 被静默丢弃纠错候选，缺陷从"崩溃"变成"静默失效"。
//   正确修法是按**字母量纲**重开缓冲：`kMaxLetterLen = kMaxCodeLen * 4`。
//
// 因此本节的两类断言都**不许放宽**，且两类方向相反、必须同时守住：
//   (a) 超长/越界入参：**绝不能崩**。返回值可为 true 或 false（不约束取值）。
//   (b) 合法长编码：**绝不能被长度静默压成 false**。静默失效比崩溃更难发现。
// ---------------------------------------------------------------------------

NA_TEST_CASE(qa_segmentable_accepts_boundary_length) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const SchemeTables& scheme = noadime::test::Scheme();

  // 32 个键位是 `kMaxCodeLen` 的量纲上限，`aaa…a`（'a' 是合法单字母音节）必须可分段。
  const std::string thirtytwo(32, 'a');
  NA_CHECK_EQ(scheme.Segmentable(noadime::StringView(thirtytwo.data(), thirtytwo.size())), true);
  // 不可完全分段的串必须返回 false（唯一入口的返回值必须可信）。
  NA_CHECK_EQ(scheme.Segmentable("zzzz"), false);
  NA_CHECK_EQ(scheme.Segmentable(""), false);
}

NA_TEST_CASE(qa_segmentable_long_legal_letters_not_silently_false) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const SchemeTables& scheme = noadime::test::Scheme();

  // 防「修过头」的主断言：'a' 是合法单字母音节，故 n 个 'a' 必然可完整切分。
  // 只要 n 落在 `kMaxLetterLen` 契约内（> kMaxCodeLen 也算契约内），就必须返回 true。
  // 若实现改回按 kMaxCodeLen(32) 截断，33..128 会全部变 false —— 本用例立刻红。
  const int sizes[] = {33, 48, 64, 96, 127, kMaxLetterLen};
  for (const int n : sizes) {
    const std::string letters(static_cast<std::size_t>(n), 'a');
    const bool ok = scheme.Segmentable(noadime::StringView(letters.data(), letters.size()));
    std::printf("  Segmentable(%d x 'a') = %d\n", n, ok ? 1 : 0);
    NA_CHECK_EQ(ok, true);
  }
  // 量纲关系本身也必须成立（防有人把 kMaxLetterLen 改回与 kMaxCodeLen 相等）。
  NA_CHECK(kMaxLetterLen > kMaxCodeLen);
  NA_CHECK(kMaxLetterLen >= kMaxCodeLen * 3);  // 32 键最多展开 96 字母 = 3 倍
}

NA_TEST_CASE(qa_segmentable_over_hard_bound_never_crashes) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  const SchemeTables& scheme = noadime::test::Scheme();

  // 越过防御性硬上界（> kMaxLetterLen）：契约允许返回 false，**但绝不能崩**。
  // 这是阶段一致命 #1 的回归哨兵：若缓冲又改回小尺寸，x86 Release 会以
  // 0xC0000409（STATUS_STACK_BUFFER_OVERRUN）中止 —— 这里只要求"调用能返回"。
  const int sizes[] = {kMaxLetterLen + 1, 200, 512, 4096};
  for (const int n : sizes) {
    const std::string letters(static_cast<std::size_t>(n), 'a');
    const noadime::StringView view(letters.data(), letters.size());
    const bool first = scheme.Segmentable(view);
    const bool second = scheme.Segmentable(view);
    std::printf("  Segmentable(%d x 'a') = %d（超硬上界，取值不作约束）\n", n, first ? 1 : 0);
    NA_CHECK_EQ(first, second);  // 只断言"返回了且可重入一致"
  }
  std::fflush(stdout);
}

NA_TEST_CASE(qa_segmentable_decoded_long_letters_is_segmentable) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());

  // 生产触发路径复现：32 键 `vh`×16 → 双拼解出远超 32 字母的全拼串
  // → VariantGen::Accept → Segmentable(letters)。这条链是阶段一崩溃的实际入口。
  // 实测（本用例 stdout）：`vh` = `zhang`，5 字母/对，32 键 → **80 字母**。
  const std::string keyCode = "vhvhvhvhvhvhvhvhvhvhvhvhvhvhvhvh";  // 32 键
  NA_CHECK_EQ(keyCode.size(), static_cast<std::size_t>(kMaxCodeLen));
  QueryService::KeyEntry keys[8];
  const int keyCount =
      query.BuildKeysDual(noadime::StringView(keyCode.data(), keyCode.size()), keys, 8);
  NA_CHECK(keyCount >= 1);

  const SchemeTables& scheme = noadime::test::Scheme();
  bool sawLongKey = false;
  for (int i = 0; i < keyCount; ++i) {
    const std::string& letters = keys[i].letters;
    std::printf("  32 键解出 key[%d] len=%d origin=%d\n", i, static_cast<int>(letters.size()),
                static_cast<int>(keys[i].origin));
    if (letters.size() <= static_cast<std::size_t>(kMaxCodeLen)) {
      continue;
    }
    sawLongKey = true;
    // 修法必须覆盖到真实生产长度，不能只覆盖 32。
    NA_CHECK(letters.size() <= static_cast<std::size_t>(kMaxLetterLen));
    // 且必须**照实返回 true**，不能被长度静默压成 false（防修过头）。
    NA_CHECK_EQ(scheme.Segmentable(noadime::StringView(letters.data(), letters.size())), true);
  }
  NA_CHECK(sawLongKey);  // 未观察到长键说明这条路径没被覆盖，用例本身失效

  // 端到端不崩：同一 32 键编码走完整 Query（含 TypoVariants）。
  const CandidateList list = query.Query(noadime::StringView(keyCode.data(), keyCode.size()));
  std::printf("  Query(32 键 vh x16) count=%d\n", list.count);
  NA_CHECK(list.count >= 0);
  NA_CHECK(list.count <= noadime::kMaxCandidates);
}

NA_TEST_CASE(qa_max_shuangpin_expansion_fits_letter_bound) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());

  // `kMaxLetterLen` 的取值必须有现实依据，不能拍脑袋定。这里穷举全部 27×27 个两键组合，
  // 用**生产线自己的解码器**（BuildKeysDual）算出「每对键最多展开几个字母」，
  // 再乘 16 对（kMaxCodeLen 的一半）得到 32 键的真实最坏字母数，断言它被 kMaxLetterLen 覆盖。
  // 若键位表将来引入更长的韵母，这条用例会先红 —— 提醒同步上调 kMaxLetterLen，
  // 而不是等到用户打长编码时静默丢候选。
  const char* const keyLetters = "abcdefghijklmnopqrstuvwxyz;";
  int maxPerPair = 0;
  std::string argmax;
  for (int i = 0; keyLetters[i] != '\0'; ++i) {
    for (int j = 0; keyLetters[j] != '\0'; ++j) {
      const char code[3] = {keyLetters[i], keyLetters[j], '\0'};
      QueryService::KeyEntry keys[8];
      const int count = query.BuildKeysDual(code, keys, 8);
      for (int k = 0; k < count; ++k) {
        if (keys[k].origin != Origin::Shuangpin) {
          continue;
        }
        const int len = static_cast<int>(keys[k].letters.size());
        if (len > maxPerPair) {
          maxPerPair = len;
          argmax = std::string(code) + " -> " + keys[k].letters;
        }
      }
    }
  }
  std::printf("  键对最大展开 = %d 字母（%s）\n", maxPerPair, argmax.c_str());
  NA_CHECK(maxPerPair >= 4);  // 至少存在 4 字母韵母（iang / uang / iong）
  const int worstCaseLetters = (kMaxCodeLen / 2) * maxPerPair;
  std::printf("  32 键最坏字母数 = 16 x %d = %d，kMaxLetterLen = %d\n", maxPerPair, worstCaseLetters,
              kMaxLetterLen);
  NA_CHECK(worstCaseLetters <= kMaxLetterLen);
  std::fflush(stdout);
}

NA_TEST_CASE(qa_query_hard_limit_is_defense_in_depth) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());

  // `QueryService::Query` 入口的 `code.size() > kMaxCodeLen` 早返回（纵深防御）。
  // 按键层已拦，但查询层是纯函数入口（测试/导入也会直接调），必须自己再挡一次。
  const std::string atLimit(static_cast<std::size_t>(kMaxCodeLen), 'n');
  const CandidateList ok = query.Query(noadime::StringView(atLimit.data(), atLimit.size()));
  NA_CHECK(ok.count >= 0);
  NA_CHECK(ok.count <= noadime::kMaxCandidates);

  // 超一个字符即整串拒绝：返回空表，而不是"崩"或"截断后按前缀出候选"。
  const std::string overLimit(static_cast<std::size_t>(kMaxCodeLen) + 1, 'n');
  const CandidateList rejected =
      query.Query(noadime::StringView(overLimit.data(), overLimit.size()));
  std::printf("  Query(33 x 'n') count=%d（期望 0）\n", rejected.count);
  NA_CHECK_EQ(rejected.count, 0);
}

// ---------------------------------------------------------------------------
// 六、阶段一致命 #1 的回归哨兵（Round 2 起**无条件运行**）
//
// 阶段一这两条是 opt-in 的取证探针（`NA_QA_RUN_KNOWN_DEFECTS=1`），因为它们
// **必然**让进程中止。修复落地后按主理人要求：
//   ① 删掉 opt-in 开关，纳入默认用例集；
//   ② 断言**不再**写"33 字母必须返回 false"（那是把修法钉死成截断，方向错的），
//      只断言"**不崩**"+ 合法长编码"**必须 true**"（防修过头，见第五节）；
//   ③ x86 Release 是 0xC0000409 的唯一可靠观测点，必须在 x86 上单独跑过。
// ---------------------------------------------------------------------------

NA_TEST_CASE(qa_regression_phase1_crash_repro_14_keys) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());

  // 用户级最小复现：中文态连按 14 个键 `vh`×7。双拼解出 7 个 `zhang`（5 字母/对）
  // = 35 字母，已超过 kMaxCodeLen=32 → 阶段一在 Segmentable 内越界写栈缓冲打崩宿主进程。
  const std::string repro = "vhvhvhvhvhvhvh";
  NA_CHECK_EQ(repro.size(), static_cast<std::size_t>(14));
  QueryService::KeyEntry keys[8];
  const int keyCount = query.BuildKeysDual(noadime::StringView(repro.data(), repro.size()), keys, 8);
  for (int i = 0; i < keyCount; ++i) {
    std::printf("  14 键解出 key[%d] len=%d\n", i, static_cast<int>(keys[i].letters.size()));
    // 修复后解码串长度必须落在 kMaxLetterLen 契约内。
    NA_CHECK(keys[i].letters.size() <= static_cast<std::size_t>(kMaxLetterLen));
  }
  const CandidateList list = query.Query(noadime::StringView(repro.data(), repro.size()));
  std::printf("  Query(14 键) count=%d（能打印到这一行即未崩）\n", list.count);
  NA_CHECK(list.count >= 0);
  NA_CHECK(list.count <= kMaxCandidates);
  std::fflush(stdout);
}

NA_TEST_CASE(qa_regression_key_length_sweep_never_crashes) {
  if (!EngineReady()) {
    NA_SKIP("engine unavailable");
  }
  QueryService query(EngineHost::Instance());

  // 键数扫描：2 → 40 键（覆盖 32 的契约边界两侧）。任何一档都不得崩；
  // 超过 kMaxCodeLen 的编码必须被查询层早返回拒绝（纵深防御），不得截断后按前缀出候选。
  int crashes = 0;
  for (int keyLen = 2; keyLen <= 40; keyLen += 2) {
    std::string code;
    code.reserve(static_cast<std::size_t>(keyLen));
    while (static_cast<int>(code.size()) < keyLen) {
      code += "vh";
    }
    const CandidateList list = query.Query(noadime::StringView(code.data(), code.size()));
    const bool overLimit = keyLen > kMaxCodeLen;
    if (overLimit) {
      if (list.count != 0) {
        std::printf("  !! %d 键（超限）仍出 %d 条候选\n", keyLen, list.count);
        ++crashes;
      }
      NA_CHECK_EQ(list.count, 0);
    } else {
      NA_CHECK(list.count >= 0);
      NA_CHECK(list.count <= kMaxCandidates);
    }
  }
  NA_CHECK_EQ(crashes, 0);
  std::printf("  键数扫描 2..40 完成：无中止、超限档均返回 0\n");
  std::fflush(stdout);
}

NA_TEST_CASE(qa_d12_semicolon_zero_candidate_recovers_with_one_backspace) {
  if (!EngineReady() || !noadime::test::SchemeReady()) {
    NA_SKIP("engine or scheme unavailable");
  }
  QueryService query(EngineHost::Instance());
  const SchemeTables& scheme = noadime::test::Scheme();

  // D12 / PRD v1.3 P0-31 第 ⑨ 条：`;` 进编码后候选为 0 时，必须满足
  //   (1) 编码在候选区**可见**（未被静默吞掉、未被清空）
  //   (2) **一次** Backspace 即恢复候选
  // 数据层可判定的部分全部断言如下；「可见」的渲染半边属 TSF 宿主层，见文件末说明。
  const CandidateList before = query.Query("min");
  NA_CHECK(before.count > 0);

  // (1) `;` 必须走 AppendCode（编码保留），不能走 PunctConvertClearFirst（编码被清空）。
  noadime::tsf::KeyState state;
  state.chineseMode = true;
  state.composing = true;
  state.codeLen = 3;
  state.lastKey = 'n';  // `min` 末位
  state.candidateCount = before.count;
  state.scheme = &scheme;
  noadime::tsf::KeyInput input;
  input.vk = VK_OEM_1;  // `;`
  input.shift = false;
  const KeyAction action = KeyHandler::Decide(input, state);
  NA_CHECK(action == KeyAction::AppendCode);

  // `;` 进编码后整串零候选（全拼路因含 `;` 作废，双拼路解成另一个词 `miming`）。
  const CandidateList zero = query.Query("min;");
  NA_CHECK_EQ(zero.count, 0);

  // (2) 一次 Backspace：编码回到 `min`，候选必须**完全恢复**（不是"部分恢复"）。
  const std::string afterOneBackspace = "min";
  const CandidateList recovered = query.Query(afterOneBackspace);
  NA_CHECK_EQ(recovered.count, before.count);
  NA_CHECK(recovered.count > 0);
  if (recovered.count > 0 && before.count > 0) {
    NA_CHECK_EQ(std::string(recovered.items[0].text, recovered.items[0].textLen),
                std::string(before.items[0].text, before.items[0].textLen));
  }
  std::printf("  D12: Query(\"min\")=%d -> Query(\"min;\")=%d -> 一次退格 Query(\"min\")=%d\n",
              before.count, zero.count, recovered.count);
  std::fflush(stdout);
}

// 未覆盖（诚实标注，不假装已验）：
//   P0-31 ⑨ 的「编码在候选区**可见**」需要 TSF 宿主（CompositionSession::Refresh →
//   CandidateWindow::Show + 编码区绘制），本测试目标只链接 core/common，不链接 TSF DLL，
//   因此无法在此断言。该项列入 docs/qa-report-phase1.md §7 第 5 条，由阶段二手测确认。

// ---------------------------------------------------------------------------
// 七、数字选词：**判定层**必须与页/槽换算一致（Round 2-B，严重 #2 的决策层回归）
//
// 旧 `Decide` 只看 `slot < state.candidateCount`。候选 ≥10 时该条件在第 2 页起**恒成立**，
// 于是越界数字被**吞掉却不做任何事**（既不上屏也不放行宿主），违反 P0-31「不吞键」。
// 现在判定层也走 `PageSlotToIndex`，与 `TextService::CommitDigit` 共用同一个纯函数，
// 两处结论不可能分叉。
//
// 本用例覆盖**判定层**（`Decide` 返回 CommitDigit 还是 Pass）；
// `CommitDigit` 的落点由 `tests/test_qa_pagemath.cpp` 的纯函数契约覆盖，
// 真实宿主下的端到端落点仍列入阶段二手测（§7 第 7 条）。
// ---------------------------------------------------------------------------
NA_TEST_CASE(qa_keysink_digit_page_slot_contract) {
  auto makeState = [](int page, int candidateCount) {
    noadime::tsf::KeyState state;
    state.chineseMode = true;
    state.composing = true;
    state.codeLen = 2;
    state.lastKey = 'i';
    state.page = page;
    state.candidateCount = candidateCount;
    state.scheme = nullptr;  // 数字分支与 scheme 无关
    return state;
  };

  // (1) 关键点逐条断言（每条都写明"为什么"，红的时候不用再翻代码）
  struct DigitCase {
    int page;
    int count;
    char digit;
    bool expectCommit;
    const char* why;
  };
  const DigitCase spots[] = {
      {0, 45, '1', true, "首页第 1 项"},
      {0, 45, '9', true, "首页第 9 项"},
      {1, 45, '5', true, "第 2 页按 5 —— 旧实现会吞键且不做事"},
      {1, 45, '9', true, "第 2 页第 9 项（全局索引 17）"},
      {4, 41, '1', true, "末页第 1 项"},
      {4, 41, '5', true, "末页第 5 项（恰好最后一条，全局 40）"},
      {4, 41, '6', false, "末页只有 5 条，按 6 必须放行不吞键"},
      {4, 41, '9', false, "末页越界"},
      {1, 12, '4', false, "第 2 页只有 3 条，按 4 必须放行"},
      {5, 45, '1', false, "只有 5 页（0..4），第 6 页不存在"},
      {0, 0, '5', false, "无候选时数字键必须放行"},
  };
  int mismatches = 0;
  for (const DigitCase& c : spots) {
    noadime::tsf::KeyInput input;
    input.vk = static_cast<u32>(c.digit);
    const KeyAction action = KeyHandler::Decide(input, makeState(c.page, c.count));
    const bool committed = (action == KeyAction::CommitDigit);
    if (committed != c.expectCommit) {
      std::printf("  !! page=%d count=%d digit='%c' -> %s（期望 %s）：%s\n", c.page, c.count,
                  c.digit, committed ? "CommitDigit" : "非 CommitDigit",
                  c.expectCommit ? "CommitDigit" : "放行", c.why);
      ++mismatches;
    }
    NA_CHECK_EQ(committed, c.expectCommit);
  }

  // (2) 全量扫描 + 两条不变量
  //   ① 判定为 CommitDigit ⇒ 落点必须真实存在（不误提交）
  //   ② 落点不存在 ⇒ 判定必须**恰好是 Pass**（不能是 Cancel/CommitSpace 之类"别的吞键"）
  //      ②比"非 CommitDigit"更强：`*pfEaten` 只在 `action == Pass` 时保持 FALSE，
  //      任何其他 action 都会被 OnTestKeyDown 置 TRUE → 键被吃。
  int swallowed = 0;
  int wrongAction = 0;
  for (int count = 0; count <= 45; ++count) {
    for (int page = 0; page <= 5; ++page) {
      for (char digit = '0'; digit <= '9'; ++digit) {
        noadime::tsf::KeyInput input;
        input.vk = static_cast<u32>(digit);
        const KeyAction action = KeyHandler::Decide(input, makeState(page, count));
        const int slot = static_cast<int>(digit - '1');
        const bool slotValid = digit >= '1' && digit <= '9' && slot >= 0 && slot < kPageSize;
        const bool indexValid = slotValid && page * kPageSize + slot < count;
        if (indexValid) {
          // 有落点：必须提交（数字键在候选区内不得被放行成普通字符）
          if (action != KeyAction::CommitDigit) {
            std::printf("  !! page=%d count=%d digit='%c' 有落点却未提交\n", page, count, digit);
            ++wrongAction;
          }
          NA_CHECK(action == KeyAction::CommitDigit);
        } else {
          // 无落点：必须恰好 Pass，键要漏给宿主（P0-31 不吞键）
          if (action != KeyAction::Pass) {
            std::printf("  !! page=%d count=%d digit='%c' 无落点但 action != Pass（会吞键）\n", page,
                        count, digit);
            ++swallowed;
          }
          NA_CHECK(action == KeyAction::Pass);
        }
      }
    }
  }
  // `0` 永远不是选词键（数字键只有 1..9）。
  noadime::tsf::KeyInput zeroKey;
  zeroKey.vk = static_cast<u32>('0');
  NA_CHECK(KeyHandler::Decide(zeroKey, makeState(0, 45)) == KeyAction::Pass);

  std::printf("  spot 表 %zu 行错配 %d；45x6x10 全量扫描：吞键 %d、有落点未提交 %d\n",
              sizeof(spots) / sizeof(spots[0]), mismatches, swallowed, wrongAction);
  std::fflush(stdout);
  NA_CHECK_EQ(mismatches, 0);
  NA_CHECK_EQ(swallowed, 0);
  NA_CHECK_EQ(wrongAction, 0);
}
