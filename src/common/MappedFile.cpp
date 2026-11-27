// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "common/MappedFile.h"

#include <windows.h>

#include <utility>

namespace noadime {
namespace common {

MappedFile::~MappedFile() { Close(); }

MappedFile::MappedFile(MappedFile&& other) noexcept {
  m_file = std::exchange(other.m_file, nullptr);
  m_mapping = std::exchange(other.m_mapping, nullptr);
  m_base = std::exchange(other.m_base, nullptr);
  m_size = std::exchange(other.m_size, 0);
  m_path = std::move(other.m_path);
}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
  if (this != &other) {
    Close();
    m_file = std::exchange(other.m_file, nullptr);
    m_mapping = std::exchange(other.m_mapping, nullptr);
    m_base = std::exchange(other.m_base, nullptr);
    m_size = std::exchange(other.m_size, 0);
    m_path = std::move(other.m_path);
  }
  return *this;
}

bool MappedFile::Open(const std::wstring& path) noexcept {
  Close();
  if (path.empty()) {
    return false;
  }

  // FILE_SHARE_DELETE 是硬性要求：否则导入无法原子替换正在被 mmap 的文件（4.4）。
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return false;
  }

  LARGE_INTEGER fileSize{};
  if (GetFileSizeEx(file, &fileSize) == FALSE) {
    CloseHandle(file);
    return false;
  }
  if (fileSize.QuadPart <= 0) {
    CloseHandle(file);
    return false;  // 空文件按"无数据"处理
  }
  if (static_cast<u64>(fileSize.QuadPart) > static_cast<u64>(SIZE_MAX)) {
    CloseHandle(file);
    return false;
  }

  HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
  if (mapping == nullptr) {
    CloseHandle(file);
    return false;
  }

  void* base = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
  if (base == nullptr) {
    CloseHandle(mapping);
    CloseHandle(file);
    return false;
  }

  m_file = file;
  m_mapping = mapping;
  m_base = static_cast<const u8*>(base);
  m_size = static_cast<std::size_t>(fileSize.QuadPart);
  m_path = path;
  return true;
}

void MappedFile::Close() noexcept {
  if (m_base != nullptr) {
    UnmapViewOfFile(m_base);
    m_base = nullptr;
  }
  if (m_mapping != nullptr) {
    CloseHandle(m_mapping);
    m_mapping = nullptr;
  }
  if (m_file != nullptr) {
    CloseHandle(m_file);
    m_file = nullptr;
  }
  m_size = 0;
  m_path.clear();
}

bool MappedFile::InBounds(std::size_t offset, std::size_t length) const noexcept {
  if (m_base == nullptr) {
    return false;
  }
  if (offset > m_size) {
    return false;
  }
  return length <= (m_size - offset);
}

ByteSpan MappedFile::Slice(std::size_t offset, std::size_t length) const noexcept {
  if (!InBounds(offset, length)) {
    return ByteSpan{};
  }
  return ByteSpan(m_base + offset, length);
}

StringView MappedFile::CStringAt(std::size_t offset) const noexcept {
  if (!InBounds(offset, 1)) {
    return StringView{};
  }
  const char* begin = reinterpret_cast<const char*>(m_base + offset);
  const std::size_t maxLength = m_size - offset;
  for (std::size_t i = 0; i < maxLength; ++i) {
    if (begin[i] == '\0') {
      return StringView(begin, i);
    }
  }
  return StringView{};  // 未终止 → 视为损坏
}

}  // namespace common
}  // namespace noadime
