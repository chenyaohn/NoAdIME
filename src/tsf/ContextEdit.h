// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_CONTEXTEDIT_H_
#define NOADIME_TSF_CONTEXTEDIT_H_

#include <msctf.h>
#include <windows.h>

#include <string>

#include "common/Types.h"

namespace noadime {
namespace tsf {

/// 一次同步编辑会话的请求（2.5）。
///
/// 关键不变式：**"处理编码"与"上屏结果"必须在同一次编辑会话内完成**（2.4 第 5 条要点、
/// A6 三种标点动作）。因此 `CommitThenPunct` / `ClearThenPunct` 都是"把整个编码 range
/// 一次性替换为目标文本"，而不是先删码再另起一次插入 —— 后者会产生中间帧闪烁，
/// 也会让宿主 Undo 栈多出一步。
struct EditRequest {
  enum class Kind : u8 {
    StartOrUpdate,    ///< 无 composition 则新建；有则更新编码串
    Commit,           ///< 用词替换编码并结束 composition
    Cancel,           ///< 清空编码并结束 composition
    CommitThenPunct,  ///< 分支 2：词 + 全角标点，一次替换
    ClearThenPunct,   ///< 分支 3：仅全角标点，一次替换（编码随之消失）
    InsertPlain,      ///< 无 composition 时直接插入文本（A6 分支 4 / 取消后补标点）
  };

  Kind kind = Kind::StartOrUpdate;
  std::string code;   ///< 编码串（StartOrUpdate），ASCII
  std::wstring text;  ///< 上屏文本（Commit / InsertPlain）
  wchar_t punct = 0;  ///< 全角标点（CommitThenPunct / ClearThenPunct）

  // 回填（供候窗定位）
  HRESULT result = E_FAIL;
  RECT caret{};
  bool caretValid = false;
};

/// `ITfEditSession` 实现（12.4）。只做编辑，不做决策。
class ContextEdit final : public ITfEditSession {
 public:
  /// 同步发起并等待会话完成（`TF_ES_SYNC | TF_ES_READWRITE`）。
  ///
  /// `composition` / `range` 为调用方持有的 composition 资源槽：本类在需要时写入
  /// 新建对象，在 EndComposition 后把两者置空并释放（所有权始终在调用方槽位）。
  static HRESULT Run(ITfContext* context, TfClientId clientId, EditRequest* request,
                     ITfCompositionSink* compositionSink, ITfComposition** composition,
                     ITfRange** range) noexcept;

  // IUnknown
  STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) noexcept override;
  STDMETHODIMP_(ULONG) AddRef() noexcept override;
  STDMETHODIMP_(ULONG) Release() noexcept override;

  // ITfEditSession
  STDMETHODIMP DoEditSession(TfEditCookie ec) noexcept override;

 private:
  ContextEdit(ITfContext* context, EditRequest* request, ITfCompositionSink* compositionSink,
              ITfComposition** composition, ITfRange** range) noexcept;
  ~ContextEdit() noexcept = default;

  HRESULT StartOrUpdate(TfEditCookie ec) noexcept;
  /// `DoEditSession` 的实体。SEH 守卫只包薄壳（见 common/ComGuard.h），
  /// 而 `CommitThenPunct` 分支会构造 `std::wstring`，故拆成两层。
  HRESULT DoEditSessionImpl(TfEditCookie ec) noexcept;
  HRESULT ReplaceAndEnd(TfEditCookie ec, const wchar_t* text, LONG length) noexcept;
  HRESULT InsertPlain(TfEditCookie ec) noexcept;
  void CaptureCaret(TfEditCookie ec) noexcept;
  void EndComposition(TfEditCookie ec) noexcept;

  ULONG m_refCount = 1;
  ITfContext* m_context = nullptr;
  EditRequest* m_request = nullptr;
  ITfCompositionSink* m_compositionSink = nullptr;
  ITfComposition** m_composition = nullptr;
  ITfRange** m_range = nullptr;
};

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_CONTEXTEDIT_H_
