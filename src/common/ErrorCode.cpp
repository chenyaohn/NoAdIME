// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "common/ErrorCode.h"

namespace noadime {
namespace common {
namespace {

struct CodeEntry {
  ErrorCode code;
  const wchar_t* text;
  const char* name;
};

// 文案唯一来源：CLI、安装器与日志都从这里取，避免各处各写一份。
constexpr CodeEntry kEntries[] = {
    {ErrorCode::Ok, L"成功", "ok"},
    {ErrorCode::Usage, L"命令行用法错误", "usage"},
    {ErrorCode::FileNotFound, L"文件不存在或不可读", "file not found"},
    {ErrorCode::UnsupportedFormat, L"暂不支持该词库格式（.scel 不支持）", "unsupported format"},
    {ErrorCode::ConfirmRequired, L"需要交互确认（非交互环境请加 --yes）", "confirm required"},
    {ErrorCode::FileTooLarge, L"文件超过 100 MB 上限", "file too large"},
    {ErrorCode::TooManyEntries, L"条目超过 200 万上限", "too many entries"},
    {ErrorCode::BadEncoding, L"编码非法（UTF-8 校验失败）", "bad encoding"},
    {ErrorCode::BadPinyin, L"拼音非法（无法被音节表完全分段）", "bad pinyin"},
    {ErrorCode::BadWeight, L"权重非法（非数或越界）", "bad weight"},
    {ErrorCode::CompileFailed, L"编译或自检失败", "compile failed"},
    {ErrorCode::AtomicReplaceFailed, L"原子替换失败（原文件未改动）", "atomic replace failed"},
    {ErrorCode::PermissionDenied, L"权限不足或路径不可写", "permission denied"},
    {ErrorCode::InstallBadPath, L"安装路径被拒绝", "install bad path"},
    {ErrorCode::InstallRegisterFailed, L"注册失败（已回滚）", "install register failed"},
    {ErrorCode::InstallNoAdmin, L"缺少管理员权限", "install no admin"},
    {ErrorCode::InstallFileOpFailed, L"文件复制/提交失败（已回滚）", "install file op failed"},
    {ErrorCode::DictCorrupt, L"词库损坏（已降级为空候选）", "dict corrupt"},
    {ErrorCode::PhraseCorrupt, L"短语文件损坏（保留上一份可用配置）", "phrase corrupt"},
    {ErrorCode::UserFreqCorrupt, L"用户词频损坏（排序已降级）", "userfreq corrupt"},
    {ErrorCode::Oom, L"内存不足（已降级为空候选）", "out of memory"},
    {ErrorCode::CompositionFailed,
     L"文本组合失败（本次按键已降级，宿主内容未改变）",
     "composition failed"},
};

constexpr const wchar_t* kUnknownText = L"未知错误";
constexpr const char* kUnknownName = "unknown";

}  // namespace

bool IsVisibleError(ErrorCode code) noexcept {
  const int value = static_cast<int>(code);
  return value >= 1 && value <= 23;
}

bool IsSilentError(ErrorCode code) noexcept {
  const int value = static_cast<int>(code);
  return value >= 30 && value <= 34;
}

const wchar_t* ErrorCodeText(ErrorCode code) noexcept {
  for (const CodeEntry& entry : kEntries) {
    if (entry.code == code) {
      return entry.text;
    }
  }
  return kUnknownText;
}

const char* ErrorCodeName(ErrorCode code) noexcept {
  for (const CodeEntry& entry : kEntries) {
    if (entry.code == code) {
      return entry.name;
    }
  }
  return kUnknownName;
}

}  // namespace common
}  // namespace noadime
