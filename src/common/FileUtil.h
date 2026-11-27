// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_FILEUTIL_H_
#define NOADIME_COMMON_FILEUTIL_H_

#include <string>

#include "common/Types.h"

namespace noadime {
namespace common {

/// CRC-32（IEEE 802.3，多项式 0xEDB88320），词典头/尾校验与自检使用。
/// `seed` 传入 0 表示标准初始值（内部 xor 0xFFFFFFFF 起算）。
[[nodiscard]] u32 Crc32(const void* data, std::size_t length, u32 seed = 0) noexcept;

/// 文件是否存在（含目录判定分离：`IsDirectory`）。
[[nodiscard]] bool FileExists(const std::wstring& path) noexcept;
[[nodiscard]] bool DirectoryExists(const std::wstring& path) noexcept;

/// 文件字节数；不存在返回 0。
[[nodiscard]] u64 FileSize(const std::wstring& path) noexcept;

/// 读整个文件到内存（有上限；超限返回 FileTooLarge 语义：返回 false 且 `tooLarge` 置位）。
[[nodiscard]] bool ReadFileAtMost(const std::wstring& path, u64 maxBytes, std::string& out,
                                  bool* tooLarge = nullptr) noexcept;

/// 写整个文件（创建/覆盖，写透）。
[[nodiscard]] bool WriteFileAll(const std::wstring& path, ByteSpan bytes) noexcept;

/// 递归创建目录（已存在视为成功）。
[[nodiscard]] bool EnsureDirectory(const std::wstring& path) noexcept;

/// 目录可写探测：在目录内创建并删除 `<dir>\.wtest-<pid>`（Q-7 唯一判定）。
[[nodiscard]] bool IsDirectoryWritable(const std::wstring& path) noexcept;

/// 同卷单文件原子替换（MoveFileEx REPLACE_EXISTING + 重试，U2）。
[[nodiscard]] bool AtomicReplace(const std::wstring& tempPath,
                                const std::wstring& targetPath) noexcept;

/// 删除文件（不存在视为成功）。
[[nodiscard]] bool DeleteFileQuiet(const std::wstring& path) noexcept;

/// 生成 `<prefix><pid>-<counter>` 形式的临时名（不含目录）。
[[nodiscard]] std::wstring MakeTempName(const wchar_t* prefix) noexcept;

/// 取文件名的父目录（不含尾部反斜杠；根目录返回 `C:` 形式）。
[[nodiscard]] std::wstring ParentDirectory(const std::wstring& path) noexcept;

/// 取文件名部分。
[[nodiscard]] std::wstring FileNamePart(const std::wstring& path) noexcept;

/// 拼接路径（`base` 尾部反斜杠会被规范化）。
[[nodiscard]] std::wstring JoinPath(const std::wstring& base, const std::wstring& child) noexcept;

/// 小写扩展名（含点，如 `.yaml`）。
[[nodiscard]] std::wstring LowerExtension(const std::wstring& path) noexcept;

}  // namespace common

using common::AtomicReplace;
using common::Crc32;
using common::DeleteFileQuiet;
using common::DirectoryExists;
using common::EnsureDirectory;
using common::FileExists;
using common::FileNamePart;
using common::FileSize;
using common::IsDirectoryWritable;
using common::JoinPath;
using common::LowerExtension;
using common::MakeTempName;
using common::ParentDirectory;
using common::ReadFileAtMost;
using common::WriteFileAll;

}  // namespace noadime

#endif  // NOADIME_COMMON_FILEUTIL_H_
