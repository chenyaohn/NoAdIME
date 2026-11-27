// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_CORE_DICTFILE_H_
#define NOADIME_CORE_DICTFILE_H_

#include <string>

#include "common/ErrorCode.h"
#include "common/MappedFile.h"
#include "common/Types.h"
#include "core/dict/DictFormat.h"

namespace noadime {
namespace core {

/// 一次精确查询的结果（指向 mmap，生命周期与 DictFile 绑定）。
struct PostingSpan {
  const u32* wordIds = nullptr;
  u32 count = 0;

  [[nodiscard]] bool empty() const noexcept { return wordIds == nullptr || count == 0; }
};

/// 单文件只读词典访问（ARCHITECTURE 13.2）。
///
/// Open() 只做常数级工作：mmap + 校验 128 字节头 + 偏移自洽（< 2 ms），
/// 因此可以在首键路径上同步完成（3.3 冷启 < 100 ms）。
class DictFile {
 public:
  DictFile() noexcept = default;

  [[nodiscard]] bool Open(const std::wstring& path) noexcept;
  void Close() noexcept;

  [[nodiscard]] bool IsValid() const noexcept { return m_valid; }
  [[nodiscard]] ErrorCode LastError() const noexcept { return m_lastError; }
  [[nodiscard]] const std::wstring& Path() const noexcept { return m_map.path(); }
  [[nodiscard]] const DictHeader& Header() const noexcept { return m_header; }

  /// O(1) 平均：开放寻址线性探测 + key_pool 字符串比对。
  [[nodiscard]] PostingSpan LookupExact(StringView letters) const noexcept;

  [[nodiscard]] std::string_view Word(u32 id) const noexcept;
  [[nodiscard]] u32 Weight(u32 id) const noexcept;

  [[nodiscard]] u32 EntryCount() const noexcept { return m_header.entryCount; }
  [[nodiscard]] u32 PostingCount() const noexcept { return m_header.postingCount; }
  [[nodiscard]] u32 KeyCount() const noexcept { return m_header.keyCount; }
  [[nodiscard]] u32 SlotCount() const noexcept { return m_header.slotCount; }

  /// 遍历全部 (letters, word, weight)，供导入去重与诊断使用。
  /// 不分配、不缓存；回调必须快速返回。
  template <class F>
  void ForEachEntry(F&& fn) const noexcept {
    if (!m_valid) {
      return;
    }
    const ByteSpan bytes = m_map.Bytes();
    for (u32 slot = 0; slot < m_header.slotCount; ++slot) {
      u32 relative = 0;
      if (!ReadU32(bytes, m_header.slotOff + static_cast<std::size_t>(slot) * 4u, relative) ||
          relative == 0) {
        continue;
      }
      PostingBlock block{};
      if (!ReadPod<PostingBlock>(bytes, m_header.postingOff + relative, block)) {
        continue;
      }
      const StringView letters =
          m_map.CStringAt(static_cast<std::size_t>(m_header.keyPoolOff) + block.keyOff);
      if (letters.empty()) {
        continue;
      }
      for (u32 i = 0; i < block.wordCount; ++i) {
        u32 wordId = kInvalidId;
        const std::size_t idsOffset = static_cast<std::size_t>(m_header.postingOff) +
                                      block.wordIdsOff + static_cast<std::size_t>(i) * 4u;
        if (!ReadU32(bytes, idsOffset, wordId) || wordId >= m_header.entryCount) {
          continue;
        }
        fn(letters, Word(wordId), Weight(wordId));
      }
    }
  }

  /// 尾部 CRC 校验（后台线程使用，失败只降级不崩溃）。
  [[nodiscard]] bool VerifyPayloadCrc() const noexcept;

  /// 自检：头 CRC + 尾部 CRC + 抽样 32 次回读（导入编译后使用）。
  [[nodiscard]] bool SelfCheck(u32 sampleCount) const noexcept;

  /// 头部校验（供工具复用，不重复实现）。
  [[nodiscard]] static bool ValidateHeader(const ByteSpan bytes, u64 fileSize,
                                           DictHeader& header) noexcept;

  /// 头 CRC 计算（覆盖 [0,112)）。
  [[nodiscard]] static u32 ComputeHeaderCrc(const DictHeader& header) noexcept;

 private:
  MappedFile m_map;
  DictHeader m_header{};
  bool m_valid = false;
  ErrorCode m_lastError = ErrorCode::Ok;
};

}  // namespace core
}  // namespace noadime

#endif  // NOADIME_CORE_DICTFILE_H_
