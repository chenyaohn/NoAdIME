// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_COMPOSITIONSESSION_H_
#define NOADIME_TSF_COMPOSITIONSESSION_H_

#include <msctf.h>
#include <windows.h>

#include <string>

#include "common/Constants.h"
#include "common/Settings.h"
#include "common/Types.h"
#include "core/query/Candidate.h"
#include "core/query/QueryService.h"

namespace noadime {

namespace ui {
class CandidateWindow;
}  // namespace ui

namespace tsf {

/// `Idle → Composing → (Commit | Cancel) → Idle` 状态机（2.5 / 13.2）。
///
/// 编码缓冲固定 32+1，无堆分配；候选固定 45 条。
/// **不持有** 中英态：那是 TSF 会话级 compartment 的事（Q-4）。
class CompositionSession {
 public:
  CompositionSession() noexcept = default;
  ~CompositionSession() noexcept;

  CompositionSession(const CompositionSession&) = delete;
  CompositionSession& operator=(const CompositionSession&) = delete;

  /// 绑定上下文（每次开始 composition 前调用）。
  void Attach(ITfContext* context, TfClientId clientId,
              ITfCompositionSink* compositionSink) noexcept;
  void Detach() noexcept;

  /// 追加一个字符（`a-z` 或 `;`）。超 `kMaxCodeLen` 静默忽略（E-11）。
  [[nodiscard]] bool AppendCode(char ch) noexcept;

  /// 删除末位；返回是否有变化。
  [[nodiscard]] bool Backspace() noexcept;

  /// 重新查询并刷新编码显示 + 候选窗（同一同步编辑会话内完成编码更新）。
  void Refresh(core::QueryService& query, ui::CandidateWindow& window,
               const InputSettings& settings) noexcept;

  /// 上屏高亮候选（默认第 1 位）。
  [[nodiscard]] bool CommitVia(core::QueryService& query) noexcept;

  /// 无候选时空格上屏：直接把当前原始编码作为正文提交。
  [[nodiscard]] bool CommitRawCodeVia() noexcept;

  /// A6 分支 2：提交高亮 + 上屏标点，同一编辑会话。
  [[nodiscard]] bool CommitThenPunct(wchar_t punct, core::QueryService& query) noexcept;

  /// A6 分支 3：清空编码 + 上屏标点，同一编辑会话（**不**提交任何候选）。
  [[nodiscard]] bool ClearThenPunct(wchar_t punct) noexcept;

  /// 取消：删编码、EndComposition、隐藏窗、不上屏。
  void CancelVia() noexcept;

  /// A6 分支 4：无 composition 时直接上屏标点。
  [[nodiscard]] bool InsertPlain(wchar_t punct) noexcept;

  void MoveHighlight(int delta) noexcept;

  /// 把高亮设为候选表的**绝对索引**（数字选词路径专用，**不做页内夹取**）。
  ///
  /// 与 `MoveHighlight` 的区别：`MoveHighlight` 是相对位移，供左右方向键使用，
  /// 会把高亮夹在本页范围内（否则高亮会跑出候选窗正在显示的那一页）；
  /// 数字选词要的是"第 N 页第 k 个"，必须按绝对索引直取，夹取在这里是错的。
  /// 越界（<0 或 >= count）时不改动高亮，返回 false。
  [[nodiscard]] bool HighlightIndex(int index) noexcept;

  void Page(int delta) noexcept;

  /// 清空会话**状态**（编码 / 候选 / 页 / 高亮 / 光标）。
  ///
  /// 前提：`m_composition` 与 `m_range` 已由 `ContextEdit` 释放并置空。
  /// 宿主终止 composition 走的是另一条路径（`ResetAfterExternalTermination`），
  /// 那条路径下 `ContextEdit` 从未运行，指针仍指向**已结束**的 composition。
  void Reset() noexcept;

  /// 宿主（或其它 TIP / 文档关闭）终止了 composition 时的清理。
  ///
  /// `terminated` 是 `ITfCompositionSink::OnCompositionTerminated` 传进来的指针。
  /// 与 `Reset()` 的差别：
  ///   * 这里必须**同时把 `m_composition` / `m_range` 置空**，否则 `StartOrUpdate`
  ///     会看到"非空的死指针"，走 `*m_range != nullptr` 分支去复用已结束的 range，
  ///     表现为下一次输入直接失败或把文本写进废弃的 range；
  ///   * 释放的是**我们自己持有的那份引用**（`StartComposition` / `GetInsertionRange`
  ///     时 AddRef 过），不是"动宿主的对象"——不释放就是每次 composition 终止泄漏一个引用。
  ///     且只在 `terminated` 与我们持有的指针相同时才动，避免误放别人的 composition。
  void ResetAfterExternalTermination(ITfComposition* terminated) noexcept;

  [[nodiscard]] StringView Code() const noexcept {
    return StringView(m_code, static_cast<std::size_t>(m_codeLen));
  }
  [[nodiscard]] bool IsComposing() const noexcept { return m_codeLen > 0; }
  [[nodiscard]] bool HasCandidates() const noexcept { return m_candidates.count > 0; }
  [[nodiscard]] int HighlightedIndex() const noexcept { return m_highlight; }
  [[nodiscard]] int PageIndex() const noexcept { return m_page; }
  [[nodiscard]] const core::CandidateList& Candidates() const noexcept { return m_candidates; }
  /// 末位字符（A6 判定输入）；编码为空返回 `'\0'`。
  [[nodiscard]] char LastKey() const noexcept {
    return m_codeLen > 0 ? m_code[static_cast<std::size_t>(m_codeLen - 1)] : '\0';
  }
  /// 当前光标矩形是否已取到（供 UI 定位）。
  [[nodiscard]] bool CaretValid() const noexcept { return m_caretValid; }
  [[nodiscard]] const RECT& Caret() const noexcept { return m_caret; }

 private:
  /// 高亮候选的文本（无候选返回 nullptr）。
  [[nodiscard]] const core::Candidate* Highlighted() const noexcept;
  void HideWindow(ui::CandidateWindow& window) noexcept;

  ITfContext* m_context = nullptr;
  TfClientId m_clientId = 0;
  ITfCompositionSink* m_compositionSink = nullptr;
  ITfComposition* m_composition = nullptr;
  ITfRange* m_range = nullptr;

  char m_code[kMaxCodeLen + 1] = {};
  int m_codeLen = 0;
  core::CandidateList m_candidates;
  int m_page = 0;
  int m_highlight = 0;
  RECT m_caret{};
  bool m_caretValid = false;
};

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_COMPOSITIONSESSION_H_
