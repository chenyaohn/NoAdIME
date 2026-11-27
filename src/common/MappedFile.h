// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_MAPPEDFILE_H_
#define NOADIME_COMMON_MAPPEDFILE_H_

#include <string>

#include "common/Types.h"

namespace noadime {
namespace common {

/// 只读内存映射文件（ARCHITECTURE 4.4）。
///
/// 关键约束：
///  - 打开时使用 `FILE_SHARE_READ | FILE_SHARE_DELETE`，否则导入无法在运行中原子替换；
///  - 不做一次性 memcpy，全程指针直读，文件页由 OS 按需调入；
///  - 所有访问必须经过 `InBounds` / `Bytes` 边界检查（硬性不变量 8）。
class MappedFile {
 public:
  MappedFile() noexcept = default;
  ~MappedFile();

  MappedFile(const MappedFile&) = delete;
  MappedFile& operator=(const MappedFile&) = delete;
  MappedFile(MappedFile&& other) noexcept;
  MappedFile& operator=(MappedFile&& other) noexcept;

  /// 映射整个文件（只读）。空文件视为失败（调用方按"无数据"处理）。
  [[nodiscard]] bool Open(const std::wstring& path) noexcept;
  void Close() noexcept;

  [[nodiscard]] bool IsOpen() const noexcept { return m_base != nullptr; }
  [[nodiscard]] const u8* data() const noexcept { return m_base; }
  [[nodiscard]] std::size_t size() const noexcept { return m_size; }

  /// 全量字节视图。
  [[nodiscard]] ByteSpan Bytes() const noexcept { return ByteSpan(m_base, m_size); }

  /// 取 [offset, offset + length) 子视图；越界返回空 span。
  [[nodiscard]] ByteSpan Slice(std::size_t offset, std::size_t length) const noexcept;

  /// 边界检查：offset + length 必须落在映射范围内（防溢出）。
  [[nodiscard]] bool InBounds(std::size_t offset, std::size_t length) const noexcept;

  /// 在 offset 处取一个 POD（越界返回 false）。
  template <class T>
  [[nodiscard]] bool At(std::size_t offset, T& out) const noexcept {
    return ReadPod<T>(Bytes(), offset, out);
  }

  /// 取以 '\0' 结尾的 ASCII 串（如 key_pool 内条目）；越界或未终止返回空视图。
  [[nodiscard]] StringView CStringAt(std::size_t offset) const noexcept;

  [[nodiscard]] const std::wstring& path() const noexcept { return m_path; }

 private:
  void* m_file = nullptr;  // HANDLE
  void* m_mapping = nullptr;
  const u8* m_base = nullptr;
  std::size_t m_size = 0;
  std::wstring m_path;
};

}  // namespace common

using common::MappedFile;

}  // namespace noadime

#endif  // NOADIME_COMMON_MAPPEDFILE_H_
