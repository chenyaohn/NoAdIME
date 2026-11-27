// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// 测试入口（12.10）：初始化环境 → 运行全部已注册用例 → 汇总退出码。
//
// 可选参数 `argv[1]`：名字子串过滤（QA 排查用）。不带参数时行为与原来完全一致，
// 跑全部已注册用例。

#include <cstdio>
#include <cstring>

#include "TestEnv.h"
#include "TestFramework.h"

int main(int argc, char** argv) {
  std::printf("NoAdIME unit tests\n");
  std::printf("==================\n");

  const char* filter = (argc > 1) ? argv[1] : nullptr;
  if (filter != nullptr) {
    std::printf("filter: \"%s\" (only matching case names run)\n", filter);
  }

  const bool envReady = noadime::test::InitEnvironment();
  std::printf("environment: %s\n", envReady ? "ready" : "degraded (dependency tests will SKIP)");
  std::printf("cases registered: %zu\n\n", noadime::test::Registry().size());

  int executed = 0;
  for (const noadime::test::TestCase& testCase : noadime::test::Registry()) {
    if (filter != nullptr && std::strstr(testCase.name, filter) == nullptr) {
      continue;
    }
    noadime::test::CurrentTestName() = testCase.name;
    const int before = noadime::test::FailureCount();
    std::printf("[ RUN  ] %s\n", testCase.name);
    testCase.fn();
    const int after = noadime::test::FailureCount();
    std::printf("[ %s ] %s\n", (after == before) ? " OK " : "FAIL", testCase.name);
    ++executed;
  }

  const int failures = noadime::test::FailureCount();
  std::printf("\n%d case(s) executed, %d failed check(s)\n", executed, failures);
  if (failures == 0) {
    std::printf("RESULT: PASS\n");
    return 0;
  }
  std::printf("RESULT: FAIL\n");
  return 1;
}
