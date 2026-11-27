// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "core/engine/FileWatcher.h"

#include <windows.h>

#include "common/Constants.h"
#include "common/Log.h"

namespace noadime {
namespace core {
namespace {

constexpr wchar_t kReloadEventGlobal[] = L"Global\\NoAdIME.Reload";
constexpr wchar_t kReloadEventLocal[] = L"Local\\NoAdIME.Reload";
constexpr DWORD kBufferBytes = 4096;
constexpr DWORD kWaitTimeoutMs = 1000;
constexpr DWORD kNotifyFlags = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE |
                               FILE_NOTIFY_CHANGE_SIZE;

}  // namespace

FileWatcher::~FileWatcher() { Stop(); }

bool FileWatcher::IssueRead() noexcept {
  if (m_dirHandle == nullptr || m_overlapped == nullptr || m_buffer == nullptr) {
    return false;
  }
  auto* overlapped = static_cast<OVERLAPPED*>(m_overlapped);
  overlapped->Internal = 0;
  overlapped->InternalHigh = 0;
  overlapped->Offset = 0;
  overlapped->OffsetHigh = 0;
  overlapped->hEvent = static_cast<HANDLE>(m_changeEvent);
  return ReadDirectoryChangesW(static_cast<HANDLE>(m_dirHandle), m_buffer, kBufferBytes, TRUE,
                               kNotifyFlags, nullptr, overlapped, nullptr) != FALSE;
}

bool FileWatcher::Start(const std::wstring& directory, FileChangeCallback callback,
                        void* context) noexcept {
  Stop();
  if (directory.empty() || callback == nullptr) {
    return false;
  }
  m_directory = directory;
  m_callback = callback;
  m_context = context;

  HANDLE dir = CreateFileW(directory.c_str(), FILE_LIST_DIRECTORY,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                           nullptr);
  if (dir == INVALID_HANDLE_VALUE) {
    NA_LOG_EP(ErrorCode::FileNotFound, "watcher cannot open directory", directory.c_str());
    return false;
  }
  m_dirHandle = dir;
  m_changeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  // 优先 Global（跨会话）；无权限时退回 Local（同会话）。
  m_reloadEvent = CreateEventW(nullptr, FALSE, FALSE, kReloadEventGlobal);
  if (m_reloadEvent == nullptr) {
    m_reloadEvent = CreateEventW(nullptr, FALSE, FALSE, kReloadEventLocal);
  }
  m_overlapped = new OVERLAPPED{};
  m_buffer = new u8[kBufferBytes]{};
  if (m_changeEvent == nullptr || m_stopEvent == nullptr || !IssueRead()) {
    Stop();
    return false;
  }

  m_running.store(true);
  m_worker = std::thread(&FileWatcher::Loop, this);
  return true;
}

void FileWatcher::Stop() noexcept {
  m_running.store(false);
  if (m_stopEvent != nullptr) {
    SetEvent(static_cast<HANDLE>(m_stopEvent));
  }
  if (m_worker.joinable()) {
    m_worker.join();
  }
  if (m_dirHandle != nullptr) {
    CancelIoEx(static_cast<HANDLE>(m_dirHandle), nullptr);
    CloseHandle(static_cast<HANDLE>(m_dirHandle));
    m_dirHandle = nullptr;
  }
  if (m_changeEvent != nullptr) {
    CloseHandle(static_cast<HANDLE>(m_changeEvent));
    m_changeEvent = nullptr;
  }
  if (m_stopEvent != nullptr) {
    CloseHandle(static_cast<HANDLE>(m_stopEvent));
    m_stopEvent = nullptr;
  }
  if (m_reloadEvent != nullptr) {
    CloseHandle(static_cast<HANDLE>(m_reloadEvent));
    m_reloadEvent = nullptr;
  }
  delete static_cast<OVERLAPPED*>(m_overlapped);
  m_overlapped = nullptr;
  delete[] m_buffer;
  m_buffer = nullptr;
}

void FileWatcher::Notify() noexcept {
  if (m_reloadEvent != nullptr) {
    SetEvent(static_cast<HANDLE>(m_reloadEvent));
  }
}

void FileWatcher::DrainChanges() noexcept {
  if (m_dirHandle == nullptr) {
    return;
  }
  const HANDLE event = static_cast<HANDLE>(m_changeEvent);
  // 等上一次 IO 完成，清事件后重新挂起监听。
  WaitForSingleObject(event, kWaitTimeoutMs);
  ResetEvent(event);
  (void)IssueRead();
}

void FileWatcher::Loop() noexcept {
  HANDLE handles[3] = {static_cast<HANDLE>(m_changeEvent), static_cast<HANDLE>(m_reloadEvent),
                       static_cast<HANDLE>(m_stopEvent)};
  DWORD handleCount = 0;
  DWORD changeIndex = 0;
  DWORD reloadIndex = 0;
  DWORD stopIndex = 0;
  if (m_reloadEvent != nullptr) {
    changeIndex = 0;
    reloadIndex = 1;
    stopIndex = 2;
    handleCount = 3;
  } else {
    changeIndex = 0;
    stopIndex = 1;
    handleCount = 2;
    reloadIndex = 0xFFFFFFFFu;
  }

  while (m_running.load()) {
    const DWORD waitResult = WaitForMultipleObjects(handleCount, handles, FALSE, kWaitTimeoutMs);
    if (!m_running.load()) {
      break;
    }
    if (waitResult == WAIT_OBJECT_0 + stopIndex) {
      break;
    }
    if (waitResult == WAIT_OBJECT_0 + changeIndex) {
      // 文件系统变更：防抖 kDebounceMs（期间可被 stop 事件打断）
      WaitForSingleObject(static_cast<HANDLE>(m_stopEvent), static_cast<DWORD>(kDebounceMs));
      if (!m_running.load()) {
        break;
      }
      DrainChanges();
      if (m_callback != nullptr) {
        m_callback(m_context);
      }
      continue;
    }
    if (reloadIndex != 0xFFFFFFFFu && waitResult == WAIT_OBJECT_0 + reloadIndex) {
      // 命名事件：立即重载，不等文件系统通知
      if (m_callback != nullptr) {
        m_callback(m_context);
      }
    }
  }
}

}  // namespace core
}  // namespace noadime
