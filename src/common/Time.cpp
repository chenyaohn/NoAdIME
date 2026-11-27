// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "common/Time.h"

#include <windows.h>

#include <cstdio>

namespace noadime {
namespace common {
namespace {

/// Unix 纪元与 FILETIME 纪元之间的毫秒差（1601-01-01 → 1970-01-01）。
constexpr u64 kFileTimeToUnixMs = 11644473600000ull;

}  // namespace

u64 NowUnixMs() noexcept {
  FILETIME ft{};
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER value{};
  value.LowPart = ft.dwLowDateTime;
  value.HighPart = ft.dwHighDateTime;
  const u64 fileTimeMs = value.QuadPart / 10000ull;  // 100ns → ms
  return fileTimeMs >= kFileTimeToUnixMs ? fileTimeMs - kFileTimeToUnixMs : 0ull;
}

u64 NowMonotonicMs() noexcept {
  return static_cast<u64>(GetTickCount64());
}

std::wstring FormatTimestampUtc(u64 unixMs) noexcept {
  const u64 fileTimeMs = unixMs + kFileTimeToUnixMs;
  ULARGE_INTEGER value{};
  value.QuadPart = fileTimeMs * 10000ull;  // ms → 100ns
  FILETIME ft{};
  ft.dwLowDateTime = value.LowPart;
  ft.dwHighDateTime = value.HighPart;

  SYSTEMTIME st{};
  if (FileTimeToSystemTime(&ft, &st) == FALSE) {
    return L"1970-01-01T00:00:00.000Z";
  }

  wchar_t buffer[40]{};
  _snwprintf_s(buffer, _countof(buffer), _TRUNCATE, L"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",
               static_cast<unsigned>(st.wYear), static_cast<unsigned>(st.wMonth),
               static_cast<unsigned>(st.wDay), static_cast<unsigned>(st.wHour),
               static_cast<unsigned>(st.wMinute), static_cast<unsigned>(st.wSecond),
               static_cast<unsigned>(st.wMilliseconds));
  return std::wstring(buffer);
}

}  // namespace common
}  // namespace noadime
