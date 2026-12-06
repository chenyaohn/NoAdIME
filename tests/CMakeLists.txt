# SPDX-License-Identifier: GPL-3.0-only
#
# NoAdIME - Windows 10/11 本地中英文输入法（TSF）
# Copyright (C) 2026 NoAdIME contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 3 only.
# See LICENSE for the full text.

# 自研测试运行器（零第三方依赖）。
add_executable(noadime-tests
  main.cpp
  TestEnv.cpp
  test_format.cpp
  test_query.cpp
  test_fuzzy.cpp
  test_shuangpin.cpp
  test_import.cpp
  test_userfreq.cpp
  test_phrase.cpp
  test_keysink.cpp
  test_paths.cpp
  test_settings.cpp
  test_candidate_window.cpp
  # QA 阶段一对抗性补测（docs/qa-report-phase1.md §4）：五分支边界矩阵、
  # 双拼 `ing` 与分号交互、D11 双路径键集与去重/排序、无堆分配、长度边界。
  test_qa_adversarial.cpp
  # Round 2-B：数字选词的页/槽换算纯函数契约（PageMath.h）。
  # 该文件在 PageMath.h 落地前故意未接入构建（编不过的用例不能证明任何事）。
  test_qa_pagemath.cpp
  # 按键决策是纯函数，直接编进测试（不引入 TSF DLL 的注册与 COM 依赖）。
  "${CMAKE_SOURCE_DIR}/src/tsf/KeyHandler.cpp"
  # 导入流水线的工具源码同样直接编入（避免为测试单独建一个库而破坏"唯一实现"）。
  "${CMAKE_SOURCE_DIR}/src/tools/dictc/AtomicReplace.cpp"
  "${CMAKE_SOURCE_DIR}/src/tools/dictc/parsers/PlainTextParser.cpp"
  "${CMAKE_SOURCE_DIR}/src/tools/dictc/parsers/RimeYamlParser.cpp"
  "${CMAKE_SOURCE_DIR}/src/tools/dictc/parsers/ParserRegistry.cpp"
)

target_include_directories(noadime-tests PRIVATE
  "${CMAKE_SOURCE_DIR}/src"
  "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(noadime-tests PRIVATE
  noadime::ui
  noadime::common
  user32
)

target_compile_definitions(noadime-tests PRIVATE
  NA_TEST_SCHEME_DIR="${CMAKE_SOURCE_DIR}/data/scheme"
  NA_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

set_target_properties(noadime-tests PROPERTIES
  OUTPUT_NAME "noadime-tests-${NA_ARCH}"
  SUBSYSTEM CONSOLE
)

add_test(NAME noadime-unit-tests COMMAND noadime-tests)
