// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#ifndef NOADIME_COMMON_COMPTR_H_
#define NOADIME_COMMON_COMPTR_H_

#include <utility>

#include "common/Types.h"

namespace noadime {
namespace common {

/// 极简 COM 智能指针（不依赖 WRL/ATL，D9 零第三方依赖）。
/// 仅做引用计数管理；不做 QueryInterface 转换（保持简单可审计）。
template <class T>
class ComPtr {
 public:
  ComPtr() noexcept = default;

  ComPtr(std::nullptr_t) noexcept {}  // NOLINT(google-explicit-constructor)

  explicit ComPtr(T* raw, bool addRef = false) noexcept : m_ptr(raw) {
    if (m_ptr != nullptr && addRef) {
      m_ptr->AddRef();
    }
  }

  ComPtr(const ComPtr& other) noexcept : m_ptr(other.m_ptr) {
    if (m_ptr != nullptr) {
      m_ptr->AddRef();
    }
  }

  ComPtr(ComPtr&& other) noexcept : m_ptr(other.m_ptr) { other.m_ptr = nullptr; }

  ComPtr& operator=(const ComPtr& other) noexcept {
    if (this != &other) {
      Reset();
      m_ptr = other.m_ptr;
      if (m_ptr != nullptr) {
        m_ptr->AddRef();
      }
    }
    return *this;
  }

  ComPtr& operator=(ComPtr&& other) noexcept {
    if (this != &other) {
      Reset();
      m_ptr = other.m_ptr;
      other.m_ptr = nullptr;
    }
    return *this;
  }

  ~ComPtr() { Reset(); }

  void Reset() noexcept {
    T* old = m_ptr;
    m_ptr = nullptr;
    if (old != nullptr) {
      old->Release();
    }
  }

  /// 释放并接管裸指针（不 AddRef）。
  void Attach(T* raw) noexcept {
    Reset();
    m_ptr = raw;
  }

  /// 交出所有权（调用方负责 Release）。
  [[nodiscard]] T* Detach() noexcept {
    T* raw = m_ptr;
    m_ptr = nullptr;
    return raw;
  }

  /// 输出参数用法：释放旧值后取地址给 COM 方法填充。
  T** Put() noexcept {
    Reset();
    return &m_ptr;
  }

  /// 输出参数用法（不释放旧值，供 QueryInterface 的规范语义）。
  T** PutNoReset() noexcept { return &m_ptr; }

  [[nodiscard]] T* Get() const noexcept { return m_ptr; }
  [[nodiscard]] T* operator->() const noexcept { return m_ptr; }
  [[nodiscard]] bool IsValid() const noexcept { return m_ptr != nullptr; }

  [[nodiscard]] T* const* GetAddressOf() const noexcept { return &m_ptr; }

 private:
  T* m_ptr = nullptr;
};

}  // namespace common

using common::ComPtr;

}  // namespace noadime

#endif  // NOADIME_COMMON_COMPTR_H_
