// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_TESTS_TESTFRAMEWORK_H_
#define NOADIME_TESTS_TESTFRAMEWORK_H_

// 自研微型断言框架（零第三方依赖，N-23）。
//
// 用法：
//   NA_TEST_CASE(my_case) {
//     NA_CHECK_EQ(1 + 1, 2);
//   }
// 用例自动注册；`tests/main.cpp` 统一运行并汇总退出码。

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace noadime {
namespace test {

using TestFn = void (*)();

struct TestCase {
  const char* name;
  TestFn fn;
};

inline std::vector<TestCase>& Registry() noexcept {
  static std::vector<TestCase> registry;
  return registry;
}

inline int& FailureCount() noexcept {
  static int failures = 0;
  return failures;
}

inline const char*& CurrentTestName() noexcept {
  static const char* name = "";
  return name;
}

inline void Register(const char* name, TestFn fn) {
  if (name != nullptr && fn != nullptr) {
    Registry().push_back({name, fn});
  }
}

inline void ReportFailure(const char* file, int line, const char* expression) noexcept {
  ++FailureCount();
  std::printf("  FAIL %s:%d  %s  [%s]\n", (file != nullptr) ? file : "?", line,
              (expression != nullptr) ? expression : "?", CurrentTestName());
  std::fflush(stdout);
}

inline void CheckTrue(bool condition, const char* file, int line, const char* expression) noexcept {
  if (!condition) {
    ReportFailure(file, line, expression);
  }
}

template <class A, class B>
inline void CheckEq(const A& actual, const B& expected, const char* file, int line,
                    const char* expression) noexcept {
  if (!(actual == expected)) {
    ReportFailure(file, line, expression);
  }
}

/// 打印 SKIP 并标记该用例被跳过（不记为失败）。
inline void ReportSkip(const char* reason) noexcept {
  std::printf("  SKIP %s  [%s]\n", (reason != nullptr) ? reason : "", CurrentTestName());
  std::fflush(stdout);
}

}  // namespace test
}  // namespace noadime

#define NA_TEST_CASE(fn_name)                                                          \
  static void fn_name();                                                              \
  static const bool fn_name##_registered =                                             \
      (::noadime::test::Register(#fn_name, &fn_name), true);                           \
  static void fn_name()

#define NA_CHECK(cond) ::noadime::test::CheckTrue((cond), __FILE__, __LINE__, #cond)

#define NA_CHECK_EQ(actual, expected) \
  ::noadime::test::CheckEq((actual), (expected), __FILE__, __LINE__, #actual " == " #expected)

/// 断言失败即返回（用于"后续检查都依赖该前提"的场景）。
#define NA_REQUIRE(cond)                                                    \
  do {                                                                      \
    const bool na_ok = (cond);                                              \
    ::noadime::test::CheckTrue(na_ok, __FILE__, __LINE__, #cond);           \
    if (!na_ok) {                                                           \
      return;                                                               \
    }                                                                       \
  } while (false)

#define NA_SKIP(reason)         \
  do {                          \
    ::noadime::test::ReportSkip(reason); \
    return;                     \
  } while (false)

#endif  // NOADIME_TESTS_TESTFRAMEWORK_H_
