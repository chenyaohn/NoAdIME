// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include <windows.h>

#include "TestFramework.h"
#include "common/Settings.h"
#include "ui/CandidateWindow.h"

NA_TEST_CASE(candidate_window_measures_visible_text) {
  noadime::ui::CandidateWindow window;
  NA_REQUIRE(window.Create(::GetModuleHandleW(nullptr)));

  noadime::core::CandidateList list;
  noadime::core::Candidate candidate;
  candidate.text = "\xE4\xBD\xA0\xE5\xA5\xBD";  // UTF-8「你好」
  candidate.textLen = 6;
  candidate.textHash = 1;
  candidate.effWeight = 100;
  list.Add(candidate);
  list.RankAndTruncate();

  noadime::InputSettings settings;
  window.Show(list, 0, 0, POINT{120, 120}, true, settings);
  const RECT bounds = window.Bounds();
  NA_CHECK(window.IsVisible());
  NA_CHECK(bounds.right - bounds.left > 50);
  NA_CHECK(bounds.bottom - bounds.top >= 20);
  window.Destroy();
}

NA_TEST_CASE(candidate_window_correction_tier_keeps_standard_width) {
  noadime::ui::CandidateWindow window;
  NA_REQUIRE(window.Create(::GetModuleHandleW(nullptr)));

  auto makeList = [](noadime::core::Tier tier) {
    noadime::core::CandidateList list;
    noadime::core::Candidate candidate;
    candidate.text = "\xE4\xBD\xA0\xE5\xA5\xBD";  // UTF-8「你好」
    candidate.textLen = 6;
    candidate.textHash = 1;
    candidate.effWeight = 100;
    candidate.tier = tier;
    list.Add(candidate);
    list.RankAndTruncate();
    return list;
  };

  const noadime::core::CandidateList exact = makeList(noadime::core::Tier::Exact);
  const noadime::core::CandidateList typo = makeList(noadime::core::Tier::Typo);
  noadime::InputSettings settings;

  window.Show(exact, 0, 0, POINT{120, 120}, true, settings);
  const RECT exactBounds = window.Bounds();
  window.Show(typo, 0, 0, POINT{120, 120}, true, settings);
  const RECT typoBounds = window.Bounds();

  NA_CHECK_EQ(exactBounds.right - exactBounds.left, typoBounds.right - typoBounds.left);
  NA_CHECK_EQ(exactBounds.bottom - exactBounds.top, typoBounds.bottom - typoBounds.top);
  window.Destroy();
}
