// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_TIME_H_
#define NOADIME_COMMON_TIME_H_

#include <string>

#include "common/Types.h"

namespace noadime {
namespace common {

/// 当前 Unix 时间（毫秒，UTC）。
[[nodiscard]] u64 NowUnixMs() noexcept;

/// 单调时钟（毫秒），用于防抖与超时判定（不受系统时间调整影响）。
[[nodiscard]] u64 NowMonotonicMs() noexcept;

/// UTC 毫秒 → `2026-11-27T12:00:00.123Z`（日志行首时间戳）。
[[nodiscard]] std::wstring FormatTimestampUtc(u64 unixMs) noexcept;

/// 简易防抖计时器（单线程使用，不做内部同步）。
class DebounceTimer {
 public:
  /// 记录一次事件发生时刻。
  void Arm(u64 nowMs) noexcept { m_lastEventMs = nowMs; m_armed = true; }

  /// 防抖窗口是否已过去（≥ debounceMs）。
  [[nodiscard]] bool Ready(u64 nowMs, u64 debounceMs) const noexcept {
    if (!m_armed) {
      return false;
    }
    return nowMs >= m_lastEventMs && (nowMs - m_lastEventMs) >= debounceMs;
  }

  void Reset() noexcept {
    m_armed = false;
    m_lastEventMs = 0;
  }

  [[nodiscard]] bool IsArmed() const noexcept { return m_armed; }

 private:
  u64 m_lastEventMs = 0;
  bool m_armed = false;
};

}  // namespace common

using common::DebounceTimer;
using common::FormatTimestampUtc;
using common::NowMonotonicMs;
using common::NowUnixMs;

}  // namespace noadime

#endif  // NOADIME_COMMON_TIME_H_
