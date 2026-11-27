// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tools/dictc/parsers/PlainTextParser.h"

#include <cstdio>

#include "common/FileUtil.h"
#include "common/Utf.h"

namespace noadime {
namespace tools {
namespace {

/// 全角空格 U+3000 的 UTF-8 编码。
constexpr char kFullWidthSpace[] = "\xE3\x80\x80";

/// 单行最多 token 数（空白分隔模式下拼音音节会被逐个 token 化，真实词条远小于此）。
constexpr int kMaxLineTokens = 32;

/// 去掉行尾 `\r`（CRLF）。
StringView TrimCr(StringView line) noexcept {
  if (!line.empty() && line.back() == '\r') {
    line.remove_suffix(1);
  }
  return line;
}

/// 去掉字段两端的半角空格与 TAB（Rime 词典常见行尾空格）。
StringView TrimField(StringView text) noexcept {
  std::size_t begin = 0;
  std::size_t end = text.size();
  while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) {
    ++begin;
  }
  while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) {
    --end;
  }
  return text.substr(begin, end - begin);
}

bool IsAsciiDigits(StringView text) noexcept {
  if (text.empty()) {
    return false;
  }
  for (const char ch : text) {
    if (ch < '0' || ch > '9') {
      return false;
    }
  }
  return true;
}

void SetError(core::ParseError* error, u32 lineNumber, ErrorCode code,
              const char* detail) noexcept {
  if (error == nullptr) {
    return;
  }
  error->line = lineNumber;
  error->column = 1;
  error->code = code;
  error->detail = detail;
}

/// TAB 切分：本行含 TAB 时的**唯一**分隔符，空格全部留在字段内。
int SplitByTab(StringView line, StringView* fields, int maxFields, u32 lineNumber,
               core::ParseError* error) noexcept {
  int count = 0;
  std::size_t position = 0;
  std::size_t restStart = StringView::npos;
  while (position <= line.size()) {
    const std::size_t tab = line.find('\t', position);
    const std::size_t end = (tab == StringView::npos) ? line.size() : tab;
    const StringView field = TrimField(line.substr(position, end - position));
    // 行尾注释：字段位置出现 `#` 且不是首字段 → 其后全部是注释。
    if (count > 0 && !field.empty() && field.front() == '#') {
      break;
    }
    if (count >= maxFields) {
      restStart = position;
      break;
    }
    fields[count++] = field;
    if (tab == StringView::npos) {
      break;
    }
    position = tab + 1;
  }
  // 去掉尾部空字段（`词条\tci tiao\t` 这种行尾 TAB 不构成权重列）。
  while (count > 1 && fields[count - 1].empty()) {
    --count;
  }
  // 到顶后剩余内容不许静默丢弃：静默丢弃会让权重列无声消失。
  if (restStart != StringView::npos) {
    const StringView rest = TrimField(line.substr(restStart));
    if (!rest.empty() && rest.front() != '#') {
      char detail[192] = {};
      std::snprintf(detail, sizeof(detail),
                    "too many fields: max %d columns (word, pinyin, weight), remaining: \"%.*s\"",
                    maxFields, static_cast<int>(rest.size() > 64 ? 64 : rest.size()), rest.data());
      SetError(error, lineNumber, ErrorCode::UnsupportedFormat, detail);
      return -1;
    }
  }
  return count;
}

/// 空白切分：本行无 TAB 时的回退路径。
///
/// 从右往左判定：末 token 为纯数字 → 权重；首 token → 词；中间 token 拼成拼音
/// （音节用空格分隔，这里取首末 token 之间的**连续切片**，中间空格由
/// `DictValidator::NormalizePinyin` 统一剥离）。这样 `词 拼音 权重`、
/// `词 拼音`、`词 ni hao 100` 三种写法都对。
int SplitByWhitespace(StringView line, StringView* fields, int maxFields, u32 lineNumber,
                      core::ParseError* error) noexcept {
  StringView tokens[kMaxLineTokens];
  int count = 0;
  std::size_t position = 0;
  while (position < line.size()) {
    std::size_t advance = 0;
    while (position < line.size() && IsFieldSeparatorAt(line, position, &advance)) {
      position += advance;
    }
    if (position >= line.size()) {
      break;
    }
    if (line[position] == '#') {
      break;  // 行尾注释
    }
    const std::size_t start = position;
    while (position < line.size() && !IsFieldSeparatorAt(line, position, &advance)) {
      ++position;
    }
    if (count >= kMaxLineTokens) {
      char detail[96] = {};
      std::snprintf(detail, sizeof(detail), "too many whitespace tokens: max %d", kMaxLineTokens);
      SetError(error, lineNumber, ErrorCode::UnsupportedFormat, detail);
      return -1;
    }
    tokens[count++] = line.substr(start, position - start);
  }

  if (count < 2) {
    SetError(error, lineNumber, ErrorCode::BadEncoding,
             "expected at least 2 fields (word, pinyin)");
    return -1;
  }
  if (maxFields < 2) {
    return 0;
  }

  int weightIndex = -1;
  if (count >= 3 && IsAsciiDigits(tokens[count - 1])) {
    weightIndex = count - 1;
  }
  const int pinyinEnd = (weightIndex >= 0) ? weightIndex - 1 : count - 1;

  fields[0] = tokens[0];
  const std::size_t pinyinBegin =
      static_cast<std::size_t>(tokens[1].data() - line.data());
  const std::size_t pinyinLast =
      static_cast<std::size_t>(tokens[pinyinEnd].data() - line.data());
  fields[1] = line.substr(pinyinBegin, pinyinLast + tokens[pinyinEnd].size() - pinyinBegin);

  int outCount = 2;
  if (weightIndex >= 0 && maxFields >= 3) {
    fields[2] = tokens[weightIndex];
    outCount = 3;
  }
  return outCount;
}

}  // namespace

bool IsFieldSeparatorAt(StringView line, std::size_t index, std::size_t* advance) noexcept {
  if (index >= line.size()) {
    return false;
  }
  const char ch = line[index];
  if (ch == ' ' || ch == '\t') {
    if (advance != nullptr) {
      *advance = 1;
    }
    return true;
  }
  if (ch == kFullWidthSpace[0] && line.size() - index >= 3 &&
      line.compare(index, 3, kFullWidthSpace) == 0) {
    if (advance != nullptr) {
      *advance = 3;
    }
    return true;
  }
  return false;
}

int SplitEntryLine(StringView line, FieldSeparator mode, StringView* fields, int maxFields,
                   u32 lineNumber, core::ParseError* error) noexcept {
  if (fields == nullptr || maxFields <= 0) {
    return 0;
  }
  line = TrimCr(line);
  // 注释与空行。
  std::size_t probe = 0;
  while (probe < line.size() && (line[probe] == ' ' || line[probe] == '\t')) {
    ++probe;
  }
  if (probe >= line.size()) {
    return 0;
  }
  if (line[probe] == '#' || (line[probe] == '/' && probe + 1 < line.size() &&
                             line[probe + 1] == '/')) {
    return 0;
  }

  // ★ 字段边界契约（ARCHITECTURE 4.7）：一行里只要出现 TAB，本行的字段分隔符就只有 TAB。
  //   空格必须留在字段内 —— Rime 词典的拼音列用空格分音节（`a a` = 音节 a + a）。
  //   把 `' '` 与 `'\t'` 同时当分隔符会把 `哈哈哈哈\ta a\t27365` 切成
  //   [`哈哈哈哈`, `a`, `a`]，权重 27365 被顶掉，随后 ParseWeight("a") 报错。
  const bool tabSeparated = line.find('\t') != StringView::npos;
  if (tabSeparated) {
    return SplitByTab(line, fields, maxFields, lineNumber, error);
  }

  // 整行没有任何空白分隔符 → "只有词、没有拼音"的单字段行。
  // 上游 rime-ice 的「叠字 / 号码」段落就是这样（`两个火`、`两个一`… 没有拼音列）。
  // 这类词无法被输入法索引，交给调用方计数后跳过；**不当作格式错误**：
  // 判成错误会让整个 others.dict.yaml 构建失败。
  std::size_t firstSeparator = StringView::npos;
  for (std::size_t i = 0; i < line.size(); ++i) {
    std::size_t advance = 0;
    if (IsFieldSeparatorAt(line, i, &advance)) {
      firstSeparator = i;
      break;
    }
  }
  if (firstSeparator == StringView::npos) {
    fields[0] = TrimField(line);
    return 1;
  }

  if (mode == FieldSeparator::kTabOnly) {
    // 固定文案（ARCHITECTURE 4.7 契约第 2 条原文）。
    SetError(error, lineNumber, ErrorCode::UnsupportedFormat,
             "疑似以空格分隔字段：本格式要求 TAB 分隔字段、拼音内空格表示音节边界");
    return -1;
  }
  return SplitByWhitespace(line, fields, maxFields, lineNumber, error);
}

bool ParseWeight(StringView text, u32 lineNumber, u32* weight, core::ParseError* error) noexcept {
  if (weight == nullptr) {
    return false;
  }
  if (text.empty()) {
    if (error != nullptr) {
      error->line = lineNumber;
      error->column = 1;
      error->code = ErrorCode::BadWeight;
      error->detail = "empty weight";
    }
    return false;
  }
  u64 value = 0;
  for (const char ch : text) {
    if (ch < '0' || ch > '9') {
      if (error != nullptr) {
        error->line = lineNumber;
        error->code = ErrorCode::BadWeight;
        error->detail = "weight must be decimal digits";
      }
      return false;
    }
    value = value * 10u + static_cast<u64>(ch - '0');
    if (value > static_cast<u64>(kMaxWeight)) {
      if (error != nullptr) {
        error->line = lineNumber;
        error->code = ErrorCode::BadWeight;
        error->detail = "weight exceeds 4000000000";
      }
      return false;
    }
  }
  *weight = static_cast<u32>(value);
  return true;
}

bool PlainTextParser::CanHandle(const std::wstring& path, StringView) const noexcept {
  return LowerExtension(path) == L".txt";
}

ParseOutcome PlainTextParser::Parse(const ParseContext& context) const {
  ParseOutcome outcome;
  const StringView content = StripUtf8Bom(context.content);

  const Utf8Check check = Utf8Validate(content);
  if (!check.ok) {
    core::ParseError error;
    error.code = ErrorCode::BadEncoding;
    error.detail = "invalid UTF-8 sequence";
    // 把字节偏移折算成行号，便于用户定位。
    u32 line = 1;
    for (std::size_t i = 0; i < check.badOffset && i < content.size(); ++i) {
      if (content[i] == '\n') {
        ++line;
      }
    }
    error.line = line;
    outcome.errors.push_back(error);
    outcome.code = ErrorCode::BadEncoding;
    return outcome;
  }

  std::size_t position = 0;
  u32 lineNumber = 0;
  // 注意边界：用 `<` 而不是 `<=`。用 `<=` 时，末尾换行之后还会再切出一个
  // 长度为 0 的"幽灵行"，被计入 skippedLines，导致统计偏大一行。
  while (position < content.size()) {
    const std::size_t lineEnd = content.find('\n', position);
    const std::size_t end = (lineEnd == StringView::npos) ? content.size() : lineEnd;
    const StringView line = content.substr(position, end - position);
    ++lineNumber;

    StringView fields[3] = {};
    core::ParseError error;
    const int count =
        SplitEntryLine(line, FieldSeparator::kTabOrWhitespace, fields, 3, lineNumber, &error);
    if (count < 0) {
      outcome.errors.push_back(error);
      outcome.code = error.code;
      return outcome;
    }
    if (count == 0) {
      ++outcome.skippedLines;
    } else if (count == 1) {
      // 用户导入的纯文本：只有词、没有拼音 = 用户格式错误，必须报出来，
      // 不能像上游 .dict.yaml 那样"计数后跳过"（见 RimeYamlParser 的同类分支）。
      core::ParseError fieldError;
      fieldError.line = lineNumber;
      fieldError.column = 1;
      fieldError.code = ErrorCode::BadEncoding;
      fieldError.detail = "expected at least 2 fields (word, pinyin)";
      outcome.errors.push_back(fieldError);
      outcome.code = fieldError.code;
      return outcome;
    } else {
      core::RawEntry entry;
      entry.word.assign(fields[0]);
      if (!core::DictValidator::NormalizePinyin(fields[1], entry.pinyin) || entry.pinyin.empty()) {
        core::ParseError pinyinError;
        pinyinError.line = lineNumber;
        pinyinError.code = ErrorCode::BadPinyin;
        pinyinError.detail = "pinyin must be a-z with optional tone digits";
        outcome.errors.push_back(pinyinError);
        outcome.code = ErrorCode::BadPinyin;
        return outcome;
      }
      entry.weight = 1;
      if (count >= 3) {
        u32 weight = 0;
        if (!ParseWeight(fields[2], lineNumber, &weight, &error)) {
          outcome.errors.push_back(error);
          outcome.code = error.code;
          return outcome;
        }
        entry.weight = weight;
      }
      entry.sourceLine = lineNumber;
      outcome.entries.push_back(std::move(entry));
      if (outcome.entries.size() > context.maxEntries) {
        outcome.truncatedByLimit = true;
        outcome.code = ErrorCode::TooManyEntries;
        return outcome;
      }
    }

    if (lineEnd == StringView::npos) {
      break;
    }
    position = lineEnd + 1;
  }

  return outcome;
}

}  // namespace tools
}  // namespace noadime
