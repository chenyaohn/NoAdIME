// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TESTS_TESTENV_H_
#define NOADIME_TESTS_TESTENV_H_

// 测试环境（架构 12.10 未单独列出，属测试支撑文件）。
//
// 职责：在测试可执行文件同级目录里生成 `dict/scheme.bin`、`dict/main.dict`、
// `data/custom_phrases.txt`，让 `Paths::Get()` 与 `EngineHost` 像"已安装"一样工作。
// 这样查询/短语/用户词频测试走的是**生产代码路径**，而不是测试专用分支。

#include <string>

#include "core/pinyin/SchemeTables.h"

namespace noadime {
namespace test {

/// 一次性初始化：编译 scheme.bin、构造样例 main.dict、建立 data 目录。
/// 返回 false 表示环境搭建失败（此时所有依赖环境的用例 SKIP）。
[[nodiscard]] bool InitEnvironment() noexcept;

[[nodiscard]] bool SchemeReady() noexcept;
[[nodiscard]] const core::SchemeTables& Scheme() noexcept;

/// 测试可执行文件目录（= `Paths::Get().installDir`）。
[[nodiscard]] const std::wstring& InstallDir() noexcept;

/// 读取 `tests/data/<name>` 原始字节（失败返回空串）。
[[nodiscard]] std::string ReadTestData(const char* name) noexcept;

/// 生成一个只含指定条目的临时 dict 文件（返回完整路径）。
/// `entries` 每项形如 `词\t拼音\t权重`（TAB 分隔，与导入格式一致）。
[[nodiscard]] std::wstring WriteTempDict(const char* fileName, const char* entries) noexcept;

}  // namespace test
}  // namespace noadime

#endif  // NOADIME_TESTS_TESTENV_H_
