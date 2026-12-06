// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 按键决策纯函数（2.4 全表 + A6 五分支）。
//
// 这份用例是 A6 的唯一可判定证据，**必须**覆盖：
//   ① 中文态 + 空编码 + `;`                 → PunctConvert
//   ② 中文态 + 其余 + 有候选 + `;`          → PunctConvertCommitFirst
//   ③ 中文态 + 其余 + 无候选 + `;`          → PunctConvertClearFirst
//   ④ 中文态 + 奇数长度 + 合法音节 + `;`    → AppendCode（`m;`→ming）
//   ⑤ 英文态 + `;`                          → Pass
// 反例 `v;`（zh + ing 无此音节）必须落 ③ 而不是 ④。

#include <windows.h>

#include <string>

#include "TestEnv.h"
#include "TestFramework.h"
#include "core/pinyin/SchemeTables.h"
#include "tsf/KeyHandler.h"

using noadime::tsf::KeyAction;
using noadime::tsf::KeyHandler;
using noadime::tsf::KeyInput;
using noadime::tsf::KeyState;

namespace {

KeyInput LetterInput(char letter, bool shift = false) {
  KeyInput input;
  input.vk = static_cast<noadime::u32>(letter - 'a' + 'A');
  input.shift = shift;
  return input;
}

KeyInput SemicolonInput() {
  KeyInput input;
  input.vk = VK_OEM_1;
  return input;
}

KeyState ChineseState(int codeLen, char lastKey, int candidateCount, int page = 0) {
  KeyState state;
  state.chineseMode = true;
  state.composing = codeLen > 0;
  state.codeLen = codeLen;
  state.lastKey = lastKey;
  state.candidateCount = candidateCount;
  state.page = page;
  state.scheme = noadime::test::SchemeReady() ? &noadime::test::Scheme() : nullptr;
  return state;
}

}  // namespace

// ── A6 五个分支 ─────────────────────────────────────────────────────────────

NA_TEST_CASE(keysink_semicolon_branch1_enters_code) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  // `m` + `;`：奇数长度 + (m,;) = ming 合法 → 进编码（≥3 组向量）。
  const KeyState m = ChineseState(1, 'm', 0);
  NA_CHECK(KeyHandler::DecideSemicolon(m) == KeyAction::AppendCode);
  const KeyState n = ChineseState(1, 'n', 0);
  NA_CHECK(KeyHandler::DecideSemicolon(n) == KeyAction::AppendCode);
  const KeyState j = ChineseState(1, 'j', 0);
  NA_CHECK(KeyHandler::DecideSemicolon(j) == KeyAction::AppendCode);
  // 多音节末位同样成立：`nih` + `;`（h 可接 ; 成 hing? 否）→ 用 `ni` + `m`
  const KeyState threeLetters = ChineseState(3, 'm', 0);
  NA_CHECK(KeyHandler::DecideSemicolon(threeLetters) == KeyAction::AppendCode);

  // Decide 应把 VK_OEM_1 分派到同一结论（不是另写一套）。
  NA_CHECK(KeyHandler::Decide(SemicolonInput(), m) == KeyAction::AppendCode);
}

NA_TEST_CASE(keysink_semicolon_branch2_commit_first) {
  // `nihao`（5 位，奇数）+ `;`：lastKey='o'，拼不出 oing → 标点；
  // 有候选 → 先提交高亮，再上屏 `；`。
  const KeyState state = ChineseState(5, 'o', 3);
  NA_CHECK(KeyHandler::DecideSemicolon(state) == KeyAction::PunctConvertCommitFirst);
  NA_CHECK(KeyHandler::Decide(SemicolonInput(), state) == KeyAction::PunctConvertCommitFirst);

  // 偶数长度（不进编码）且第 1 组的情况：`ni`（2 位）+ `;` 也是分支 2。
  const KeyState even = ChineseState(2, 'i', 2);
  NA_CHECK(KeyHandler::DecideSemicolon(even) == KeyAction::PunctConvertCommitFirst);
}

NA_TEST_CASE(keysink_semicolon_branch3_clear_first) {
  if (!noadime::test::SchemeReady()) {
    NA_SKIP("scheme.bin unavailable");
  }
  // `v`（1 位，奇数）但 (v,;) 拼不出合法音节 → 必须走标点分支；
  // 若此刻没有候选可提交，就**先清空编码**再上屏 `；`（不得留下混合态）。
  const KeyState v = ChineseState(1, 'v', 0);
  NA_CHECK(KeyHandler::DecideSemicolon(v) == KeyAction::PunctConvertClearFirst);
  NA_CHECK(KeyHandler::Decide(SemicolonInput(), v) == KeyAction::PunctConvertClearFirst);

  // 偶数长度 + 0 候选，同样清空后再上屏。
  const KeyState even = ChineseState(4, 'o', 0);
  NA_CHECK(KeyHandler::DecideSemicolon(even) == KeyAction::PunctConvertClearFirst);
}

NA_TEST_CASE(keysink_semicolon_branch4_empty_code) {
  const KeyState empty = ChineseState(0, '\0', 0);
  NA_CHECK(KeyHandler::DecideSemicolon(empty) == KeyAction::PunctConvert);
  NA_CHECK(KeyHandler::Decide(SemicolonInput(), empty) == KeyAction::PunctConvert);
}

NA_TEST_CASE(keysink_semicolon_branch5_english_passthrough) {
  KeyState english;
  english.chineseMode = false;
  english.codeLen = 1;
  english.lastKey = 'm';
  english.scheme = noadime::test::SchemeReady() ? &noadime::test::Scheme() : nullptr;
  NA_CHECK(KeyHandler::Decide(SemicolonInput(), english) == KeyAction::Pass);
  // 英文态 Shift+`;`（分号变冒号）也必须直通。
  KeyInput shifted = SemicolonInput();
  shifted.shift = true;
  NA_CHECK(KeyHandler::Decide(shifted, english) == KeyAction::Pass);
}

// ── 2.4 全表的其余部分 ──────────────────────────────────────────────────────

NA_TEST_CASE(keysink_letters_and_shift_letters) {
  const KeyState chinese = ChineseState(3, 'i', 2);
  NA_CHECK(KeyHandler::Decide(LetterInput('n'), chinese) == KeyAction::AppendCode);
  // Shift + 字母：放行（TestKeyDown=FALSE），由 TextService 先提交残留编码。
  NA_CHECK(KeyHandler::Decide(LetterInput('n', true), chinese) == KeyAction::Pass);
  // 英文态字母直通。
  KeyState english;
  english.chineseMode = false;
  NA_CHECK(KeyHandler::Decide(LetterInput('a'), english) == KeyAction::Pass);
}

NA_TEST_CASE(keysink_digits_only_when_index_exists) {
  const KeyState hasCandidates = ChineseState(2, 'i', 3);
  KeyInput digit;
  digit.vk = '1';
  NA_CHECK(KeyHandler::Decide(digit, hasCandidates) == KeyAction::CommitDigit);
  digit.vk = '3';
  NA_CHECK(KeyHandler::Decide(digit, hasCandidates) == KeyAction::CommitDigit);
  // 序号越界 → 放行（P0-31：不吞键）。
  digit.vk = '4';
  NA_CHECK(KeyHandler::Decide(digit, hasCandidates) == KeyAction::Pass);
  // `0` 无对应序号 → 放行。
  digit.vk = '0';
  NA_CHECK(KeyHandler::Decide(digit, hasCandidates) == KeyAction::Pass);
  // 无候选 → 放行。
  const KeyState empty = ChineseState(0, '\0', 0);
  digit.vk = '1';
  NA_CHECK(KeyHandler::Decide(digit, empty) == KeyAction::Pass);
}

// 数字选词的**判定层**契约：按 (页号, 页内槽位, 候选总数) 判定，不能只看槽位。
//
// 为什么这层比执行层重要：`OnTestKeyDown` 只在非 Pass 时置 `*pfEaten = TRUE`。
// 所以"返回 Pass" = 框架**不把按键路由给输入法** = 宿主自己打字符（记事本里按 `6` 出 `6`）。
// 若只修 `CommitDigit` 而不修这里，越界数字仍会被判成 CommitDigit、键先被吞掉，
// 执行层再返回 false 也补不回来——"不吞键"必须在判定层就成立。
NA_TEST_CASE(keysink_digits_are_page_aware) {
  KeyInput digit;
  digit.vk = '5';

  // 45 条 = 5 页（0..4）。第 2 页（page=1）按 5 → 绝对索引 13，存在 → 吞。
  // 旧判定只看 `slot < candidateCount`（4 < 45 恒真），第 2 页起任何数字都吞。
  const KeyState secondPage = ChineseState(3, 'i', 45, /*page=*/1);
  NA_CHECK(KeyHandler::Decide(digit, secondPage) == KeyAction::CommitDigit);

  // 末页（page=4，count=41）只有 36..40 五条：按 1..5 有效，按 6..9 必须放行。
  const KeyState shortLast = ChineseState(3, 'i', 41, /*page=*/4);
  digit.vk = '5';
  NA_CHECK(KeyHandler::Decide(digit, shortLast) == KeyAction::CommitDigit);
  for (noadime::u32 vk = '6'; vk <= '9'; ++vk) {
    digit.vk = vk;
    NA_CHECK(KeyHandler::Decide(digit, shortLast) == KeyAction::Pass);
  }

  // 第 2 页（page=1）只有 3 条（count=12 → 索引 9..11）：按 1..3 有效，按 4..9 必须放行。
  const KeyState shortSecond = ChineseState(3, 'i', 12, /*page=*/1);
  digit.vk = '3';
  NA_CHECK(KeyHandler::Decide(digit, shortSecond) == KeyAction::CommitDigit);
  for (noadime::u32 vk = '4'; vk <= '9'; ++vk) {
    digit.vk = vk;
    NA_CHECK(KeyHandler::Decide(digit, shortSecond) == KeyAction::Pass);
  }

  // 根本不存在的页（page=2，count=12）：1..9 一个都不许吞。
  const KeyState beyondLastPage = ChineseState(3, 'i', 12, /*page=*/2);
  for (noadime::u32 vk = '1'; vk <= '9'; ++vk) {
    digit.vk = vk;
    NA_CHECK(KeyHandler::Decide(digit, beyondLastPage) == KeyAction::Pass);
  }

  // 首页仍按槽位直取（回归：别把 page 判定写成"非首页一律放行"）。
  const KeyState firstPage = ChineseState(3, 'i', 45, /*page=*/0);
  digit.vk = '9';
  NA_CHECK(KeyHandler::Decide(digit, firstPage) == KeyAction::CommitDigit);
  const KeyState oneCandidate = ChineseState(3, 'i', 1, /*page=*/0);
  digit.vk = '1';
  NA_CHECK(KeyHandler::Decide(digit, oneCandidate) == KeyAction::CommitDigit);
  digit.vk = '2';
  NA_CHECK(KeyHandler::Decide(digit, oneCandidate) == KeyAction::Pass);
}

NA_TEST_CASE(keysink_backspace_space_enter_escape) {
  const KeyState composing = ChineseState(3, 'o', 2);
  const KeyState idle = ChineseState(0, '\0', 0);

  KeyInput key;
  key.vk = VK_BACK;
  NA_CHECK(KeyHandler::Decide(key, composing) == KeyAction::Backspace);
  NA_CHECK(KeyHandler::Decide(key, idle) == KeyAction::Pass);

  key.vk = VK_SPACE;
  NA_CHECK(KeyHandler::Decide(key, composing) == KeyAction::CommitSpace);
  NA_CHECK(KeyHandler::Decide(key, idle) == KeyAction::Pass);

  // 有编码但没有任何候选：空格上屏原始编码，不把空格交给宿主。
  const KeyState composingNoCandidates = ChineseState(4, 'g', 0);
  NA_CHECK(KeyHandler::Decide(key, composingNoCandidates) == KeyAction::CommitRawCode);

  key.vk = VK_RETURN;
  NA_CHECK(KeyHandler::Decide(key, composing) == KeyAction::CommitEnter);
  NA_CHECK(KeyHandler::Decide(key, idle) == KeyAction::Pass);

  key.vk = VK_ESCAPE;
  NA_CHECK(KeyHandler::Decide(key, composing) == KeyAction::Cancel);
  NA_CHECK(KeyHandler::Decide(key, idle) == KeyAction::Pass);
}

NA_TEST_CASE(keysink_paging_and_highlight) {
  const KeyState composing = ChineseState(3, 'o', 9);
  KeyInput key;
  key.vk = VK_PRIOR;
  NA_CHECK(KeyHandler::Decide(key, composing) == KeyAction::PagePrev);
  key.vk = VK_NEXT;
  NA_CHECK(KeyHandler::Decide(key, composing) == KeyAction::PageNext);
  key.vk = VK_LEFT;
  NA_CHECK(KeyHandler::Decide(key, composing) == KeyAction::HighlightLeft);
  key.vk = VK_RIGHT;
  NA_CHECK(KeyHandler::Decide(key, composing) == KeyAction::HighlightRight);

  const KeyState idle = ChineseState(0, '\0', 0);
  key.vk = VK_NEXT;
  NA_CHECK(KeyHandler::Decide(key, idle) == KeyAction::Pass);
}

NA_TEST_CASE(keysink_shift_is_observe_only) {
  const KeyState composing = ChineseState(2, 'i', 2);
  KeyInput shiftDown;
  shiftDown.vk = VK_SHIFT;
  NA_CHECK(KeyHandler::Decide(shiftDown, composing) == KeyAction::ObserveShiftDown);

  KeyInput shiftUp;
  shiftUp.vk = VK_SHIFT;
  shiftUp.keyUp = true;
  NA_CHECK(KeyHandler::Decide(shiftUp, composing) == KeyAction::ObserveShiftUp);
}

NA_TEST_CASE(keysink_modifier_guard_passes_everything) {
  const KeyState composing = ChineseState(3, 'o', 5);
  KeyInput ctrlA = LetterInput('a');
  ctrlA.ctrl = true;
  NA_CHECK(KeyHandler::Decide(ctrlA, composing) == KeyAction::Pass);

  KeyInput altTab;
  altTab.vk = VK_TAB;
  altTab.alt = true;
  NA_CHECK(KeyHandler::Decide(altTab, composing) == KeyAction::Pass);

  KeyInput winSpace;
  winSpace.vk = VK_SPACE;
  winSpace.win = true;
  NA_CHECK(KeyHandler::Decide(winSpace, composing) == KeyAction::Pass);
}

NA_TEST_CASE(keysink_punctuation_uses_three_way_split) {
  const KeyState composing = ChineseState(5, 'o', 3);
  KeyInput comma;
  comma.vk = VK_OEM_COMMA;
  NA_CHECK(KeyHandler::Decide(comma, composing) == KeyAction::PunctConvertCommitFirst);

  const KeyState noCandidates = ChineseState(5, 'o', 0);
  NA_CHECK(KeyHandler::Decide(comma, noCandidates) == KeyAction::PunctConvertClearFirst);

  const KeyState idle = ChineseState(0, '\0', 0);
  NA_CHECK(KeyHandler::Decide(comma, idle) == KeyAction::PunctConvert);

  // 英文态标点直通。
  KeyState english;
  english.chineseMode = false;
  NA_CHECK(KeyHandler::Decide(comma, english) == KeyAction::Pass);
}

NA_TEST_CASE(keysink_map_punct_q1_table) {
  NA_CHECK_EQ(KeyHandler::MapPunct(L','), L'，');
  NA_CHECK_EQ(KeyHandler::MapPunct(L'.'), L'。');
  NA_CHECK_EQ(KeyHandler::MapPunct(L'?'), L'？');
  NA_CHECK_EQ(KeyHandler::MapPunct(L'!'), L'！');
  NA_CHECK_EQ(KeyHandler::MapPunct(L':'), L'：');
  NA_CHECK_EQ(KeyHandler::MapPunct(L';'), L'；');
  NA_CHECK_EQ(KeyHandler::MapPunct(L'['), L'「');
  NA_CHECK_EQ(KeyHandler::MapPunct(L']'), L'」');
  NA_CHECK_EQ(KeyHandler::MapPunct(L'('), L'（');
  NA_CHECK_EQ(KeyHandler::MapPunct(L')'), L'）');
  NA_CHECK_EQ(KeyHandler::MapPunct(L'<'), L'《');
  NA_CHECK_EQ(KeyHandler::MapPunct(L'>'), L'》');
}
