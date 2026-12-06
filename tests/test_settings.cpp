// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include <string>

#include <windows.h>

#include "TestFramework.h"
#include "TestEnv.h"
#include "common/FileUtil.h"
#include "common/Paths.h"
#include "common/Settings.h"
#include "tsf/KeyHandler.h"

namespace {

std::wstring SettingsTestPath() {
  return noadime::JoinPath(noadime::JoinPath(noadime::test::InstallDir(), L"tmp"),
                           noadime::MakeTempName(L"noadime-settings-") + L".ini");
}

}  // namespace

NA_TEST_CASE(settings_roundtrip) {
  const std::wstring path = SettingsTestPath();
  noadime::InputSettings expected;
  expected.fontPx = 19;
  expected.fullPinyin = false;
  expected.shuangpin = true;
  expected.fuzzy = false;
  expected.typo = false;
  expected.chinesePunctuation = false;
  expected.shiftToggle = false;
  expected.startChinese = false;

  NA_REQUIRE(expected.HasValidRange());
  NA_REQUIRE(noadime::SettingsStore::Save(path, expected));
  const noadime::InputSettings actual = noadime::SettingsStore::Load(path);
  (void)noadime::DeleteFileQuiet(path);

  NA_CHECK_EQ(actual.fontPx, 19);
  NA_CHECK_EQ(static_cast<int>(actual.fullPinyin), 0);
  NA_CHECK_EQ(static_cast<int>(actual.shuangpin), 1);
  NA_CHECK_EQ(static_cast<int>(actual.fuzzy), 0);
  NA_CHECK_EQ(static_cast<int>(actual.typo), 0);
  NA_CHECK_EQ(static_cast<int>(actual.chinesePunctuation), 0);
  NA_CHECK_EQ(static_cast<int>(actual.shiftToggle), 0);
  NA_CHECK_EQ(static_cast<int>(actual.startChinese), 0);
}

NA_TEST_CASE(settings_normalize_invalid_ranges) {
  noadime::InputSettings settings;
  settings.fontPx = 100;
  settings.fullPinyin = false;
  settings.shuangpin = false;
  NA_REQUIRE(!settings.HasValidRange());
  settings.Normalize();
  NA_CHECK_EQ(settings.fontPx, 24);
  NA_CHECK(settings.fullPinyin);
  NA_CHECK(!settings.shuangpin);
}

NA_TEST_CASE(settings_missing_file_uses_defaults) {
  const std::wstring path = SettingsTestPath();
  const noadime::InputSettings settings = noadime::SettingsStore::Load(path);
  NA_CHECK_EQ(settings.fontPx, noadime::InputSettings{}.fontPx);
  NA_CHECK(settings.fullPinyin);
  NA_CHECK(settings.shuangpin);
}

NA_TEST_CASE(keysink_punctuation_setting_disables_conversion) {
  noadime::tsf::KeyInput input;
  input.vk = static_cast<noadime::u32>(VK_OEM_PERIOD);
  noadime::tsf::KeyState state;
  state.chineseMode = true;
  state.chinesePunctuation = false;
  NA_CHECK(noadime::tsf::KeyHandler::Decide(input, state) ==
           noadime::tsf::KeyAction::Pass);
}

NA_TEST_CASE(keysink_disabled_shuangpin_releases_semicolon) {
  noadime::tsf::KeyInput input;
  input.vk = VK_OEM_1;
  noadime::tsf::KeyState state;
  state.chineseMode = true;
  state.shuangpinEnabled = false;
  state.scheme = &noadime::test::Scheme();
  NA_CHECK(noadime::tsf::KeyHandler::Decide(input, state) ==
           noadime::tsf::KeyAction::PunctConvert);
}
