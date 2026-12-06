// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_KEYHANDLER_H_
#define NOADIME_TSF_KEYHANDLER_H_

#include <cstdint>

#include "common/Types.h"
#include "core/pinyin/SchemeTables.h"

namespace noadime {
namespace tsf {

/// 一次按键的原始输入（2.4）。
struct KeyInput {
  u32 vk = 0;
  bool ctrl = false;
  bool alt = false;
  bool win = false;
  bool shift = false;
  /// 是否为抬起事件。仅 `Shift` 需要区分（观察按下 / 观察抬起），
  /// 其余键在抬起时一律由 `TextService` 直接放行、不进 `Decide`。
  bool keyUp = false;
};

/// 决策所需的会话可观测状态（2.4 / D11 / A6）。
///
/// 注意：这里**没有**"当前是否双拼"之类的方案状态位（P0-07 / A6 红线）。
/// 分号能不能进编码，只由三个可观测量决定：`codeLen` 的奇偶、`lastKey`、
/// 以及 `scheme->ShuangpinFinalOk(lastKey)` 的查表结果。
struct KeyState {
  bool chineseMode = true;
  bool composing = false;  ///< 编码非空
  int candidateCount = 0;
  bool shiftPending = false;  ///< 已按 Shift 未放
  bool chinesePunctuation = true;  ///< 设置：中文标点全角化
  bool shuangpinEnabled = true;    ///< 设置：双拼查询与 `;` 的 `ing` 键是否启用
  int page = 0;
  int totalPages = 0;
  bool caretAboveOk = true;  ///< 供 UI 决定翻转（不影响按键结论）
  int codeLen = 0;
  char lastKey = '\0';
  /// 方案表（只读，可为 nullptr：此时分号一律不进编码，退化为纯标点）。
  const core::SchemeTables* scheme = nullptr;
};

/// 按键决策结果（13.2）。
///
/// 标点分三支（A6）：三支都保证"处理结束后编码串为空"，
/// 区别只在编码非空时是**提交高亮**还是**直接清空**。
enum class KeyAction : u8 {
  Pass,                     ///< 放行宿主
  ObserveShiftDown,         ///< 仅记录按下时刻，不吞键
  ObserveShiftUp,           ///< 若满足单按条件则切换中英
  AppendCode,               ///< 累积编码（含大写降格 / 分号进码）
  CommitFirst,              ///< 上屏高亮候选（默认第 1 位）
  CommitDigit,              ///< 按序号上屏
  CommitSpace,              ///< 空格上屏
  CommitRawCode,            ///< 无候选时空格上屏原始编码
  CommitEnter,              ///< 回车上屏
  Cancel,                   ///< Esc：删编码、EndComposition、隐藏窗、不上屏
  Backspace,                ///< 删末位
  PagePrev,
  PageNext,
  HighlightLeft,
  HighlightRight,
  PunctConvert,             ///< 中文态标点全角化（编码为空 → 直接上屏；A6 分支 4）
  PunctConvertCommitFirst,  ///< 标点 + 有候选可提交 → 先提交高亮再上屏（A6 分支 2）
  PunctConvertClearFirst,   ///< 标点 + 编码非空但无候选 → 先清空编码再上屏（A6 分支 3）
  ToggleMode,
};

/// **纯函数**按键决策表（2.4 全表 + A6 五分支），无副作用、无分配。
///
/// 之所以做成纯函数：单测可直接穷举，无需 TSF 宿主（T03-S3）。
class KeyHandler {
 public:
  /// 决策入口。`vk` 取 Win32 虚拟键码（字母用 `'A'`..`'Z'`，数字用 `'0'`..`'9'`）。
  [[nodiscard]] static KeyAction Decide(const KeyInput& input, const KeyState& state) noexcept;

  /// Q-1 固定映射（半角 ASCII → 全角中文标点）。映射集合固定，全角化开关可配置。
  [[nodiscard]] static wchar_t MapPunct(wchar_t ascii) noexcept;

  /// `;` 的五分支判定（A6）。`Decide` 内部分派到此处，亦单独暴露给单测。
  [[nodiscard]] static KeyAction DecideSemicolon(const KeyState& state) noexcept;

  /// 该按键在中文态下是否属于标点（用于分支判定与全角映射）。
  [[nodiscard]] static bool TryPunctAscii(const KeyInput& input, wchar_t* ascii) noexcept;
};

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_KEYHANDLER_H_
