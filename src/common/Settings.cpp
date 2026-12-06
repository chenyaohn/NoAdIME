// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "common/Settings.h"

#include <windows.h>

#include <algorithm>
#include <charconv>
#include <string_view>

#include "common/FileUtil.h"
#include "common/Log.h"

namespace noadime {
namespace common {
namespace {

constexpr int kMinFontPx = 12;
constexpr int kMaxFontPx = 24;
constexpr u64 kMaxSettingsBytes = 64ull * 1024ull;

bool ParseBool(std::string_view value, bool fallback) noexcept {
  if (value == "1" || value == "true" || value == "yes" || value == "on") {
    return true;
  }
  if (value == "0" || value == "false" || value == "no" || value == "off") {
    return false;
  }
  return fallback;
}

int ParseInt(std::string_view value, int fallback) noexcept {
  int parsed = 0;
  const char* first = value.data();
  const char* last = first + value.size();
  const auto result = std::from_chars(first, last, parsed);
  return result.ec == std::errc() && result.ptr == last ? parsed : fallback;
}

std::string Serialize(const InputSettings& settings) noexcept {
  std::string text;
  text.reserve(320);
  text += "# NoAdIME settings v1\n";
  text += "font_px=";
  text += std::to_string(settings.fontPx);
  text += "\nfull_pinyin=";
  text += settings.fullPinyin ? "1\n" : "0\n";
  text += "shuangpin=";
  text += settings.shuangpin ? "1\n" : "0\n";
  text += "fuzzy=";
  text += settings.fuzzy ? "1\n" : "0\n";
  text += "typo=";
  text += settings.typo ? "1\n" : "0\n";
  text += "chinese_punctuation=";
  text += settings.chinesePunctuation ? "1\n" : "0\n";
  text += "shift_toggle=";
  text += settings.shiftToggle ? "1\n" : "0\n";
  text += "start_chinese=";
  text += settings.startChinese ? "1\n" : "0\n";
  return text;
}

}  // namespace

bool InputSettings::HasValidRange() const noexcept {
  return fontPx >= kMinFontPx && fontPx <= kMaxFontPx && (fullPinyin || shuangpin);
}

void InputSettings::Normalize() noexcept {
  fontPx = std::clamp(fontPx, kMinFontPx, kMaxFontPx);
  if (!fullPinyin && !shuangpin) {
    fullPinyin = true;
  }
}

InputSettings SettingsStore::Load(const std::wstring& path) noexcept {
  InputSettings settings;
  std::string bytes;
  if (!ReadFileAtMost(path, kMaxSettingsBytes, bytes)) {
    return settings;
  }
  std::size_t position = 0;
  while (position < bytes.size()) {
    const std::size_t end = bytes.find('\n', position);
    std::string_view line(bytes.data() + position,
                          (end == std::string::npos ? bytes.size() : end) - position);
    position = end == std::string::npos ? bytes.size() : end + 1;
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    if (line.empty() || line.front() == '#') {
      continue;
    }
    const std::size_t equals = line.find('=');
    if (equals == std::string_view::npos) {
      continue;
    }
    const std::string_view key = line.substr(0, equals);
    const std::string_view value = line.substr(equals + 1);
    if (key == "font_px") {
      settings.fontPx = ParseInt(value, settings.fontPx);
    } else if (key == "full_pinyin") {
      settings.fullPinyin = ParseBool(value, settings.fullPinyin);
    } else if (key == "shuangpin") {
      settings.shuangpin = ParseBool(value, settings.shuangpin);
    } else if (key == "fuzzy") {
      settings.fuzzy = ParseBool(value, settings.fuzzy);
    } else if (key == "typo") {
      settings.typo = ParseBool(value, settings.typo);
    } else if (key == "chinese_punctuation") {
      settings.chinesePunctuation = ParseBool(value, settings.chinesePunctuation);
    } else if (key == "shift_toggle") {
      settings.shiftToggle = ParseBool(value, settings.shiftToggle);
    } else if (key == "start_chinese") {
      settings.startChinese = ParseBool(value, settings.startChinese);
    }
  }
  settings.Normalize();
  return settings;
}

bool SettingsStore::Save(const std::wstring& path, const InputSettings& settings) noexcept {
  InputSettings normalized = settings;
  normalized.Normalize();
  const std::string bytes = Serialize(normalized);
  const std::wstring tempPath = path + L"." + MakeTempName(L"settings-");
  const ByteSpan span(reinterpret_cast<const u8*>(bytes.data()), bytes.size());
  if (!WriteFileAll(tempPath, span)) {
    NA_LOG_EC(ErrorCode::PermissionDenied, "settings temp write failed", "win32",
              static_cast<long long>(::GetLastError()));
    (void)DeleteFileQuiet(tempPath);
    return false;
  }
  if (!AtomicReplace(tempPath, path)) {
    NA_LOG_EC(ErrorCode::AtomicReplaceFailed, "settings atomic replace failed", "win32",
              static_cast<long long>(::GetLastError()));
    (void)DeleteFileQuiet(tempPath);
    return false;
  }
  return true;
}

}  // namespace common
}  // namespace noadime
