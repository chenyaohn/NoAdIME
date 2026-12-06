// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

// `noadime-dict` 入口：子命令分派 + 退出码映射（12.6 / 6.3）。
//
// 退出码 = `ErrorCode` 的整数值：
//   0 成功 · 1 用法 · 2 文件不存在 · 3 不支持格式 · 4 用户取消 · 5 文件过大
//   6 条目过多 · 7 编码非法 · 8 拼音非法 · 9 权重非法 · 10 编译失败
//   11 原子替换失败 · 12 权限不足 · 30 词库损坏

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

#include "common/Constants.h"
#include "common/ErrorCode.h"
#include "common/FileUtil.h"
#include "common/Log.h"
#include "common/Paths.h"
#include "tools/dictc/BuildCommand.h"
#include "tools/dictc/DiagCommand.h"
#include "tools/dictc/ImportCommand.h"

namespace {

/// 本模块内静态对象地址（用于取 EXE 所在目录）。
const char kModuleAnchor = 0;

constexpr wchar_t kVersion[] = L"NoAdIME dictionary tool 1.0.2";

void PrintUsage() noexcept {
  std::fputs(
      "usage:\n"
      "  noadime-dict import <file> [--yes]\n"
      "  noadime-dict build [--sources <dir>] [--scheme <dir>] [--out <dir>] [--no-trim]\n"
      "  noadime-dict diag <dict-file> [--scheme <scheme.bin>]\n"
      "  noadime-dict version\n",
      stderr);
}

std::wstring Widen(const std::string& text) noexcept {
  if (text.empty()) {
    return std::wstring();
  }
  const int needed = ::MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
  if (needed <= 0) {
    return std::wstring();
  }
  std::wstring wide(static_cast<std::size_t>(needed - 1), L'\0');
  ::MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), needed);
  return wide;
}

/// 一个目录像不像方案目录：必须同时有 `syllables.txt` 与 `shuangpin-sogou.txt`。
/// 只判目录存在是不够的（`data/scheme` 存在但被拷空时会报出误导性的
/// `missing file: syllables.txt`）。
bool LooksLikeSchemeDir(const std::wstring& dir) {
  if (dir.empty()) {
    return false;
  }
  return noadime::FileExists(noadime::JoinPath(dir, L"syllables.txt")) &&
         noadime::FileExists(noadime::JoinPath(dir, L"shuangpin-sogou.txt"));
}

/// 从 `start` 起逐级向上找 `<dir>/data/scheme`，把每个候选路径记进 `tried`。
bool FindSchemeDirUpwards(const std::wstring& start, std::vector<std::wstring>* tried,
                          std::wstring* out) {
  std::wstring dir = start;
  for (int depth = 0; depth < 8; ++depth) {
    if (dir.empty()) {
      return false;
    }
    const std::wstring candidate =
        noadime::JoinPath(noadime::JoinPath(dir, L"data"), L"scheme");
    if (tried != nullptr) {
      tried->push_back(candidate);
    }
    if (LooksLikeSchemeDir(candidate)) {
      *out = candidate;
      return true;
    }
    const std::wstring parent = noadime::ParentDirectory(dir);
    if (parent == dir) {
      return false;
    }
    dir = parent;
  }
  return false;
}

/// 进程当前目录（用于最后一级兜底）。
std::wstring CurrentDirectory() {
  wchar_t buffer[MAX_PATH * 4] = {};
  const DWORD written = ::GetCurrentDirectoryW(MAX_PATH * 4, buffer);
  if (written == 0 || written >= MAX_PATH * 4) {
    return std::wstring();
  }
  return std::wstring(buffer);
}


/// 参数解析：`--key value` 与 `--flag`。
struct Args {
  std::vector<std::string> positional;
  std::string sourcesDir;
  std::string schemeDir;
  std::string outDir;
  bool yes = false;
  bool noTrim = false;
};

Args ParseArgs(int argc, char** argv, int start) noexcept {
  Args args;
  for (int i = start; i < argc; ++i) {
    const std::string token = (argv[i] != nullptr) ? argv[i] : "";
    if (token == "--yes") {
      args.yes = true;
    } else if (token == "--no-trim") {
      args.noTrim = true;
    } else if (token == "--sources" && i + 1 < argc) {
      args.sourcesDir = argv[++i];
    } else if (token == "--scheme" && i + 1 < argc) {
      args.schemeDir = argv[++i];
    } else if (token == "--out" && i + 1 < argc) {
      args.outDir = argv[++i];
    } else if (!token.empty()) {
      args.positional.push_back(token);
    }
  }
  return args;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  // 日志：只记错误与警告，绝不写用户输入内容（N-30）。
  const noadime::common::DataPaths& paths = noadime::common::Paths::Get();
  noadime::Logger::Instance().SetLogPath(paths.logPath);
  noadime::Logger::Instance().SetMinLevel(noadime::LogLevel::Warn);

  // wmain 的宽参转 UTF-8，统一内部处理。
  std::vector<std::string> narrow;
  narrow.reserve(static_cast<std::size_t>(argc));
  for (int i = 0; i < argc; ++i) {
    const wchar_t* wide = (argv[i] != nullptr) ? argv[i] : L"";
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    std::string text;
    if (needed > 1) {
      text.resize(static_cast<std::size_t>(needed - 1));
      ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, text.data(), needed, nullptr, nullptr);
    }
    narrow.push_back(std::move(text));
  }
  std::vector<char*> argPointers;
  argPointers.reserve(narrow.size());
  for (std::string& text : narrow) {
    argPointers.push_back(text.data());
  }

  if (argPointers.size() < 2) {
    PrintUsage();
    return static_cast<int>(noadime::ErrorCode::Usage);
  }

  const std::string command = argPointers[1];
  if (command == "version" || command == "--version" || command == "-v") {
    std::printf("%ls\n", kVersion);
    return 0;
  }

  const Args args = ParseArgs(static_cast<int>(argPointers.size()), argPointers.data(), 2);

  if (command == "import") {
    if (args.positional.empty()) {
      PrintUsage();
      return static_cast<int>(noadime::ErrorCode::Usage);
    }
    return noadime::tools::ImportCommand::Run(Widen(args.positional[0]), args.yes);
  }

  if (command == "build") {
    noadime::tools::BuildCommand::Options options;
    const std::wstring moduleDir = noadime::Paths::ModuleDir(&kModuleAnchor);

    // `--scheme` 解析顺序（缺省值不再盲目拼 `moduleDir\..\data\scheme`：
    // 从 `build\x64-env2\Release\` 启动时会指向不存在的路径，最终报
    // `missing file: syllables.txt`，完全指错了方向）：
    //   ① `--scheme` 显式指定（必须是真方案目录）
    //   ② exe 同级 `data\scheme`（安装后的布局）
    //   ③ 从 `--sources`（缺省 exe 同级）逐级向上找 `data\scheme`
    //   ④ 当前工作目录下 `data\scheme`
    // 全找不到时把**试过的每个路径**都打印出来，不做猜测。
    std::vector<std::wstring> triedScheme;
    std::wstring schemeDir;
    if (!args.schemeDir.empty()) {
      schemeDir = Widen(args.schemeDir);
      triedScheme.push_back(schemeDir);
      if (!LooksLikeSchemeDir(schemeDir)) {
        schemeDir.clear();
      }
    }
    if (schemeDir.empty()) {
      const std::wstring besideExe = noadime::JoinPath(moduleDir, L"data\\scheme");
      triedScheme.push_back(besideExe);
      if (LooksLikeSchemeDir(besideExe)) {
        schemeDir = besideExe;
      }
    }
    if (schemeDir.empty()) {
      const std::wstring sourcesRoot =
          args.sourcesDir.empty() ? moduleDir : Widen(args.sourcesDir);
      std::wstring found;
      if (FindSchemeDirUpwards(sourcesRoot, &triedScheme, &found)) {
        schemeDir = found;
      }
    }
    if (schemeDir.empty()) {
      const std::wstring cwd = CurrentDirectory();
      if (!cwd.empty()) {
        const std::wstring candidate = noadime::JoinPath(cwd, L"data\\scheme");
        triedScheme.push_back(candidate);
        if (LooksLikeSchemeDir(candidate)) {
          schemeDir = candidate;
        }
      }
    }
    if (schemeDir.empty()) {
      std::fprintf(stderr, "error: cannot locate the scheme directory (data/scheme). Tried:\n");
      for (const std::wstring& candidate : triedScheme) {
        std::fprintf(stderr, "       %ls\n", candidate.c_str());
      }
      std::fprintf(stderr, "       pass --scheme <dir> to point at it explicitly\n");
      return static_cast<int>(noadime::ErrorCode::FileNotFound);
    }

    options.schemeDir = schemeDir;
    options.sourcesFile = args.sourcesDir.empty()
                              ? noadime::JoinPath(moduleDir, L"..\\data\\dict\\sources.txt")
                              : noadime::JoinPath(Widen(args.sourcesDir), L"sources.txt");
    options.outDir = args.outDir.empty() ? noadime::JoinPath(moduleDir, L"..\\build\\dict")
                                        : Widen(args.outDir);
    options.noTrim = true;  // A2：默认不裁；`--no-trim` 仅作显式声明
    static_cast<void>(args.noTrim);
    return noadime::tools::BuildCommand::Run(options);
  }

  if (command == "diag") {
    if (args.positional.empty()) {
      PrintUsage();
      return static_cast<int>(noadime::ErrorCode::Usage);
    }
    const std::wstring schemePath =
        args.schemeDir.empty() ? paths.schemeBin : Widen(args.schemeDir);
    return noadime::tools::DiagCommand::Run(Widen(args.positional[0]), schemePath);
  }

  PrintUsage();
  return static_cast<int>(noadime::ErrorCode::Usage);
}
