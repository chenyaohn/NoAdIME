// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/dict/DictSnapshot.h"

namespace noadime {
namespace core {

bool DictSnapshot::Open(const std::wstring& mainPath, const std::wstring& userPath) noexcept {
  const bool mainOk = m_main.Open(mainPath);
  // user.dict 不存在是正常情况（用户从未导入过词库）。
  const bool userOk = !userPath.empty() && m_user.Open(userPath);
  if (!userOk) {
    m_user.Close();
  }
  return mainOk;
}

PostingSpan DictSnapshot::LookupExact(StringView letters) const noexcept {
  return m_main.LookupExact(letters);
}

PostingSpan DictSnapshot::LookupUser(StringView letters) const noexcept {
  return m_user.IsValid() ? m_user.LookupExact(letters) : PostingSpan{};
}

std::string_view DictSnapshot::UserWord(u32 id) const noexcept { return m_user.Word(id); }

u32 DictSnapshot::UserWeight(u32 id) const noexcept { return m_user.Weight(id); }

std::string_view DictSnapshot::Word(u32 id) const noexcept { return m_main.Word(id); }

u32 DictSnapshot::Weight(u32 id) const noexcept { return m_main.Weight(id); }

u32 DictSnapshot::EntryCount() const noexcept { return m_main.EntryCount(); }

}  // namespace core
}  // namespace noadime
