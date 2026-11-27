// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_DICTSNAPSHOT_H_
#define NOADIME_CORE_DICTSNAPSHOT_H_

#include <memory>
#include <string>

#include "common/ErrorCode.h"
#include "common/Types.h"
#include "core/dict/DictFile.h"

namespace noadime {
namespace core {

/// 不可变词典快照（D2）：main.dict + 可选 user.dict。
/// 热重载 = 新建快照 + `shared_ptr` 原子换手，查询侧持有 `shared_ptr` 后完全无锁。
class DictSnapshot {
 public:
  DictSnapshot() noexcept = default;

  /// 打开 main（必需）与 user（可选）。main 打不开即视为无效快照。
  [[nodiscard]] bool Open(const std::wstring& mainPath, const std::wstring& userPath) noexcept;

  /// 契约方法：返回 main.dict 的精确查询结果。
  [[nodiscard]] PostingSpan LookupExact(StringView letters) const noexcept;
  /// user.dict 的精确查询结果（不存在则返回空）。
  [[nodiscard]] PostingSpan LookupUser(StringView letters) const noexcept;
  /// 查询 user.dict 中的词条（user.dict 独立词条空间）。
  [[nodiscard]] std::string_view UserWord(u32 id) const noexcept;
  [[nodiscard]] u32 UserWeight(u32 id) const noexcept;

  [[nodiscard]] std::string_view Word(u32 id) const noexcept;
  [[nodiscard]] u32 Weight(u32 id) const noexcept;

  [[nodiscard]] u32 EntryCount() const noexcept;
  [[nodiscard]] bool IsValid() const noexcept { return m_main.IsValid(); }
  [[nodiscard]] bool HasUser() const noexcept { return m_user.IsValid(); }

  [[nodiscard]] const DictFile& Main() const noexcept { return m_main; }
  [[nodiscard]] const DictFile& User() const noexcept { return m_user; }

 private:
  DictFile m_main;
  DictFile m_user;
};

using DictSnapshotPtr = std::shared_ptr<const DictSnapshot>;

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_DICTSNAPSHOT_H_
