// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_PHRASESTORE_H_
#define NOADIME_CORE_PHRASESTORE_H_

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/ErrorCode.h"
#include "common/Types.h"

namespace noadime {
namespace core {

/// 短语条目。
struct PhraseItem {
  std::string text;
  u32 weight = 0;
};

struct PhraseSpan {
  const PhraseItem* data = nullptr;
  u32 count = 0;

  [[nodiscard]] bool empty() const noexcept { return data == nullptr || count == 0; }
};

/// 不可变短语表（D2：整表替换实现热重载）。
class PhraseTable {
 public:
  [[nodiscard]] PhraseSpan Lookup(StringView code) const noexcept;
  [[nodiscard]] u32 Count() const noexcept { return m_count; }

 private:
  friend class PhraseStore;
  std::unordered_map<std::string, std::vector<PhraseItem>> m_byCode;
  u32 m_count = 0;
};

using PhrasePtr = std::shared_ptr<const PhraseTable>;

/// 短语加载结果（错误定位到 `文件:行:原因`，P1-04）。
struct PhraseLoadResult {
  ErrorCode code = ErrorCode::Ok;
  u32 line = 0;
  std::string detail;
  PhrasePtr table;
};

/// 自定义短语（ARCHITECTURE 7.1 / 7.2）。
///
/// 规则（U4 采纳）：**整文件拒绝**，保留上一份可用配置；不做行级部分生效。
class PhraseStore {
 public:
  /// 解析 `短语<TAB>编码<TAB>权重`。失败时 table 为空，调用方保留旧表。
  [[nodiscard]] static PhraseLoadResult Load(const std::wstring& path) noexcept;

  /// 生成空模板（首次安装时若不存在则写入）。
  [[nodiscard]] static bool WriteTemplate(const std::wstring& path) noexcept;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_PHRASESTORE_H_
