// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_PAGEMATH_H_
#define NOADIME_TSF_PAGEMATH_H_

#include "common/Constants.h"

namespace noadime {
namespace tsf {

/// 页内序号（0 基）→ 候选表**绝对索引**。越界返回 -1。
///
/// 为什么单独抽成纯函数（而不是放在 `CompositionSession` 里）：
///   数字选词的算法必须能在**没有 TSF 上下文**的情况下被单测覆盖。
///   `CompositionSession::Refresh` 开头就 `if (m_context == nullptr) return;`，
///   没有真实 `ITfContext` 就永远构造不出"≥2 页"的候选表，
///   而把 `CompositionSession` 编进测试目标会拖进 `msctf`/`gdiplus`/`dwmapi`。
///
/// 语义契约（PRD P0-31「不吞键」）：
///   **-1 表示"本页没有这个序号"，调用方必须把按键放行给宿主，不许吞掉。**
///   典型场景是末页不足 kPageSize 条时按了超界数字键。
///
/// "-1 之后键去了哪里"必须说清楚，否则"放行不吞键"只是没提交候选、键还是被吃掉：
///   主路径 —— `KeyHandler::Decide` 用**本函数**判定，越界即返回 `KeyAction::Pass`，
///     `OnTestKeyDown` 因此不置 `*pfEaten`，框架**不把按键路由给输入法**，
///     宿主拿到普通字符（记事本里按 `6` 就打出 `6`）；
///   防守路径 —— 若状态在 TestKeyDown 与 KeyDown 之间变化导致 `CommitDigit` 里
///     取到 -1，`OnKeyDown` 末尾的 `*pfEaten = ExecuteAction(...)` 会把它置 FALSE，
///     键同样落到宿主。
///   两条路都不吞键，区别只在"哪一层拒"。
///
/// 对应的代码位置（2026-11-27 的 `TextService.cpp`，行号会漂，**失效就搜 `*pfEaten`**）：
///   :446 `OnTestKeyDown` 入场置 FALSE → :465 `Pass` 分支直接 return（不再置 TRUE）
///   → :468 只有非 Pass 才置 TRUE（**主路径根本走不到这里，这正是"不吞键"的实现点**）；
///   :479 `OnKeyDown` 入场置 FALSE → :503 `*pfEaten = ExecuteAction(...) ? TRUE : FALSE`
///   （防守路径靠这句）。
///
/// 反例（这个函数要修掉的真实缺陷）：旧实现用
/// `next = m_highlight + (target - m_highlight)` 再叠加
/// `if (next < pageFirst) next = pageFirst;`，在 `m_highlight` 恰为本页首项时
/// `next` 恒等于 `target`（0..8），于是**第 2 页起按任何数字都落在本页第 1 个候选上**。
///
/// @param page  当前页号（0 基）
/// @param slot  页内序号（0 基；数字键 `1`..`9` 对应 0..8，没有 `0` 选词）
/// @param count 候选总数
/// @return 绝对索引；越界返回 -1
[[nodiscard]] constexpr int PageSlotToIndex(int page, int slot, int count) noexcept {
  if (page < 0 || slot < 0 || slot >= kPageSize || count <= 0) {
    return -1;
  }
  const int index = page * kPageSize + slot;
  return index < count ? index : -1;
}

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_PAGEMATH_H_
