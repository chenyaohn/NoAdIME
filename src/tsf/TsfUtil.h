// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TSF_TSFUTIL_H_
#define NOADIME_TSF_TSFUTIL_H_

#include <msctf.h>
#include <windows.h>

#include "common/ComPtr.h"
#include "common/Types.h"

namespace noadime {
namespace tsf {

/// TSF 薄封装（12.4）。只做"取对象 + 边界处理"，不含业务判断。
class TsfUtil {
 public:
  /// 取当前线程的 `ITfThreadMgr`（首次调用时创建并缓存到 `*slot`）。
  [[nodiscard]] static bool GetThreadMgr(ITfThreadMgr** slot) noexcept;

  /// 取 `ITfThreadMgrEx`（`ActivateEx` 用）。
  [[nodiscard]] static bool GetThreadMgrEx(ITfThreadMgr** slot, ITfThreadMgrEx** out) noexcept;

  /// 取当前焦点文档 / 上下文。两者都可能为空（无焦点）。
  [[nodiscard]] static bool GetFocus(ITfThreadMgr* mgr, ITfDocumentMgr** docOut,
                                     ITfContext** ctxOut) noexcept;

  /// 在上下文里取插入点 range（`TF_IAS_QUERYONLY`）。
  [[nodiscard]] static HRESULT GetInsertionRange(ITfContext* ctx, TfEditCookie cookie,
                                                 ITfRange** rangeOut) noexcept;

  /// 取 range 的屏幕矩形（`GetTextExt`）。失败返回 false，`rect` 不改。
  [[nodiscard]] static bool GetRangeRect(ITfContext* ctx, TfEditCookie cookie, ITfRange* range,
                                         RECT* rect, bool* clipped) noexcept;

  /// 上下文是否可读写（只读上下文不允许建 composition，见 2.5 第 7 条）。
  [[nodiscard]] static bool IsContextWritable(ITfContext* ctx, TfEditCookie cookie) noexcept;

  /// 清空 range 内容（`SetText(L"", 0)`）。
  [[nodiscard]] static HRESULT ClearRange(ITfContext* ctx, TfEditCookie cookie,
                                          ITfRange* range) noexcept;

  /// 向 range 写入 UTF-16 文本。
  [[nodiscard]] static HRESULT SetRangeText(ITfContext* ctx, TfEditCookie cookie, ITfRange* range,
                                            const wchar_t* text, LONG length) noexcept;

  /// 把文档选区折叠到 range 末尾。
  ///
  /// `ITfRange::SetText` 只改内容，不保证宿主会把选区移到新文本之后。部分宿主
  /// 因而把下一次普通输入放在刚提交文本之前。提交与直接插入都必须显式设置
  /// 选区，保证后续输入追加到末尾。
  [[nodiscard]] static HRESULT SetSelectionToRangeEnd(ITfContext* ctx, TfEditCookie cookie,
                                                      ITfRange* range) noexcept;

  /// 把 UTF-8 编码串转为 UTF-16（编码只含 `a-z' ;`，等价 ASCII 放宽）。
  static void CodeToWide(StringView code, wchar_t* out, int outCapacity) noexcept;

  /// 取 compartment 的 DWORD 值（不存在或类型不符返回 false）。
  [[nodiscard]] static bool GetCompartmentDword(ITfThreadMgr* mgr, REFGUID guid,
                                                DWORD* value) noexcept;

  /// 设置 compartment 的 DWORD 值（不存在则创建）。
  [[nodiscard]] static bool SetCompartmentDword(ITfThreadMgr* mgr, REFGUID guid,
                                                DWORD value) noexcept;
};

}  // namespace tsf
}  // namespace noadime

#endif  // NOADIME_TSF_TSFUTIL_H_
