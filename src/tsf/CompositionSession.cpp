// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tsf/CompositionSession.h"

#include <string>

#include "common/Constants.h"
#include "common/Log.h"
#include "common/Utf.h"
#include "tsf/ContextEdit.h"
#include "tsf/TsfUtil.h"
#include "ui/CandidateWindow.h"

namespace noadime {
namespace tsf {
namespace {

/// UTF-8 词条 → UTF-16；非法则清空（宁可不画，也不画乱码）。
std::wstring ToWide(const core::Candidate& candidate) noexcept {
  std::wstring wide;
  if (candidate.text == nullptr || candidate.textLen == 0) {
    return wide;
  }
  const StringView utf8(candidate.text, static_cast<std::size_t>(candidate.textLen));
  if (!Utf8ToUtf16(utf8, wide)) {
    wide.clear();
  }
  return wide;
}

}  // namespace

CompositionSession::~CompositionSession() noexcept {
  Detach();
}

void CompositionSession::Attach(ITfContext* context, TfClientId clientId,
                                ITfCompositionSink* compositionSink) noexcept {
  if (m_context == context) {
    m_clientId = clientId;
    m_compositionSink = compositionSink;
    return;
  }
  Detach();
  if (context != nullptr) {
    context->AddRef();
  }
  m_context = context;
  m_clientId = clientId;
  m_compositionSink = compositionSink;
}

void CompositionSession::Detach() noexcept {
  if (m_composition != nullptr) {
    m_composition->Release();
    m_composition = nullptr;
  }
  if (m_range != nullptr) {
    m_range->Release();
    m_range = nullptr;
  }
  if (m_context != nullptr) {
    m_context->Release();
    m_context = nullptr;
  }
  m_compositionSink = nullptr;
  Reset();
}

void CompositionSession::Reset() noexcept {
  m_codeLen = 0;
  m_code[0] = '\0';
  m_candidates.Clear();
  m_page = 0;
  m_highlight = 0;
  m_caretValid = false;
  m_caret = RECT{};
}

void CompositionSession::ResetAfterExternalTermination(ITfComposition* terminated) noexcept {
  // 宿主已结束这个 composition：我们持有的 range / composition 引用必须放掉，
  // 且**一定要置空**——留着非空指针，下一次 StartOrUpdate 会误判为
  // "已有可用 range"，跳过 StartComposition 去复用已死对象。
  if (terminated != nullptr && terminated == m_composition) {
    if (m_range != nullptr) {
      m_range->Release();
      m_range = nullptr;
    }
    m_composition->Release();
    m_composition = nullptr;
  } else if (terminated == nullptr && m_composition != nullptr) {
    // 兜底：拿不到终止对象时也要把指针清干净（宁可不释放，也不能留死指针）。
    m_range = nullptr;
    m_composition = nullptr;
  }
  Reset();
}

bool CompositionSession::AppendCode(char ch) noexcept {
  if (m_codeLen >= kMaxCodeLen) {
    return false;  // E-11：静默忽略超限字符
  }
  m_code[m_codeLen++] = ch;
  m_code[m_codeLen] = '\0';
  return true;
}

bool CompositionSession::Backspace() noexcept {
  if (m_codeLen <= 0) {
    return false;
  }
  --m_codeLen;
  m_code[m_codeLen] = '\0';
  return true;
}

void CompositionSession::HideWindow(ui::CandidateWindow& window) noexcept {
  window.Hide();
}

void CompositionSession::Refresh(core::QueryService& query, ui::CandidateWindow& window,
                                 const InputSettings& settings) noexcept {
  if (m_context == nullptr) {
    return;
  }
  if (m_codeLen <= 0) {
    // 编码已空：结束 composition 并隐藏窗（E-12）。
    EditRequest cancel;
    cancel.kind = EditRequest::Kind::Cancel;
    const HRESULT hr = ContextEdit::Run(m_context, m_clientId, &cancel, m_compositionSink,
                                        &m_composition, &m_range);
    if (FAILED(hr)) {
      NA_LOG_EC(ErrorCode::CompositionFailed, "cancel composition failed", "hr",
                static_cast<long long>(hr));
    }
    Reset();
    HideWindow(window);
    return;
  }

  // 1) 同一同步编辑会话内更新编码显示并取光标矩形。
  EditRequest request;
  request.kind = EditRequest::Kind::StartOrUpdate;
  request.code.assign(m_code, static_cast<std::size_t>(m_codeLen));
  const HRESULT hr =
      ContextEdit::Run(m_context, m_clientId, &request, m_compositionSink, &m_composition,
                       &m_range);
  if (FAILED(hr)) {
    // 会话失败：无候选、不上屏，不改宿主内容（2.5 第 7 条）。
    NA_LOG_EC(ErrorCode::CompositionFailed, "update composition failed", "hr",
              static_cast<long long>(hr));
    Reset();
    HideWindow(window);
    return;
  }
  if (request.caretValid) {
    m_caret = request.caret;
    m_caretValid = true;
  }

  // 2) 查询并排序截断。
  m_candidates.Clear();
  m_candidates = query.Query(StringView(m_code, static_cast<std::size_t>(m_codeLen)));
  m_page = 0;
  m_highlight = 0;

  // 3) 空白态直接隐藏（E-12）。
  if (m_candidates.count <= 0) {
    HideWindow(window);
    return;
  }
  const POINT anchor{m_caretValid ? m_caret.left : 0, m_caretValid ? m_caret.bottom : 0};
  window.Show(m_candidates, m_page, m_highlight, anchor, true, settings);
}

const core::Candidate* CompositionSession::Highlighted() const noexcept {
  if (m_candidates.count <= 0) {
    return nullptr;
  }
  int index = m_highlight;
  if (index < 0) {
    index = 0;
  }
  if (index >= m_candidates.count) {
    index = m_candidates.count - 1;
  }
  return &m_candidates.items[index];
}

bool CompositionSession::CommitVia(core::QueryService& query) noexcept {
  if (m_context == nullptr) {
    return false;
  }
  const core::Candidate* candidate = Highlighted();
  if (candidate == nullptr) {
    // 无候选可提交：不吞键的语义由调用方决定；这里只清会话，不写宿主。
    CancelVia();
    return false;
  }
  EditRequest request;
  request.kind = EditRequest::Kind::Commit;
  request.text = ToWide(*candidate);
  if (request.text.empty()) {
    CancelVia();
    return false;
  }
  const core::Candidate committed = *candidate;
  const HRESULT hr =
      ContextEdit::Run(m_context, m_clientId, &request, m_compositionSink, &m_composition,
                       &m_range);
  if (FAILED(hr)) {
    NA_LOG_EC(ErrorCode::CompositionFailed, "commit failed", "hr",
              static_cast<long long>(hr));
    Reset();
    return false;
  }
  Reset();
  query.OnCandidateCommitted(committed);
  return true;
}

bool CompositionSession::CommitRawCodeVia() noexcept {
  if (m_context == nullptr || m_codeLen <= 0) {
    return false;
  }
  EditRequest request;
  request.kind = EditRequest::Kind::Commit;
  wchar_t raw[kMaxCodeLen + 1]{};
  TsfUtil::CodeToWide(Code(), raw, kMaxCodeLen + 1);
  request.text.assign(raw);
  const HRESULT hr =
      ContextEdit::Run(m_context, m_clientId, &request, m_compositionSink, &m_composition,
                       &m_range);
  if (FAILED(hr)) {
    NA_LOG_EC(ErrorCode::CompositionFailed, "commit raw code failed", "hr",
              static_cast<long long>(hr));
    Reset();
    return false;
  }
  Reset();
  return true;
}

bool CompositionSession::CommitThenPunct(wchar_t punct, core::QueryService& query) noexcept {
  if (m_context == nullptr) {
    return false;
  }
  const core::Candidate* candidate = Highlighted();
  if (candidate == nullptr) {
    // 分支降级：没有候选可提交时等价于"先清空再上屏"（同一编辑会话内）。
    return ClearThenPunct(punct);
  }
  EditRequest request;
  request.kind = EditRequest::Kind::CommitThenPunct;
  request.text = ToWide(*candidate);
  request.punct = punct;
  if (request.text.empty()) {
    return ClearThenPunct(punct);
  }
  const core::Candidate committed = *candidate;
  const HRESULT hr =
      ContextEdit::Run(m_context, m_clientId, &request, m_compositionSink, &m_composition,
                       &m_range);
  if (FAILED(hr)) {
    NA_LOG_EC(ErrorCode::CompositionFailed, "commit+punct failed", "hr",
              static_cast<long long>(hr));
    Reset();
    return false;
  }
  Reset();
  query.OnCandidateCommitted(committed);
  return true;
}

bool CompositionSession::ClearThenPunct(wchar_t punct) noexcept {
  if (m_context == nullptr) {
    return false;
  }
  if (m_composition != nullptr && m_range != nullptr) {
    // 分支 3：编码 range 一次替换成标点 → 编码与 composition 同时消失，
    // 不会留下"标点已上屏、编码还在 composition"的混合态。
    EditRequest request;
    request.kind = EditRequest::Kind::ClearThenPunct;
    request.punct = punct;
    const HRESULT hr =
        ContextEdit::Run(m_context, m_clientId, &request, m_compositionSink, &m_composition,
                         &m_range);
    if (FAILED(hr)) {
      NA_LOG_EC(ErrorCode::CompositionFailed, "clear+punct failed", "hr",
                static_cast<long long>(hr));
      Reset();
      return false;
    }
    Reset();
    return true;
  }
  Reset();
  return InsertPlain(punct);
}

bool CompositionSession::InsertPlain(wchar_t punct) noexcept {
  if (m_context == nullptr) {
    return false;
  }
  EditRequest request;
  request.kind = EditRequest::Kind::InsertPlain;
  request.text.assign(1, punct);
  const HRESULT hr =
      ContextEdit::Run(m_context, m_clientId, &request, m_compositionSink, &m_composition,
                       &m_range);
  if (FAILED(hr)) {
    NA_LOG_EC(ErrorCode::CompositionFailed, "insert punct failed", "hr",
              static_cast<long long>(hr));
    return false;
  }
  return true;
}

void CompositionSession::CancelVia() noexcept {
  if (m_context != nullptr && m_composition != nullptr) {
    EditRequest request;
    request.kind = EditRequest::Kind::Cancel;
    const HRESULT hr =
        ContextEdit::Run(m_context, m_clientId, &request, m_compositionSink, &m_composition,
                         &m_range);
    if (FAILED(hr)) {
      NA_LOG_EC(ErrorCode::CompositionFailed, "cancel failed", "hr",
                static_cast<long long>(hr));
    }
  }
  Reset();
}

bool CompositionSession::HighlightIndex(int index) noexcept {
  // 数字选词的落点：**绝对索引直取**，不夹取、不换算。
  // 越界一律返回 false 且不改动高亮 —— 调用方据此把按键放行给宿主（P0-31）。
  if (index < 0 || index >= m_candidates.count) {
    return false;
  }
  m_highlight = index;
  return true;
}

void CompositionSession::MoveHighlight(int delta) noexcept {
  if (m_candidates.count <= 0 || delta == 0) {
    return;
  }
  int next = m_highlight + delta;
  if (next < 0) {
    next = 0;
  }
  // ── 页内夹取：**只为左右方向键保留**。
  //    候选窗只画 `m_page` 这一页（见 RedrawCandidates），高亮跑出本页就等于
  //    "看不见的高亮"。所以相对位移必须夹在本页范围内。
  //    数字选词**不走这里**（走 HighlightIndex 按绝对索引直取），
  //    两条路径分开之后，这处夹取不会再污染选词落点。
  const int pageFirst = m_page * kPageSize;
  const int pageLast = pageFirst + kPageSize - 1;
  if (next < pageFirst) {
    next = pageFirst;
  }
  if (next > pageLast && pageLast < m_candidates.count) {
    next = pageLast;
  }
  if (next >= m_candidates.count) {
    next = m_candidates.count - 1;
  }
  m_highlight = next;
}

void CompositionSession::Page(int delta) noexcept {
  if (m_candidates.count <= 0 || delta == 0) {
    return;
  }
  int next = m_page + delta;
  const int pages = m_candidates.totalPages > 0 ? m_candidates.totalPages : 1;
  if (next < 0) {
    next = 0;
  }
  if (next >= pages) {
    next = pages - 1;
  }
  m_page = next;
  m_highlight = m_page * kPageSize;
  if (m_highlight >= m_candidates.count) {
    m_highlight = m_candidates.count - 1;
  }
}

}  // namespace tsf
}  // namespace noadime
