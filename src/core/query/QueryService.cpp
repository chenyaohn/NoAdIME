// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/query/QueryService.h"

#include <algorithm>

#include "common/Constants.h"
#include "common/Hash.h"
#include "common/Log.h"
#include "core/engine/EngineHost.h"
#include "core/pinyin/Segmenter.h"
#include "core/pinyin/ShuangpinDecoder.h"
#include "core/pinyin/VariantGen.h"

namespace noadime {
namespace core {
namespace {

/// 键数上限：全拼补全 ≤27 + 双拼补全 ≤27 + 模糊 16 + 错拼 24，留足余量。
constexpr int kMaxKeys = 128;

/// 候选池软上限；超过即按排序裁剪，避免极端编码下的内存放大。
constexpr std::size_t kPoolSoftLimit = 1024;
constexpr std::size_t kPoolHardLimit = 512;

/// 用户词频注入的权重基线：远高于词库/短语的常规权重域，
/// 使"用户高频选过的词"必然进入首屏（P0-23）。仍低于 kMaxWeight。
constexpr i64 kUserFreqWeightBase = 2000000000LL;

bool CandidateLess(const Candidate& left, const Candidate& right) noexcept {
  if (left.tier != right.tier) {
    return static_cast<int>(left.tier) < static_cast<int>(right.tier);
  }
  if (left.effWeight != right.effWeight) {
    return left.effWeight > right.effWeight;
  }
  if (left.origin != right.origin) {
    return static_cast<int>(left.origin) < static_cast<int>(right.origin);
  }
  return left.textHash < right.textHash;
}

bool ContainsKey(const QueryService::KeyEntry* keys, int count, const std::string& letters,
                 Origin origin) noexcept {
  for (int i = 0; i < count; ++i) {
    if (keys[i].letters == letters && keys[i].origin == origin) {
      return true;
    }
  }
  return false;
}

/// 全拼字母串（仅 a-z）。
bool IsPlainLetters(StringView text) noexcept {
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

}  // namespace

int QueryService::BuildKeysDual(StringView code, KeyEntry* out, int maxOut) noexcept {
  if (out == nullptr || maxOut <= 0 || code.empty()) {
    return 0;
  }

  // ① 规范化：大写降格，仅保留 a-z、'、;（16.5 输入字符集）
  m_normalized.clear();
  m_normalized.reserve(code.size());
  for (char ch : code) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
    if ((ch >= 'a' && ch <= 'z') || ch == '\'' || ch == ';') {
      m_normalized.push_back(ch);
    }
  }
  StripApostrophes(m_normalized, m_noApostrophe);
  const StringView plain(m_noApostrophe);

  EngineHost& host = m_host;
  const SchemeTables& scheme = host.Scheme();
  int count = 0;

  // ② 路 A：全拼解释
  if (m_settings.fullPinyin && IsPlainLetters(plain) && scheme.IsValid()) {
    const Segmenter segmenter(scheme);
    const SegResult segmentation = segmenter.Segment(plain);
    if (segmentation.complete) {
      if (count < maxOut) {
        out[count].letters.assign(plain.data(), plain.size());
        out[count].origin = Origin::FullPinyin;
        ++count;
      }
    } else if (segmentation.consumed > 0) {
      // 末音节部分输入：枚举补全（≤ 该首字母下的音节数）
      const StringView partial = plain.substr(static_cast<std::size_t>(segmentation.consumed));
      if (!partial.empty()) {
        const std::span<const u16> candidates = scheme.SyllableByPrefix(partial[0]);
        for (const u16 syllId : candidates) {
          if (count >= maxOut) {
            break;
          }
          const StringView syllable = scheme.Syllable(syllId);
          if (syllable.size() <= partial.size() || syllable.substr(0, partial.size()) != partial) {
            continue;
          }
          std::string key(plain.substr(0, static_cast<std::size_t>(segmentation.consumed)));
          key.append(syllable);
          if (!ContainsKey(out, count, key, Origin::FullPinyin)) {
            out[count].letters = std::move(key);
            out[count].origin = Origin::FullPinyin;
            ++count;
          }
        }
      }
    }
  }

  // ③ 路 B：双拼解释（要求偶数长度且每对键都合法，否则整路作废）
  if (m_settings.shuangpin && scheme.IsValid()) {
    const ShuangpinDecoder decoder(scheme);
    const DecodeResult decoded = decoder.Decode(StringView(m_noApostrophe));
    if (decoded.status == DecodeStatus::Ok && !decoded.letters.empty()) {
      if (count < maxOut && !ContainsKey(out, count, decoded.letters, Origin::Shuangpin)) {
        out[count].letters = decoded.letters;
        out[count].origin = Origin::Shuangpin;
        ++count;
      }
    } else if (decoded.status == DecodeStatus::Pending) {
      std::string completions[kMaxKeys];
      const int written = decoder.CompletePending(decoded, completions, kMaxKeys);
      for (int i = 0; i < written && count < maxOut; ++i) {
        if (ContainsKey(out, count, completions[i], Origin::Shuangpin)) {
          continue;
        }
        out[count].letters = std::move(completions[i]);
        out[count].origin = Origin::Shuangpin;
        ++count;
      }
    }
  }

  return count;
}

void QueryService::ApplySettings(const InputSettings& settings) noexcept {
  m_settings = settings;
  m_settings.Normalize();
}

void QueryService::AddCandidate(const Candidate& candidate) noexcept {
  if (candidate.text == nullptr || candidate.textLen == 0) {
    return;
  }
  const auto found = m_poolIndex.find(candidate.textHash);
  if (found != m_poolIndex.end()) {
    Candidate& existing = m_pool[found->second];
    // 去重：保留更优的一条（tier 优先，其次权重）
    if (CandidateLess(candidate, existing)) {
      existing = candidate;
    }
    return;
  }
  if (m_pool.size() >= kPoolSoftLimit) {
    PrunePool();
  }
  m_poolIndex.emplace(candidate.textHash, m_pool.size());
  m_pool.push_back(candidate);
}

void QueryService::RankPool() noexcept {
  std::stable_sort(m_pool.begin(), m_pool.end(), CandidateLess);
  m_poolIndex.clear();
  m_poolIndex.reserve(m_pool.size());
  for (std::size_t i = 0; i < m_pool.size(); ++i) {
    m_poolIndex.emplace(m_pool[i].textHash, i);
  }
}

void QueryService::PrunePool() noexcept {
  RankPool();
  if (m_pool.size() > kPoolHardLimit) {
    m_pool.resize(kPoolHardLimit);
    m_poolIndex.clear();
    m_poolIndex.reserve(m_pool.size());
    for (std::size_t i = 0; i < m_pool.size(); ++i) {
      m_poolIndex.emplace(m_pool[i].textHash, i);
    }
  }
}

void QueryService::LookupKeys(EngineHost& host, const KeyEntry* keys, int keyCount,
                              Tier tier) noexcept {
  const DictSnapshotPtr snapshot = host.Snapshot();
  if (!snapshot || !snapshot->IsValid()) {
    return;
  }
  for (int k = 0; k < keyCount; ++k) {
    const std::string& letters = keys[k].letters;
    if (letters.empty()) {
      continue;
    }
    const u64 codeHash = Fnv1a64(letters);

    // main.dict
    const PostingSpan main = snapshot->LookupExact(letters);
    const u32 mainLimit = std::min<u32>(main.count, static_cast<u32>(kScanPerKey));
    for (u32 i = 0; i < mainLimit; ++i) {
      const u32 wordId = main.wordIds[i];
      if (wordId == kInvalidId) {
        continue;
      }
      const std::string_view word = snapshot->Word(wordId);
      if (word.empty()) {
        continue;
      }
      Candidate candidate;
      candidate.text = word.data();
      candidate.textLen = static_cast<u32>(word.size());
      candidate.textHash = Fnv1a64(word);
      candidate.effWeight = static_cast<i64>(snapshot->Weight(wordId));
      candidate.tier = tier;
      candidate.origin = keys[k].origin;
      candidate.wordId = wordId;
      candidate.isPhrase = false;
      candidate.codeHash = codeHash;
      AddCandidate(candidate);
    }

    // user.dict（用户导入词库，独立词条空间）
    if (!snapshot->HasUser()) {
      continue;
    }
    const PostingSpan user = snapshot->LookupUser(letters);
    const u32 userLimit = std::min<u32>(user.count, static_cast<u32>(kScanPerKey));
    for (u32 i = 0; i < userLimit; ++i) {
      const u32 wordId = user.wordIds[i];
      if (wordId == kInvalidId) {
        continue;
      }
      const std::string_view word = snapshot->UserWord(wordId);
      if (word.empty()) {
        continue;
      }
      Candidate candidate;
      candidate.text = word.data();
      candidate.textLen = static_cast<u32>(word.size());
      candidate.textHash = Fnv1a64(word);
      candidate.effWeight = static_cast<i64>(snapshot->UserWeight(wordId));
      candidate.tier = tier;
      candidate.origin = keys[k].origin;
      candidate.wordId = wordId;
      candidate.isPhrase = false;
      candidate.codeHash = codeHash;
      AddCandidate(candidate);
    }
  }
}

void QueryService::MergeAndRank(CandidateList& out) noexcept {
  RankPool();
  out.Clear();
  const std::size_t take = std::min<std::size_t>(m_pool.size(), static_cast<std::size_t>(kMaxCandidates));
  for (std::size_t i = 0; i < take; ++i) {
    out.Add(m_pool[i]);
  }
  out.RankAndTruncate();
}

CandidateList QueryService::Query(StringView code) noexcept {
  CandidateList result;
  m_pool.clear();
  m_poolIndex.clear();
  if (code.empty()) {
    return result;
  }
  // 纵深防御：按键串长度上限是 kMaxCodeLen。超长串在按键层就该被拒，
  // 但查询层是纯函数入口（测试与导入路径也会直接调），这里再挡一次，
  // 避免下游按长度做的定长缓冲（如 Segmentable 的可达数组）被拖到边缘。
  if (code.size() > static_cast<std::size_t>(kMaxCodeLen)) {
    return result;
  }

  EngineHost& host = m_host;
  (void)host.EnsureLoaded();
  const SchemeTables& scheme = host.Scheme();

  // ---------------------------------------------------------------------
  // 键生成（双路解释）
  // ---------------------------------------------------------------------
  KeyEntry keys[kMaxKeys];
  const int keyCount = BuildKeysDual(code, keys, kMaxKeys);
  if (keyCount == 0) {
    return result;
  }

  // ---------------------------------------------------------------------
  // Tier 0：精确键 + 短语 + 用户词频
  // ---------------------------------------------------------------------
  LookupKeys(host, keys, keyCount, Tier::Exact);

  const PhrasePtr phrases = host.Phrases();
  if (phrases) {
    for (int k = 0; k < keyCount; ++k) {
      const PhraseSpan span = phrases->Lookup(keys[k].letters);
      for (u32 i = 0; i < span.count; ++i) {
        const PhraseItem& item = span.data[i];
        if (item.text.empty()) {
          continue;
        }
        Candidate candidate;
        candidate.text = item.text.data();
        candidate.textLen = static_cast<u32>(item.text.size());
        candidate.textHash = Fnv1a64(StringView(item.text));
        candidate.effWeight = static_cast<i64>(item.weight);
        candidate.tier = Tier::Exact;
        candidate.origin = Origin::Phrase;
        candidate.wordId = kInvalidId;
        candidate.isPhrase = true;
        candidate.codeHash = Fnv1a64(keys[k].letters);
        AddCandidate(candidate);
      }
    }
  }

  // 用户词频直接注入 Tier 0：可救出 base 排名 1500 之外的稀有词（P0-23）
  UserFreqStore& userFreq = host.UserFreq();
  for (int k = 0; k < keyCount; ++k) {
    const u64 codeHash = Fnv1a64(keys[k].letters);
    const UserWordSpan span = userFreq.LookupByCode(codeHash);
    for (u32 i = 0; i < span.count; ++i) {
      const UserWord& word = span.data[i];
      if (word.text == nullptr || word.textLen == 0) {
        continue;
      }
      Candidate candidate;
      candidate.text = word.text;
      candidate.textLen = word.textLen;
      candidate.textHash = word.wordHash != 0 ? word.wordHash
                                             : Fnv1a64(StringView(word.text, word.textLen));
      candidate.effWeight = kUserFreqWeightBase + static_cast<i64>(word.weight);
      candidate.tier = Tier::Exact;
      candidate.origin = keys[k].origin;
      candidate.wordId = kInvalidId;
      candidate.isPhrase = false;
      candidate.codeHash = codeHash;
      AddCandidate(candidate);
    }
  }

  // ---------------------------------------------------------------------
  // Tier 1：模糊音变体（对两路合并后的键集统一生成，保证 P0-22 一致性）
  // ---------------------------------------------------------------------
  if (scheme.IsValid()) {
    const Segmenter segmenter(scheme);
    const VariantGen variantGen(scheme);
    std::string fuzzy[kMaxFuzzyVariants];
    int fuzzyCount = 0;
    for (int k = 0; k < keyCount && fuzzyCount < kMaxFuzzyVariants; ++k) {
      const SegResult segmentation = segmenter.Segment(keys[k].letters);
      if (!segmentation.complete) {
        continue;
      }
      const int written = variantGen.FuzzyVariants(
          segmentation, fuzzy + fuzzyCount, kMaxFuzzyVariants - fuzzyCount);
      fuzzyCount += written;
    }
    if (m_settings.fuzzy && fuzzyCount > 0) {
      KeyEntry fuzzyKeys[kMaxFuzzyVariants];
      int unique = 0;
      for (int i = 0; i < fuzzyCount; ++i) {
        bool duplicate = false;
        for (int k = 0; k < keyCount; ++k) {
          if (keys[k].letters == fuzzy[i]) {
            duplicate = true;  // 与精确键重复：精确候选已存在，不再生成纠错候选
            break;
          }
        }
        if (duplicate) {
          continue;
        }
        fuzzyKeys[unique].letters = fuzzy[i];
        fuzzyKeys[unique].origin = Origin::FullPinyin;
        ++unique;
      }
      LookupKeys(host, fuzzyKeys, unique, Tier::Fuzzy);
    }

    // -------------------------------------------------------------------
    // Tier 2：错拼变体（仅当 Tier 0 + 1 结果不足一屏时生成）
    // -------------------------------------------------------------------
    if (m_settings.typo && static_cast<int>(m_pool.size()) < kMaxCandidates) {
      std::string typo[kMaxTypoVariants];
      int typoCount = 0;
      for (int k = 0; k < keyCount && typoCount < kMaxTypoVariants; ++k) {
        typoCount += variantGen.TypoVariants(keys[k].letters, typo + typoCount,
                                             kMaxTypoVariants - typoCount);
      }
      if (typoCount > 0) {
        KeyEntry typoKeys[kMaxTypoVariants];
        int unique = 0;
        for (int i = 0; i < typoCount; ++i) {
          bool duplicate = false;
          for (int k = 0; k < keyCount; ++k) {
            if (keys[k].letters == typo[i]) {
              duplicate = true;
              break;
            }
          }
          if (duplicate) {
            continue;
          }
          typoKeys[unique].letters = typo[i];
          typoKeys[unique].origin = Origin::FullPinyin;
          ++unique;
        }
        LookupKeys(host, typoKeys, unique, Tier::Typo);
      }
    }
  }

  MergeAndRank(result);
  return result;
}

void QueryService::OnCandidateCommitted(const Candidate& candidate) noexcept {
  if (candidate.isPhrase || candidate.text == nullptr || candidate.textLen == 0 ||
      candidate.codeHash == 0) {
    return;
  }
  EngineHost& host = EngineHost::Instance();
  UserFreqStore& store = host.UserFreq();
  store.Bump(candidate.codeHash,
             StringView(candidate.text, static_cast<std::size_t>(candidate.textLen)));
  store.FlushAsync();
}

}  // namespace core
}  // namespace noadime
