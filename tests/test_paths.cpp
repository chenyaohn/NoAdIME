// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 路径判定（Q-7 / 9.1）：安装目录可写 → 就地；不可写 → %LOCALAPPDATA%；再不行 → 内存模式。

#include <string>

#include "TestEnv.h"
#include "TestFramework.h"
#include "common/FileUtil.h"
#include "common/Paths.h"

using noadime::common::DataPaths;
using noadime::common::Paths;

NA_TEST_CASE(paths_writable_install_dir_is_used_directly) {
  const std::wstring dir = noadime::JoinPath(noadime::test::InstallDir(), L"tmp\\writable");
  NA_REQUIRE(noadime::EnsureDirectory(dir));
  NA_REQUIRE(noadime::IsDirectoryWritable(dir));

  const DataPaths paths = Paths::Resolve(dir, noadime::test::InstallDir(), L"");
  NA_CHECK_EQ(paths.installDir, dir);
  NA_CHECK_EQ(paths.dataRoot, dir);
  NA_CHECK_EQ(paths.fallback, false);
  NA_CHECK_EQ(paths.memoryOnly, false);
  // 词库固定在安装目录下，不随 dataRoot 走。
  NA_CHECK(paths.mainDict.find(L"dict") != std::wstring::npos);
}

NA_TEST_CASE(paths_unwritable_install_dir_falls_back_to_localappdata) {
  // 用一个不存在且无法创建的盘符作为"不可写安装目录"。
  const std::wstring bogusInstall = L"Z:\\NoAdIME-Does-Not-Exist";
  const std::wstring fallbackRoot =
      noadime::JoinPath(noadime::test::InstallDir(), L"tmp\\localappdata");
  NA_REQUIRE(noadime::EnsureDirectory(fallbackRoot));

  const DataPaths paths = Paths::Resolve(bogusInstall, fallbackRoot, L"");
  NA_CHECK_EQ(paths.fallback, true);
  NA_CHECK_EQ(paths.memoryOnly, false);
  NA_CHECK_EQ(paths.dataRoot, noadime::JoinPath(fallbackRoot, L"NoAdIME"));
  // 安装目录仍是用户选的目录（只读词库从那里读）。
  NA_CHECK_EQ(paths.installDir, bogusInstall);
}

NA_TEST_CASE(paths_memory_only_when_everything_fails) {
  const std::wstring bogusInstall = L"Z:\\NoAdIME-Does-Not-Exist";
  const std::wstring bogusFallback = L"Z:\\NoAdIME-LocalAppData-Missing";
  const std::wstring bogusTemp = L"Z:\\NoAdIME-Temp-Missing";
  const DataPaths paths = Paths::Resolve(bogusInstall, bogusFallback, bogusTemp);
  // 三级都失败 → 内存模式，且绝不崩溃（输入仍可用，只是不持久化）。
  NA_CHECK_EQ(paths.memoryOnly, true);
}

NA_TEST_CASE(paths_join_and_parent_helpers) {
  NA_CHECK_EQ(noadime::JoinPath(L"C:\\a", L"b"), std::wstring(L"C:\\a\\b"));
  NA_CHECK_EQ(noadime::JoinPath(L"C:\\a\\", L"b"), std::wstring(L"C:\\a\\b"));
  NA_CHECK_EQ(noadime::ParentDirectory(L"C:\\a\\b\\c.dict"), std::wstring(L"C:\\a\\b"));
  NA_CHECK_EQ(noadime::FileNamePart(L"C:\\a\\b\\c.dict"), std::wstring(L"c.dict"));
  NA_CHECK_EQ(noadime::LowerExtension(L"C:\\a\\B.YAML"), std::wstring(L".yaml"));
}
