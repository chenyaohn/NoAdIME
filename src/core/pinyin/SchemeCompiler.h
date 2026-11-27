// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_SCHEMECOMPILER_H_
#define NOADIME_CORE_SCHEMECOMPILER_H_

#include <string>
#include <vector>

#include "common/Types.h"

namespace noadime {
namespace core {

/// `data/scheme/*.txt` 的解析产物（构建期输入）。
struct SchemeSource {
  struct Split {
    std::string syllable;
    std::string initial;
    std::string final;
  };
  struct FuzzyRule {
    std::string from;
    std::string to;
  };
  struct KeyMap {
    std::string text;
    char key = '\0';
  };
  struct ZeroInitial {
    std::string syllable;
    std::string keys;  // 恰好 2 个字符
  };

  std::vector<std::string> syllables;  // 合法音节（小写，a-z）
  std::vector<Split> splits;           // 音节 → (声母, 韵母)
  std::vector<FuzzyRule> fuzzyRules;   // 7 组固定规则的声明式源
  std::vector<KeyMap> initialKeys;     // 声母 → 键
  std::vector<KeyMap> finalKeys;       // 韵母 → 键
  std::vector<ZeroInitial> zeroInitial;  // 零声母音节 → 双键
};

/// 构建期把方案源编译成 `scheme.bin`（ARCHITECTURE 4.6 / 13.3 / T02-S1）。
///
/// 关键约束（A1）：键位只来自 `shuangpin-sogou.txt`，本类不含任何键位字面量；
/// 编译结果对非法键组合填 0。
class SchemeCompiler {
 public:
  /// 从 `<schemeDir>` 读取 syllables.txt / syllable-split.txt / fuzzy-rules.txt /
  /// shuangpin-sogou.txt，解析为 SchemeSource。失败时 `error` 给出文件:行:原因。
  [[nodiscard]] static bool LoadSource(const std::wstring& schemeDir, SchemeSource& out,
                                       std::string& error) noexcept;

  /// 把 SchemeSource 编译为 scheme.bin 字节流。任何音节无法落表 → 失败并定位。
  [[nodiscard]] static bool Build(const SchemeSource& source, std::string& binary,
                                  std::string& error) noexcept;

  /// 便捷：LoadSource + Build + 写文件。
  [[nodiscard]] static bool CompileToFile(const std::wstring& schemeDir,
                                          const std::wstring& outputPath,
                                          std::string& error) noexcept;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_SCHEMECOMPILER_H_
