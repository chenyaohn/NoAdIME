// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// QA Round 2-B 预置用例：页/槽 → 全局候选索引的**纯函数契约**。
//
// ─────────────────────────────────────────────────────────────────────────
// 【状态：已接入构建（Round 2-B）】
// `src/tsf/PageMath.h` 已落地，本文件已在 tests/CMakeLists.txt 的
// add_executable(noadime-tests ...) 中登记。运行方式：
//     build\x64\Debug\noadime-tests-x64.exe  qa_pagemath_
//
// 历史：PageMath.h 落地前本文件**故意不接入**构建 —— 编不过的用例既不能证明
// 缺陷存在、也不能证明缺陷被修好，只会污染整套回归。
// ─────────────────────────────────────────────────────────────────────────
//
// 为什么必须是纯函数，而不是"构造 ≥2 页候选再按键"（三条硬约束，均已核实）：
//   1) `CompositionSession::Refresh` 开头是 `if (m_context == nullptr) return;`
//      （CompositionSession.cpp:105-107），且 `m_candidates` 没有公开写入接口
//      → 没有真实 `ITfContext` 就永远是空候选表，构造不出"≥2 页"。
//   2) `CommitDigit` 在 `TextService`（TextService.cpp:348-357），需要
//      `ITfThreadMgr` / `ITfContext` / 候选窗。
//   3) 把 `CompositionSession + ContextEdit + CandidateWindow` 编进测试目标会引入
//      `msctf` / `gdiplus` / `dwmapi`，等于在测试 exe 里再造一份 TSF 模块，破坏"唯一实现"。
//
// 为什么**不**采用两种"也能造出红"的写法（它们是假测试）：
//   a) 在测试里抄一遍 `next = h + (target - h)` + `if (next < pageFirst) next = pageFirst`
//      再断言 —— 测的是抄件，产品改了它也不会变绿。
//   b) 直接断言 `MoveHighlight` 的页内夹取行为 —— 没有候选表调不动；且夹取对左右方向键
//      可能是**有意**的，钉错了会把正确行为写成缺陷，比不测更坏。
//
// 缺陷正文见 docs/qa-report-round2.md §5；可测落点的论证见 docs/qa-report-round2a.md §6。

#include <cstdio>

#include "TestFramework.h"
#include "common/Constants.h"
#include "tsf/PageMath.h"

namespace {

/// 一行用例数据。`why` 只在失败时打印，用来解释"这一行为什么是这个期望值"。
struct SlotCase {
  int page;
  int slot;
  int count;
  int expected;
  const char* why;
};

}  // namespace

// ---------------------------------------------------------------------------
// 一、主用例表（11 行，主理人 2026-11-27 逐行确认）
//
// 契约：页内序号（0 基）→ 全局候选索引；越界返回 -1。
// **-1 的语义是"本页没有这个序号"，调用方必须放行不吞键**（PRD v1.3 P0-31「不吞键」）。
// kPageSize = 9，数字键 1..9 对应 slot 0..8。
// ---------------------------------------------------------------------------
NA_TEST_CASE(qa_pagemath_page_slot_to_index) {
  const SlotCase cases[] = {
      {0, 0, 45, 0, "首页首项"},
      {0, 4, 45, 4, "首页按 5"},
      {0, 8, 45, 8, "首页末项"},
      {1, 0, 45, 9, "第 2 页首项"},
      {1, 4, 45, 13, "第 2 页按 5 —— 当前实现必然错成 9（pageFirst），这就是假修的证据"},
      {2, 8, 45, 26, "第 3 页末项"},
      {4, 0, 41, 36, "末页首项"},
      {4, 4, 41, 40, "末页第 5 项（恰好是最后一条）"},
      {4, 5, 41, -1, "末页不足 9 条 → 放行不吞键"},
      {1, 8, 12, -1, "第 2 页只有 3 条 → 放行不吞键"},
      {0, 9, 45, -1, "slot 超出 kPageSize（数字键只有 1..9，无 `0` 选词）"},
  };
  int mismatches = 0;
  for (const SlotCase& c : cases) {
    const int actual = noadime::tsf::PageSlotToIndex(c.page, c.slot, c.count);
    if (actual != c.expected) {
      std::printf("  !! page=%d slot=%d count=%d -> %d（期望 %d）：%s\n", c.page, c.slot, c.count,
                  actual, c.expected, c.why);
      ++mismatches;
    }
    NA_CHECK_EQ(actual, c.expected);
  }
  std::printf("  slot 表 %zu 行，错配 %d 行\n", sizeof(cases) / sizeof(cases[0]), mismatches);
  std::fflush(stdout);
  NA_CHECK_EQ(mismatches, 0);
}

// ---------------------------------------------------------------------------
// 二、退化输入：纯函数不得有任何依赖调用方"保证输入合法"的隐含前条件
// ---------------------------------------------------------------------------
NA_TEST_CASE(qa_pagemath_degenerate_inputs_are_safe) {
  NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(-1, 0, 45), -1);   // 负页
  NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(0, -1, 45), -1);   // 负槽
  NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(0, 0, 0), -1);     // 无候选
  NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(0, 0, -3), -1);    // 负数量（防御）
  NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(5, 0, 45), -1);    // 45 条 = 5 页（0..4），第 6 页不存在

  // 合法边界必须正常（不要因为防御把正常值也挡了）
  NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(0, 0, 1), 0);   // 只有 1 条
  NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(0, 8, 9), 8);   // 恰好一页满
  NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(1, 0, 10), 9);  // 第 2 页只有 1 条

  // kPageSize 必须与选词数字键数（1..9）对齐；若有人把它改成 10，
  // 会出现"按 0 选词"或"第 10 个候选无法用数字键选中"的歧义，这里先卡住。
  NA_CHECK_EQ(noadime::kPageSize, 9);
}

// ---------------------------------------------------------------------------
// 三、与页数公式交叉校验（1..kMaxCandidates 全量，不只抽查几个值）
//
// 末页必须可达，且"末页的下一页"必须全部返回 -1 —— 这两条一起把
// "夹取/溢出一格"这类差一错误钉死。
// ---------------------------------------------------------------------------
NA_TEST_CASE(qa_pagemath_agrees_with_page_count_formula) {
  int bad = 0;
  for (int count = 1; count <= noadime::kMaxCandidates; ++count) {
    const int pages = (count + noadime::kPageSize - 1) / noadime::kPageSize;
    const int lastPage = pages - 1;
    const int lastFirst = lastPage * noadime::kPageSize;

    // 末页首项必须可达且等于 lastPage * kPageSize
    if (noadime::tsf::PageSlotToIndex(lastPage, 0, count) != lastFirst) {
      std::printf("  !! count=%d lastPage=%d 首项错\n", count, lastPage);
      ++bad;
    }
    NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(lastPage, 0, count), lastFirst);

    // 末页最后一项必须落在 count-1 上
    const int lastSlot = (count - 1) - lastFirst;
    if (noadime::tsf::PageSlotToIndex(lastPage, lastSlot, count) != count - 1) {
      std::printf("  !! count=%d lastPage=%d lastSlot=%d 末项错\n", count, lastPage, lastSlot);
      ++bad;
    }
    NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(lastPage, lastSlot, count), count - 1);

    // 末页之后一律不存在
    NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(pages, 0, count), -1);

    // 末页里超出实际条目的槽位一律 -1（放行不吞键）
    if (lastSlot + 1 < noadime::kPageSize) {
      NA_CHECK_EQ(noadime::tsf::PageSlotToIndex(lastPage, lastSlot + 1, count), -1);
    }
  }
  std::printf("  count 1..%d 全量交叉校验，异常 %d 处\n", noadime::kMaxCandidates, bad);
  std::fflush(stdout);
  NA_CHECK_EQ(bad, 0);
}
