// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/pinyin/SchemeCompiler.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <unordered_map>
#include <unordered_set>

#include "common/FileUtil.h"
#include "common/Hash.h"
#include "common/Log.h"
#include "common/Utf.h"
#include "core/dict/DictFormat.h"
#include "core/pinyin/SchemeTables.h"

namespace noadime {
namespace core {
namespace {

constexpr char kSyllableFileName[] = "syllables.txt";
constexpr char kSplitFileName[] = "syllable-split.txt";
constexpr char kFuzzyFileName[] = "fuzzy-rules.txt";
constexpr char kShuangpinFileName[] = "shuangpin-sogou.txt";

constexpr char kSectionInitial[] = "[initial]";
constexpr char kSectionFinal[] = "[final]";
constexpr char kSectionZero[] = "[zero]";

/// 音节哈希槽数：约 2 倍音节数，且为 2 的幂。
u32 NextPowerOfTwo(u32 value) noexcept {
  u32 result = 1;
  while (result < value) {
    result <<= 1;
  }
  return result == 0 ? 1u : result;
}

std::string Trim(const std::string& input) noexcept {
  std::size_t begin = 0;
  std::size_t end = input.size();
  const auto isSpace = [](char ch) noexcept {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
  };
  while (begin < end && isSpace(input[begin])) {
    ++begin;
  }
  while (end > begin && isSpace(input[end - 1])) {
    --end;
  }
  return input.substr(begin, end - begin);
}

bool IsCommentOrBlank(const std::string& line) noexcept {
  const std::string trimmed = Trim(line);
  if (trimmed.empty()) {
    return true;
  }
  return trimmed[0] == '#' || (trimmed.size() >= 2 && trimmed[0] == '/' && trimmed[1] == '/');
}

/// 按 TAB 切分（方案源文件统一使用 TAB）。
std::vector<std::string> SplitTab(const std::string& line) noexcept {
  std::vector<std::string> parts;
  std::string current;
  for (const char ch : line) {
    if (ch == '\t') {
      parts.push_back(current);
      current.clear();
    } else {
      current.push_back(ch);
    }
  }
  parts.push_back(current);
  return parts;
}

/// 按行切分。入参用 `StringView`：调用方既有 `std::string` 也有 `StringView`
/// （`StripUtf8Bom` 的返回值），用视图可同时接受两者且不产生临时拷贝。
std::vector<std::string> SplitLines(StringView text) noexcept {
  std::vector<std::string> lines;
  std::string current;
  for (const char ch : text) {
    if (ch == '\n') {
      lines.push_back(current);
      current.clear();
    } else if (ch != '\r') {
      current.push_back(ch);
    }
  }
  if (!current.empty()) {
    lines.push_back(current);
  }
  return lines;
}

bool IsLowerAscii(const std::string& text) noexcept {
  if (text.empty()) {
    return false;
  }
  for (const char ch : text) {
    if (ch < 'a' || ch > 'z') {
      return false;
    }
  }
  return true;
}

/// 构建期节区累加器：保证每节 4 字节对齐并记录 (type, off, bytes)。
class SectionWriter {
 public:
  void Begin(std::string& file, SchemeSection type) noexcept {
    AppendPadding(file, 4);
    m_entry.type = static_cast<u32>(type);
    m_entry.off = static_cast<u32>(file.size());
    m_begin = file.size();
  }

  void End(std::string& file) noexcept {
    m_entry.bytes = static_cast<u32>(file.size() - m_begin);
    m_dirs.push_back(m_entry);
  }

  [[nodiscard]] const std::vector<SchemeSectionDir>& dirs() const noexcept { return m_dirs; }

 private:
  SchemeSectionDir m_entry{};
  std::size_t m_begin = 0;
  std::vector<SchemeSectionDir> m_dirs;
};

bool ReadSchemeFile(const std::wstring& schemeDirW, const char* name, std::string& out,
                    std::string& error) noexcept {
  std::wstring nameW;
  if (!Utf8ToUtf16(std::string_view(name), nameW)) {
    error = "internal: bad file name";
    return false;
  }
  const std::wstring path = JoinPath(schemeDirW, nameW);
  if (!FileExists(path)) {
    error = std::string("missing file: ") + name;
    return false;
  }
  if (!ReadFileAtMost(path, 8u * 1024u * 1024u, out, nullptr)) {
    error = std::string("cannot read file: ") + name;
    return false;
  }
  return true;
}

}  // namespace

bool SchemeCompiler::LoadSource(const std::wstring& schemeDir, SchemeSource& out,
                                std::string& error) noexcept {
  out = SchemeSource{};
  error.clear();

  // --- syllables.txt ---
  std::string text;
  if (!ReadSchemeFile(schemeDir, kSyllableFileName, text, error)) {
    return false;
  }
  std::unordered_set<std::string> seen;
  for (const std::string& raw : SplitLines(StripUtf8Bom(text))) {
    if (IsCommentOrBlank(raw)) {
      continue;
    }
    const std::string syllable = Trim(raw);
    if (!IsLowerAscii(syllable)) {
      error = std::string(kSyllableFileName) + ": non-lowercase syllable: " + syllable;
      return false;
    }
    if (seen.insert(syllable).second) {
      out.syllables.push_back(syllable);
    }
  }
  if (out.syllables.empty()) {
    error = std::string(kSyllableFileName) + ": empty";
    return false;
  }

  // --- syllable-split.txt ---
  if (!ReadSchemeFile(schemeDir, kSplitFileName, text, error)) {
    return false;
  }
  std::size_t lineNumber = 0;
  for (const std::string& raw : SplitLines(StripUtf8Bom(text))) {
    ++lineNumber;
    if (IsCommentOrBlank(raw)) {
      continue;
    }
    const std::vector<std::string> parts = SplitTab(raw);
    if (parts.size() != 3) {
      error = std::string(kSplitFileName) + ":" + std::to_string(lineNumber) +
              ": expected 3 TAB separated columns";
      return false;
    }
    SchemeSource::Split split;
    split.syllable = Trim(parts[0]);
    split.initial = Trim(parts[1]);
    split.final = Trim(parts[2]);
    if (split.syllable.empty() || split.final.empty()) {
      error = std::string(kSplitFileName) + ":" + std::to_string(lineNumber) + ": empty field";
      return false;
    }
    out.splits.push_back(split);
  }

  // --- fuzzy-rules.txt ---
  if (!ReadSchemeFile(schemeDir, kFuzzyFileName, text, error)) {
    return false;
  }
  lineNumber = 0;
  for (const std::string& raw : SplitLines(StripUtf8Bom(text))) {
    ++lineNumber;
    if (IsCommentOrBlank(raw)) {
      continue;
    }
    const std::vector<std::string> parts = SplitTab(raw);
    if (parts.size() < 2) {
      error = std::string(kFuzzyFileName) + ":" + std::to_string(lineNumber) +
              ": expected `from<TAB>to`";
      return false;
    }
    SchemeSource::FuzzyRule rule;
    rule.from = Trim(parts[0]);
    rule.to = Trim(parts[1]);
    if (rule.from.empty() || rule.to.empty()) {
      error = std::string(kFuzzyFileName) + ":" + std::to_string(lineNumber) + ": empty field";
      return false;
    }
    out.fuzzyRules.push_back(rule);
  }

  // --- shuangpin-sogou.txt ---
  if (!ReadSchemeFile(schemeDir, kShuangpinFileName, text, error)) {
    return false;
  }
  enum class Section { None, Initial, Final, Zero };
  Section section = Section::None;
  lineNumber = 0;
  for (const std::string& raw : SplitLines(StripUtf8Bom(text))) {
    ++lineNumber;
    if (IsCommentOrBlank(raw)) {
      continue;
    }
    const std::string line = Trim(raw);
    if (line == kSectionInitial) {
      section = Section::Initial;
      continue;
    }
    if (line == kSectionFinal) {
      section = Section::Final;
      continue;
    }
    if (line == kSectionZero) {
      section = Section::Zero;
      continue;
    }
    const std::size_t equal = line.find('=');
    if (equal == std::string::npos || equal == 0 || equal + 1 >= line.size()) {
      error = std::string(kShuangpinFileName) + ":" + std::to_string(lineNumber) +
              ": expected `name=keys`";
      return false;
    }
    const std::string name = Trim(line.substr(0, equal));
    const std::string keys = Trim(line.substr(equal + 1));
    if (section == Section::Zero) {
      if (keys.size() != 2) {
        error = std::string(kShuangpinFileName) + ":" + std::to_string(lineNumber) +
                ": zero-initial entry needs exactly 2 keys";
        return false;
      }
      if (!IsLowerAscii(name)) {
        error = std::string(kShuangpinFileName) + ":" + std::to_string(lineNumber) +
                ": zero-initial syllable must be lowercase letters";
        return false;
      }
      SchemeSource::ZeroInitial entry;
      entry.syllable = name;
      entry.keys = keys;
      out.zeroInitial.push_back(entry);
      continue;
    }
    if (keys.size() != 1) {
      error = std::string(kShuangpinFileName) + ":" + std::to_string(lineNumber) +
              ": key must be a single character";
      return false;
    }
    if (!IsLowerAscii(name)) {
      error = std::string(kShuangpinFileName) + ":" + std::to_string(lineNumber) +
              ": name must be lowercase letters";
      return false;
    }
    SchemeSource::KeyMap map;
    map.text = name;
    map.key = keys[0];
    if (section == Section::Initial) {
      out.initialKeys.push_back(map);
    } else if (section == Section::Final) {
      out.finalKeys.push_back(map);
    } else {
      error = std::string(kShuangpinFileName) + ":" + std::to_string(lineNumber) +
              ": entry outside a [section]";
      return false;
    }
  }

  if (out.splits.size() < out.syllables.size()) {
    error = std::string(kSplitFileName) + ": incomplete, missing splits for some syllables";
    return false;
  }
  if (out.initialKeys.empty() || out.finalKeys.empty() || out.zeroInitial.empty()) {
    error = std::string(kShuangpinFileName) + ": missing [initial]/[final]/[zero] entries";
    return false;
  }
  return true;
}

bool SchemeCompiler::Build(const SchemeSource& source, std::string& binary,
                           std::string& error) noexcept {
  binary.clear();
  error.clear();

  const std::size_t syllableCountSize = source.syllables.size();
  if (syllableCountSize == 0 || syllableCountSize > 60000u) {
    error = "syllable count out of range";
    return false;
  }
  const u16 syllableCount = static_cast<u16>(syllableCountSize);
  if (syllableCount == 0) {
    error = "no syllables";
    return false;
  }

  // 音节 → ID（1-based；0 保留为非法）
  std::unordered_map<std::string, u16> syllableId;
  syllableId.reserve(source.syllables.size() * 2u);
  for (u16 i = 0; i < syllableCount; ++i) {
    syllableId.emplace(source.syllables[i], static_cast<u16>(i + 1));
  }

  // 音节 → (声母, 韵母)
  struct SplitInfo {
    std::string initial;
    std::string final;
  };
  std::unordered_map<std::string, SplitInfo> splitOf;
  splitOf.reserve(source.splits.size() * 2u);
  for (const SchemeSource::Split& split : source.splits) {
    if (syllableId.find(split.syllable) == syllableId.end()) {
      continue;  // 多余行：忽略（不视为错误）
    }
    if (split.initial.size() + split.final.size() != split.syllable.size()) {
      error = "split length mismatch for syllable: " + split.syllable;
      return false;
    }
    splitOf.emplace(split.syllable, SplitInfo{split.initial, split.final});
  }
  // 未拆解的音节：若能从键位表反推则不强制要求（此处严格要求，便于早发现数据缺失）
  for (const std::string& syllable : source.syllables) {
    if (splitOf.find(syllable) == splitOf.end()) {
      error = "missing split for syllable: " + syllable;
      return false;
    }
  }

  // 声母/韵母 → 键
  std::unordered_map<std::string, char> initialKey;
  for (const SchemeSource::KeyMap& map : source.initialKeys) {
    initialKey[map.text] = map.key;
  }
  std::unordered_map<std::string, char> finalKey;
  for (const SchemeSource::KeyMap& map : source.finalKeys) {
    finalKey[map.text] = map.key;
  }
  std::unordered_map<std::string, std::string> zeroKeys;
  for (const SchemeSource::ZeroInitial& entry : source.zeroInitial) {
    zeroKeys[entry.syllable] = entry.keys;
  }

  // ---------------------------------------------------------------------
  // 双拼表（32×32，非法组合为 0）
  // ---------------------------------------------------------------------
  std::vector<u16> table(static_cast<std::size_t>(kShuangpinTableRows) * kShuangpinTableCols, 0);
  for (u16 id = 1; id <= syllableCount; ++id) {
    const std::string& syllable = source.syllables[id - 1];
    const SplitInfo& split = splitOf.at(syllable);
    std::string keys;
    if (split.initial.empty()) {
      const auto zero = zeroKeys.find(syllable);
      if (zero == zeroKeys.end()) {
        error = "no zero-initial keys for syllable: " + syllable;
        return false;
      }
      keys = zero->second;
    } else {
      const auto initial = initialKey.find(split.initial);
      const auto final = finalKey.find(split.final);
      if (initial == initialKey.end()) {
        error = "no key for initial '" + split.initial + "' (syllable " + syllable + ")";
        return false;
      }
      if (final == finalKey.end()) {
        error = "no key for final '" + split.final + "' (syllable " + syllable + ")";
        return false;
      }
      keys.push_back(initial->second);
      keys.push_back(final->second);
    }
    if (keys.size() != 2) {
      error = "bad key sequence for syllable: " + syllable;
      return false;
    }
    const int row = SchemeTables::KeyIndex(keys[0]);
    const int col = SchemeTables::KeyIndex(keys[1]);
    if (row < 0 || col < 0) {
      error = "key outside table for syllable: " + syllable;
      return false;
    }
    const std::size_t cell =
        static_cast<std::size_t>(row) * kShuangpinTableCols + static_cast<std::size_t>(col);
    if (table[cell] != 0 && table[cell] != id) {
      // 上游键位表存在**固有歧义**：`o` 与 `uo` 同为 O 键，故 `no`/`nuo`、
      // `lo`/`luo` 落在同一格。这不是数据错误，必须容忍（否则整表无法生成）。
      // 决策：保留**韵母更长**（更具体）的音节，使常用音节（nuo/luo）在双拼下可达；
      // 被让位的极少用音节（no/lo）仍可通过全拼输入。记录 W 级日志而不失败。
      const std::string& previous = source.syllables[static_cast<std::size_t>(table[cell]) - 1];
      const SplitInfo& previousSplit = splitOf.at(previous);
      const bool currentMoreSpecific = split.final.size() > previousSplit.final.size();
      NA_LOG_W(ErrorCode::DictCorrupt, "shuangpin cell ambiguity resolved by final length");
      if (currentMoreSpecific) {
        table[cell] = id;
      }
      continue;
    }
    table[cell] = id;
  }

  // ---------------------------------------------------------------------
  // 模糊映射（7 组规则 → 每音节 ≤3 个备选）
  // ---------------------------------------------------------------------
  std::vector<u16> fuzzy(static_cast<std::size_t>(syllableCount) * 3u, 0);
  std::vector<u8> fuzzyCount(syllableCount, 0);
  for (u16 id = 1; id <= syllableCount; ++id) {
    const std::string& syllable = source.syllables[id - 1];
    const SplitInfo& split = splitOf.at(syllable);
    std::vector<u16> alternatives;
    for (const SchemeSource::FuzzyRule& rule : source.fuzzyRules) {
      for (int direction = 0; direction < 2; ++direction) {
        const std::string& fromText = direction == 0 ? rule.from : rule.to;
        const std::string& toText = direction == 0 ? rule.to : rule.from;
        // 声母按整段替换；韵母支持**后缀**替换，使 an/ang 规则自动覆盖
        // ian/iang、uan/uang（ARCHITECTURE 5.2）。
        std::string newInitial = split.initial;
        std::string newFinal = split.final;
        bool changed = false;
        if (split.initial == fromText) {
          newInitial = toText;
          changed = true;
        } else if (split.final == fromText) {
          newFinal = toText;
          changed = true;
        } else if (split.final.size() > fromText.size() &&
                   split.final.compare(split.final.size() - fromText.size(), fromText.size(),
                                       fromText) == 0) {
          newFinal = split.final.substr(0, split.final.size() - fromText.size()) + toText;
          changed = true;
        }
        if (!changed) {
          continue;
        }
        const std::string candidate = newInitial + newFinal;
        const auto found = syllableId.find(candidate);
        if (found == syllableId.end()) {
          continue;  // 替换后不是合法音节 → 该规则对本音节无效
        }
        const u16 alternativeId = found->second;
        if (alternativeId == id) {
          continue;
        }
        if (std::find(alternatives.begin(), alternatives.end(), alternativeId) !=
            alternatives.end()) {
          continue;
        }
        if (alternatives.size() >= 3) {
          continue;
        }
        alternatives.push_back(alternativeId);
      }
    }
    fuzzyCount[id - 1] = static_cast<u8>(alternatives.size());
    for (std::size_t i = 0; i < alternatives.size(); ++i) {
      fuzzy[static_cast<std::size_t>(id - 1) * 3u + i] = alternatives[i];
    }
  }

  // ---------------------------------------------------------------------
  // 前缀索引（按首字母）
  // ---------------------------------------------------------------------
  std::vector<u16> prefixIds;
  std::vector<SchemePrefixEntry> prefixEntries(kPrefixIndexCount);
  for (int letter = 0; letter < kAlphaKeyCount; ++letter) {
    const char first = static_cast<char>('a' + letter);
    prefixEntries[static_cast<std::size_t>(letter)].start = static_cast<u16>(prefixIds.size());
    u16 count = 0;
    for (u16 id = 1; id <= syllableCount; ++id) {
      const std::string& syllable = source.syllables[id - 1];
      if (!syllable.empty() && syllable[0] == first) {
        prefixIds.push_back(id);
        ++count;
      }
    }
    prefixEntries[static_cast<std::size_t>(letter)].count = count;
  }

  // ---------------------------------------------------------------------
  // 组装文件
  // ---------------------------------------------------------------------
  std::string file;
  file.reserve(8192);
  SchemeHeader header{};
  std::memcpy(header.magic, kSchemeMagic, sizeof(kSchemeMagic));
  header.verMajor = kSchemeVersionMajor;
  header.verMinor = kSchemeVersionMinor;
  header.sectionCount = kSchemeSectionCount;
  AppendPod(file, header);
  // 预留节目录
  const std::size_t dirOffset = file.size();
  file.append(static_cast<std::size_t>(kSchemeSectionCount) * sizeof(SchemeSectionDir), '\0');

  SectionWriter writer;

  // 1) SyllableList
  writer.Begin(file, SchemeSection::SyllableList);
  {
    const std::size_t listOffset = file.size();
    AppendPod<u16>(file, syllableCount);
    const std::size_t offsOffset = file.size();
    file.append(static_cast<std::size_t>(syllableCount) * 2u, '\0');
    for (u16 i = 0; i < syllableCount; ++i) {
      const std::string& syllable = source.syllables[i];
      const u16 relative = static_cast<u16>(file.size() - listOffset);
      if (relative == 0) {
        error = "syllable list offset overflow";
        return false;
      }
      std::memcpy(file.data() + offsOffset + static_cast<std::size_t>(i) * 2u, &relative, 2);
      file.append(syllable);
      file.push_back('\0');
    }
  }
  writer.End(file);

  // 2) SyllableHash
  writer.Begin(file, SchemeSection::SyllableHash);
  {
    const u32 slots = NextPowerOfTwo(static_cast<u32>(syllableCount) * 2u);
    AppendPod<u32>(file, slots);
    const std::size_t valuesOffset = file.size();
    file.append(static_cast<std::size_t>(slots) * 4u, '\0');
    for (u16 id = 1; id <= syllableCount; ++id) {
      const u32 mask = slots - 1;
      u32 index = Fnv1a32(source.syllables[id - 1]) & mask;
      // 线性探测找空槽
      for (u32 probe = 0; probe < slots; ++probe) {
        u32 existing = 0;
        std::memcpy(&existing, file.data() + valuesOffset + static_cast<std::size_t>(index) * 4u, 4);
        if (existing == 0) {
          break;
        }
        index = (index + 1) & mask;
      }
      const u32 value = static_cast<u32>(id) + 1u;
      std::memcpy(file.data() + valuesOffset + static_cast<std::size_t>(index) * 4u, &value, 4);
    }
  }
  writer.End(file);

  // 3) SyllableSplit
  writer.Begin(file, SchemeSection::SyllableSplit);
  {
    AppendPod<u16>(file, syllableCount);
    for (u16 id = 1; id <= syllableCount; ++id) {
      const SplitInfo& split = splitOf.at(source.syllables[id - 1]);
      SchemeSyllableSplit entry{};
      entry.initialLen = static_cast<u8>(split.initial.size());
      entry.finalLen = static_cast<u8>(split.final.size());
      entry.syllId = id;
      AppendPod(file, entry);
    }
  }
  writer.End(file);

  // 4) FuzzyMap
  writer.Begin(file, SchemeSection::FuzzyMap);
  {
    AppendPod<u16>(file, syllableCount);
    for (u16 i = 0; i < syllableCount; ++i) {
      SchemeFuzzyEntry entry{};
      entry.altCount = fuzzyCount[i];
      for (int k = 0; k < 3; ++k) {
        entry.alt[k] = fuzzy[static_cast<std::size_t>(i) * 3u + static_cast<std::size_t>(k)];
      }
      AppendPod(file, entry);
    }
  }
  writer.End(file);

  // 5) PrefixIndex
  writer.Begin(file, SchemeSection::PrefixIndex);
  {
    for (const SchemePrefixEntry& entry : prefixEntries) {
      AppendPod(file, entry);
    }
    for (const u16 id : prefixIds) {
      AppendPod(file, id);
    }
  }
  writer.End(file);

  // 6) ShuangpinTable
  writer.Begin(file, SchemeSection::ShuangpinTable);
  {
    file.push_back(static_cast<char>(kShuangpinTableRows));
    file.push_back(static_cast<char>(kShuangpinTableCols));
    for (const u16 value : table) {
      AppendPod(file, value);
    }
  }
  writer.End(file);

  // 7) ShuangpinMeta
  writer.Begin(file, SchemeSection::ShuangpinMeta);
  {
    // 零声母前缀键：取自方案源（零声母条目的首键），代码内不硬编码。
    char zeroInitialKey = 0;
    for (const SchemeSource::ZeroInitial& entry : source.zeroInitial) {
      if (zeroInitialKey == 0) {
        zeroInitialKey = entry.keys[0];
      }
    }
    int maxSyllableLength = 0;
    for (const std::string& syllable : source.syllables) {
      maxSyllableLength = std::max(maxSyllableLength, static_cast<int>(syllable.size()));
    }
    SchemeShuangpinMeta meta{};
    meta.zeroInitialKey = static_cast<u8>(zeroInitialKey);
    meta.maxCodeLen = static_cast<u8>(maxSyllableLength);
    meta.reserved0 = 0;
    meta.reserved1 = 0;
    AppendPod(file, meta);
  }
  writer.End(file);

  // 回填节目录
  const std::vector<SchemeSectionDir>& dirs = writer.dirs();
  if (dirs.size() != kSchemeSectionCount) {
    error = "internal: section count mismatch";
    return false;
  }
  for (std::size_t i = 0; i < dirs.size(); ++i) {
    std::memcpy(file.data() + dirOffset + i * sizeof(SchemeSectionDir), &dirs[i],
                sizeof(SchemeSectionDir));
  }

  // 尾部 CRC
  const u32 crc = Crc32(file.data(), file.size());
  AppendPod(file, crc);

  binary.swap(file);
  return true;
}

bool SchemeCompiler::CompileToFile(const std::wstring& schemeDir, const std::wstring& outputPath,
                                   std::string& error) noexcept {
  SchemeSource source;
  if (!LoadSource(schemeDir, source, error)) {
    return false;
  }
  std::string binary;
  if (!Build(source, binary, error)) {
    return false;
  }
  if (!WriteFileAll(outputPath, ByteSpan(reinterpret_cast<const u8*>(binary.data()),
                                         binary.size()))) {
    error = "cannot write scheme.bin";
    return false;
  }
  return true;
}

}  // namespace core
}  // namespace noadime
