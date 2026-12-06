// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tsf/KeyHandler.h"

#include <windows.h>

#include "common/Constants.h"
#include "tsf/PageMath.h"

namespace noadime {
namespace tsf {
namespace {

/// 判断 ASCII 字符是否属于 Q-1 的常用标点集（不含空格与字母数字）。
///
/// 集合固定：`，。？！：；、"'「」『』（）《》〈〉…—·～` 的 ASCII 前身。
bool IsPunctAscii(char c) noexcept {
  switch (c) {
    case ',':
    case '.':
    case '?':
    case '!':
    case ':':
    case ';':
    case '\'':
    case '"':
    case '[':
    case ']':
    case '(':
    case ')':
    case '<':
    case '>':
    case '-':
    case '_':
    case '\\':
    case '/':
    case '`':
    case '~':
    case '{':
    case '}':
    case '+':
    case '=':
    case '*':
    case '&':
    case '%':
    case '$':
    case '#':
    case '@':
    case '^':
    case '|':
      return true;
    default:
      return false;
  }
}

/// 美式键盘的 Shift 对应字符（仅覆盖标点，用于把 `Shift+;` 映射成 `:`）。
///
/// 只做标点映射：`Shift` + 字母由 `Decide` 提前放行，`Shift` + 数字亦放行，
/// 因此这里不需要数字行（`!@#$%^&*()`）的映射。
char ShiftPunct(char c) noexcept {
  switch (c) {
    case ';':
      return ':';
    case '\'':
      return '"';
    case ',':
      return '<';
    case '.':
      return '>';
    case '/':
      return '?';
    case '-':
      return '_';
    case '=':
      return '+';
    case '[':
      return '{';
    case ']':
      return '}';
    case '\\':
      return '|';
    case '`':
      return '~';
    default:
      return c;
  }
}

/// 非 Shift 时的标点键：走 `MapVirtualKeyW`（跟随当前键盘布局），
/// 但把 OEM 键的映射结果限定在 ASCII 可打印范围内，避免布局差异导致误判。
bool VkToPunctAscii(u32 vk, bool shift, wchar_t* out) noexcept {
  if (out == nullptr) {
    return false;
  }
  const UINT mapped = ::MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR);
  if ((mapped & 0x80000000u) != 0) {
    return false;  // 死键（组合键），不参与标点全角化
  }
  const wchar_t ch = static_cast<wchar_t>(mapped & 0xFFFFu);
  if (ch < 0x20 || ch > 0x7E) {
    return false;
  }
  const char narrow = static_cast<char>(ch);
  if (!IsPunctAscii(narrow)) {
    return false;
  }
  *out = static_cast<wchar_t>(shift ? ShiftPunct(narrow) : narrow);
  return true;
}

}  // namespace

bool KeyHandler::TryPunctAscii(const KeyInput& input, wchar_t* ascii) noexcept {
  if (ascii == nullptr) {
    return false;
  }
  // 字母/数字/空格/功能键不是标点。
  if ((input.vk >= 'A' && input.vk <= 'Z') || (input.vk >= '0' && input.vk <= '9')) {
    return false;
  }
  return VkToPunctAscii(input.vk, input.shift, ascii);
}

wchar_t KeyHandler::MapPunct(wchar_t ascii) noexcept {
  switch (ascii) {
    case L',':
      return L'，';
    case L'.':
      return L'。';
    case L'?':
      return L'？';
    case L'!':
      return L'！';
    case L':':
      return L'：';
    case L';':
      return L'；';
    case L'\'':
      return L'’';
    case L'"':
      return L'”';
    case L'(':
      return L'（';
    case L')':
      return L'）';
    case L'[':
      return L'「';
    case L']':
      return L'」';
    case L'{':
      return L'『';
    case L'}':
      return L'』';
    case L'<':
      return L'《';
    case L'>':
      return L'》';
    case L'-':
      return L'－';
    case L'_':
      return L'—';
    case L'\\':
      return L'、';
    case L'/':
      return L'·';
    case L'`':
      return L'～';
    case L'~':
      return L'～';
    case L'+':
      return L'＋';
    case L'=':
      return L'＝';
    case L'*':
      return L'＊';
    case L'&':
      return L'＆';
    case L'%':
      return L'％';
    case L'$':
      return L'￥';
    case L'#':
      return L'＃';
    case L'@':
      return L'＠';
    case L'^':
      return L'＾';
    case L'|':
      return L'｜';
    default:
      return ascii;
  }
}

KeyAction KeyHandler::DecideSemicolon(const KeyState& state) noexcept {
  // ── 分支 1（A6）：编码长度为奇数 且 `(末位键, ';')` 构成合法音节 → 进编码。
  //    判定只用 `ShuangpinFinalOk`（一次矩阵下标）：不拼串、不分配。
  if (state.shuangpinEnabled && state.codeLen > 0 && (state.codeLen % 2) == 1 &&
      state.scheme != nullptr &&
      state.scheme->ShuangpinFinalOk(state.lastKey)) {
    return KeyAction::AppendCode;
  }
  if (!state.chinesePunctuation) {
    return KeyAction::Pass;
  }

  // ── 分支 4：中文态 + 编码为空 → 直接上屏 `；`，不建 composition。
  if (state.codeLen <= 0) {
    return KeyAction::PunctConvert;
  }

  // ── 分支 2 / 3：编码非空但分号不进编码 → 必须先清空编码再上屏 `；`。
  //    有候选：提交高亮（提交本身即清空编码）；无候选：直接清空。
  if (state.candidateCount > 0) {
    return KeyAction::PunctConvertCommitFirst;
  }
  return KeyAction::PunctConvertClearFirst;
}

KeyAction KeyHandler::Decide(const KeyInput& input, const KeyState& state) noexcept {
  // ── 修饰键保护（2.4 补充规则 2）：Ctrl/Alt/Win 在场时一律放行，保护宿主快捷键。
  if (input.ctrl || input.alt || input.win) {
    return KeyAction::Pass;
  }

  // ── Shift 只观察（2.4 补充规则 1）：不上屏、不建 composition。
  if (input.vk == VK_SHIFT || input.vk == VK_LSHIFT || input.vk == VK_RSHIFT) {
    return input.keyUp ? KeyAction::ObserveShiftUp : KeyAction::ObserveShiftDown;
  }

  // ── 英文态：一律直通宿主（P0-05），不产生 composition。
  if (!state.chineseMode) {
    return KeyAction::Pass;
  }

  // ── 字母：Shift + 字母放行（`TextService` 会在放行前提交残留编码）。
  if (input.vk >= 'A' && input.vk <= 'Z') {
    if (input.shift) {
      return KeyAction::Pass;
    }
    return KeyAction::AppendCode;
  }

  // ── 分号：唯一的"可能进编码"的标点键（A6）。
  if (input.vk == VK_OEM_1 && !input.shift) {
    return DecideSemicolon(state);
  }

  // ── 数字：本页真有这个序号才吞，否则放行（P0-31 不吞键）。
  //    判定必须按 **(页号, 页内槽位)** 换算，不能只看"槽位 < 候选总数"：
  //    后者在第 2 页起恒成立，会把越界数字吞掉却不做出任何事。
  //    与 `TextService::CommitDigit` 共用同一个纯函数，两处结论不可能分叉。
  //
  //    这里的 `Pass` **就是**「键漏给宿主」的实现点：`OnTestKeyDown` 只在非 Pass 时
  //    置 `*pfEaten = TRUE`，所以返回 Pass = 框架不把按键路由给我们 = 宿主打字符。
  //    换句话说"不吞键"在**判定层**就已经成立，不依赖执行层再回改 `*pfEaten`。
  if (input.vk >= '0' && input.vk <= '9') {
    if (input.shift) {
      return KeyAction::Pass;  // Shift + 数字是符号键，交给宿主
    }
    if (input.vk >= '1' && input.vk <= '9') {
      const int slot = static_cast<int>(input.vk - '1');
      if (PageSlotToIndex(state.page, slot, state.candidateCount) >= 0) {
        return KeyAction::CommitDigit;
      }
    }
    return KeyAction::Pass;
  }

  switch (input.vk) {
    case VK_SPACE:
      if (!state.composing) {
        return KeyAction::Pass;
      }
      return state.candidateCount > 0 ? KeyAction::CommitSpace : KeyAction::CommitRawCode;
    case VK_RETURN:
      // 补充规则 3：编码空时放行回车，不吞。
      return state.composing ? KeyAction::CommitEnter : KeyAction::Pass;
    case VK_ESCAPE:
      return state.composing ? KeyAction::Cancel : KeyAction::Pass;
    case VK_BACK:
      // 编码空时放行退格（P0-31）。
      return state.composing ? KeyAction::Backspace : KeyAction::Pass;
    case VK_PRIOR:
    case VK_UP:
      return state.candidateCount > 0 ? KeyAction::PagePrev : KeyAction::Pass;
    case VK_NEXT:
    case VK_DOWN:
      return state.candidateCount > 0 ? KeyAction::PageNext : KeyAction::Pass;
    case VK_LEFT:
      return state.candidateCount > 0 ? KeyAction::HighlightLeft : KeyAction::Pass;
    case VK_RIGHT:
      return state.candidateCount > 0 ? KeyAction::HighlightRight : KeyAction::Pass;
    default:
      break;
  }

  // ── 标点（Q-1）：三支语义与 A6 一致 —— 处理结束后编码串必为空。
  wchar_t ascii = 0;
  if (TryPunctAscii(input, &ascii)) {
    if (!state.chinesePunctuation) {
      return KeyAction::Pass;
    }
    if (!state.composing) {
      return KeyAction::PunctConvert;
    }
    return state.candidateCount > 0 ? KeyAction::PunctConvertCommitFirst
                                    : KeyAction::PunctConvertClearFirst;
  }

  // ── 其他（功能键、组合键）：放行。
  return KeyAction::Pass;
}

}  // namespace tsf
}  // namespace noadime
