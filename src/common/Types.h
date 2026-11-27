// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only,
// as published by the Free Software Foundation.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#ifndef NOADIME_COMMON_TYPES_H_
#define NOADIME_COMMON_TYPES_H_

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

namespace noadime {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

using StringView = std::string_view;
using WStringView = std::wstring_view;

/// 只读视图（等价 std::span<const T>）。所有 mmap 访问必须经由 Span 做边界检查。
template <class T>
using Span = std::span<T>;

using ByteSpan = std::span<const u8>;
using MutByteSpan = std::span<u8>;

/// 0xFFFFFFFF 作为"无效词条 ID"的哨兵值（短语候选使用）。
inline constexpr u32 kInvalidId = 0xFFFFFFFFu;

/// 0xFFFF 作为"无效音节 ID"的哨兵值（音节 0 保留为"非法"）。
inline constexpr u16 kInvalidSyllable = 0xFFFFu;

/// 显式丢弃返回值，避免 /W4 的未使用告警（语义与 [[maybe_unused]] 不同：强调"故意忽略"）。
template <class T>
inline constexpr void Ignore(T&&) noexcept {}

/// 小端 POD 读取。失败（越界）时返回 false 且不修改 out。
template <class T>
[[nodiscard]] inline bool ReadPod(ByteSpan bytes, std::size_t offset, T& out) noexcept {
  static_assert(std::is_trivially_copyable_v<T>, "ReadPod requires a trivially copyable type");
  if (offset > bytes.size() || bytes.size() - offset < sizeof(T)) {
    return false;
  }
  std::memcpy(&out, bytes.data() + offset, sizeof(T));
  return true;
}

[[nodiscard]] inline bool ReadU16(ByteSpan bytes, std::size_t offset, u16& out) noexcept {
  return ReadPod<u16>(bytes, offset, out);
}

[[nodiscard]] inline bool ReadU32(ByteSpan bytes, std::size_t offset, u32& out) noexcept {
  return ReadPod<u32>(bytes, offset, out);
}

[[nodiscard]] inline bool ReadU64(ByteSpan bytes, std::size_t offset, u64& out) noexcept {
  return ReadPod<u64>(bytes, offset, out);
}

/// 小端 POD 追加写入（构建期使用，非热路径）。
template <class T>
inline void AppendPod(std::string& out, const T& value) noexcept {
  static_assert(std::is_trivially_copyable_v<T>, "AppendPod requires a trivially copyable type");
  const char* raw = reinterpret_cast<const char*>(&value);
  out.append(raw, sizeof(T));
}

/// 把 4 字节对齐的追加（构建期写节区用）。
inline void AppendPadding(std::string& out, std::size_t alignment) noexcept {
  if (alignment == 0) {
    return;
  }
  while ((out.size() % alignment) != 0) {
    out.push_back('\0');
  }
}

inline void PatchU32(std::string& out, std::size_t offset, u32 value) noexcept {
  if (offset + sizeof(u32) > out.size()) {
    return;
  }
  std::memcpy(out.data() + offset, &value, sizeof(u32));
}

inline void PatchU64(std::string& out, std::size_t offset, u64 value) noexcept {
  if (offset + sizeof(u64) > out.size()) {
    return;
  }
  std::memcpy(out.data() + offset, &value, sizeof(u64));
}

}  // namespace noadime

#endif  // NOADIME_COMMON_TYPES_H_
