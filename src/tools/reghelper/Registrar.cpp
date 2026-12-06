// SPDX-License-Identifier: GPL-3.0-only
//
// NoAdIME - Windows 10/11 本地中英文输入法（TSF）
// Copyright (C) 2026 NoAdIME contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 3 only.
// See LICENSE for the full text.

#include "tools/reghelper/Registrar.h"

#include <msctf.h>
#include <shlobj.h>
#include <windows.h>

#include "common/FileUtil.h"
#include "common/Log.h"
#include "tools/reghelper/RegPaths.h"

namespace noadime {
namespace reghelper {
namespace {

/// COM 以 STA 初始化；实际进程若已以其他模式初始化，仍可使用已存在的套间。
class ComApartment {
 public:
  ComApartment() noexcept {
    const HRESULT hr = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    m_usable = SUCCEEDED(hr);
    m_uninitialize = m_usable;
  }

  ~ComApartment() {
    if (m_uninitialize) {
      ::CoUninitialize();
    }
  }

  ComApartment(const ComApartment&) = delete;
  ComApartment& operator=(const ComApartment&) = delete;

  [[nodiscard]] bool Usable() const noexcept { return m_usable; }

 private:
  bool m_usable = false;
  bool m_uninitialize = false;
};

/// 64 位系统只由 64 位助手登记系统级 Profile；32 位系统由唯一的 x86 助手登记。
/// 这样安装器照常运行两套助手时，不会对同一 Profile 做两次注册/注销。
bool IsNativeRegistrationProcess() noexcept {
#if defined(_WIN64)
  return true;
#else
  BOOL wow64 = FALSE;
  return ::IsWow64Process(::GetCurrentProcess(), &wow64) != FALSE && wow64 == FALSE;
#endif
}

bool IsDuplicateRegistration(HRESULT hr) noexcept {
  return hr == S_FALSE || hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
}

bool WriteCurrentUserDword(const wchar_t* subKey, const wchar_t* valueName,
                           DWORD value) noexcept {
  HKEY key = nullptr;
  if (::RegCreateKeyExW(HKEY_CURRENT_USER, subKey, 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  DWORD existing = 0;
  DWORD bytes = sizeof(existing);
  DWORD type = 0;
  const LSTATUS readStatus = ::RegQueryValueExW(key, valueName, nullptr, &type,
                                                reinterpret_cast<LPBYTE>(&existing), &bytes);
  if (readStatus == ERROR_SUCCESS && type == REG_DWORD && existing == value) {
    ::RegCloseKey(key);
    return true;
  }
  const LSTATUS status = ::RegSetValueExW(key, valueName, 0, REG_DWORD,
                                          reinterpret_cast<const BYTE*>(&value), sizeof(value));
  ::RegCloseKey(key);
  return status == ERROR_SUCCESS;
}

bool VerifyCurrentUserDword(const wchar_t* subKey, const wchar_t* valueName,
                            DWORD expected) noexcept {
  HKEY key = nullptr;
  if (::RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
    return false;
  }
  DWORD value = 0;
  DWORD bytes = sizeof(value);
  DWORD type = 0;
  const LSTATUS status = ::RegQueryValueExW(key, valueName, nullptr, &type,
                                            reinterpret_cast<LPBYTE>(&value), &bytes);
  ::RegCloseKey(key);
  return status == ERROR_SUCCESS && type == REG_DWORD && value == expected;
}

void DeleteCurrentUserValue(const wchar_t* subKey, const wchar_t* valueName) noexcept {
  HKEY key = nullptr;
  if (::RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
    ::RegDeleteValueW(key, valueName);
    ::RegCloseKey(key);
  }
}

bool RegisterProfileWithTsfApi(const std::wstring& installDir) noexcept {
  if (!IsNativeRegistrationProcess()) {
    return true;
  }
  ComApartment apartment;
  if (!apartment.Usable()) {
    NA_LOG_E(ErrorCode::InstallRegisterFailed, "TSF profile registration: COM unavailable");
    return false;
  }

  // 类别由 CategoryMgr 登记，避免手写 `Category\Item` 的私有不完整布局。
  ITfCategoryMgr* categoryMgr = nullptr;
  HRESULT hr = ::CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfCategoryMgr, reinterpret_cast<void**>(&categoryMgr));
  if (FAILED(hr) || categoryMgr == nullptr) {
    NA_LOG_EC(ErrorCode::InstallRegisterFailed, "category manager unavailable", "hr",
              static_cast<long long>(hr));
    return false;
  }
  for (const GUID& category : {kCatTipKeyboardValue, kCatDisplayAttributeProviderValue}) {
    hr = categoryMgr->RegisterCategory(kTipClsidValue, category, kTipClsidValue);
    if (FAILED(hr) && !IsDuplicateRegistration(hr)) {
      categoryMgr->Release();
      NA_LOG_EC(ErrorCode::InstallRegisterFailed, "TSF category registration failed", "hr",
                static_cast<long long>(hr));
      return false;
    }
  }
  categoryMgr->Release();

  ITfInputProcessorProfileMgr* profileMgr = nullptr;
  hr = ::CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                          IID_ITfInputProcessorProfileMgr,
                          reinterpret_cast<void**>(&profileMgr));
  if (FAILED(hr) || profileMgr == nullptr) {
    NA_LOG_EC(ErrorCode::InstallRegisterFailed, "TSF profile manager unavailable", "hr",
              static_cast<long long>(hr));
    return false;
  }

  // 已存在的 Profile 不删除重建：直接注册表项已刷新描述/图标，删除反而会在
  // 后续注册失败时丢失升级前状态。仅首次安装时调用 RegisterProfile。
  TF_INPUTPROCESSORPROFILE existing{};
  hr = profileMgr->GetProfile(TF_PROFILETYPE_INPUTPROCESSOR, kChineseLangId, kTipClsidValue,
                              kProfileGuidValue, nullptr, &existing);
  if (FAILED(hr)) {
    const std::wstring iconPath = JoinPath(installDir, kIconFileName);
    hr = profileMgr->RegisterProfile(
        kTipClsidValue, kChineseLangId, kProfileGuidValue, kProfileDescription,
        static_cast<ULONG>(::wcslen(kProfileDescription)), iconPath.c_str(),
        static_cast<ULONG>(iconPath.size()), 0, nullptr, 0, TRUE, 0);
  }
  profileMgr->Release();
  if (FAILED(hr)) {
    NA_LOG_EC(ErrorCode::InstallRegisterFailed, "TSF profile registration failed", "hr",
              static_cast<long long>(hr));
    return false;
  }

  // RegisterProfile 负责系统定义；EnableLanguageProfile 负责当前用户语言列表。
  ITfInputProcessorProfiles* profiles = nullptr;
  hr = ::CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                          IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
  if (FAILED(hr) || profiles == nullptr) {
    NA_LOG_EC(ErrorCode::InstallRegisterFailed, "input processor profiles unavailable", "hr",
              static_cast<long long>(hr));
    return false;
  }
  BOOL enabled = FALSE;
  hr = profiles->IsEnabledLanguageProfile(kTipClsidValue, kChineseLangId, kProfileGuidValue,
                                          &enabled);
  if (FAILED(hr) || enabled == FALSE) {
    hr = profiles->EnableLanguageProfile(kTipClsidValue, kChineseLangId, kProfileGuidValue, TRUE);
  }
  profiles->Release();
  if (FAILED(hr)) {
    NA_LOG_EC(ErrorCode::InstallRegisterFailed, "enable TSF profile failed", "hr",
              static_cast<long long>(hr));
    return false;
  }
  // Win10/11 的语言条以 `InputMethodTips` 为最终安装集合。TSF 的
  // IsEnabledLanguageProfile 可能已返回 TRUE，而该值仍不存在。
  if (!WriteCurrentUserDword(kUserLanguageProfileKey, kUserInputMethodTip, 1)) {
    NA_LOG_E(ErrorCode::InstallRegisterFailed,
             "current user InputMethodTips registration failed");
    return false;
  }
  return true;
}

void UnregisterProfileWithTsfApi() noexcept {
  if (!IsNativeRegistrationProcess()) {
    return;
  }
  ComApartment apartment;
  if (!apartment.Usable()) {
    return;
  }

  ITfInputProcessorProfiles* profiles = nullptr;
  HRESULT hr = ::CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
  if (SUCCEEDED(hr) && profiles != nullptr) {
    profiles->EnableLanguageProfile(kTipClsidValue, kChineseLangId, kProfileGuidValue, FALSE);
    profiles->Release();
  }

  ITfInputProcessorProfileMgr* profileMgr = nullptr;
  hr = ::CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                          IID_ITfInputProcessorProfileMgr,
                          reinterpret_cast<void**>(&profileMgr));
  if (SUCCEEDED(hr) && profileMgr != nullptr) {
    profileMgr->UnregisterProfile(kTipClsidValue, kChineseLangId, kProfileGuidValue, 0);
    profileMgr->Release();
  }

  ITfCategoryMgr* categoryMgr = nullptr;
  hr = ::CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,
                          reinterpret_cast<void**>(&categoryMgr));
  if (SUCCEEDED(hr) && categoryMgr != nullptr) {
    for (const GUID& category : {kCatTipKeyboardValue, kCatDisplayAttributeProviderValue}) {
      categoryMgr->UnregisterCategory(kTipClsidValue, category, kTipClsidValue);
    }
    categoryMgr->Release();
  }
  DeleteCurrentUserValue(kUserLanguageProfileKey, kUserInputMethodTip);
}

bool VerifyProfileWithTsfApi() noexcept {
  if (!IsNativeRegistrationProcess()) {
    return true;
  }
  ComApartment apartment;
  if (!apartment.Usable()) {
    return false;
  }
  ITfInputProcessorProfiles* profiles = nullptr;
  const HRESULT hr =
      ::CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                         IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
  if (FAILED(hr) || profiles == nullptr) {
    return false;
  }
  BOOL enabled = FALSE;
  const HRESULT enabledHr = profiles->IsEnabledLanguageProfile(
      kTipClsidValue, kChineseLangId, kProfileGuidValue, &enabled);
  profiles->Release();
  if (FAILED(enabledHr) || enabled == FALSE) {
    NA_LOG_EC(ErrorCode::InstallRegisterFailed, "TSF profile not enabled for current user", "hr",
              static_cast<long long>(enabledHr));
    return false;
  }
  if (!VerifyCurrentUserDword(kUserLanguageProfileKey, kUserInputMethodTip, 1)) {
    NA_LOG_E(ErrorCode::InstallRegisterFailed,
             "TSF profile is enabled but missing from current user input methods");
    return false;
  }
  return true;
}

/// 本进程位宽对应的 DLL 名（2.6 产物命名）。
const wchar_t* OwnDllName() noexcept {
#if defined(_M_X64) || defined(_M_ARM64)
  return L"noadime-tsf-x64.dll";
#else
  return L"noadime-tsf-x86.dll";
#endif
}

/// "另一侧"视图标志在 `DeleteAllKeys()` 里以循环方式显式覆盖两套 WOW64 视图，
/// 因此不再需要单独的 `OtherView()` 辅助函数（避免未使用函数的 /W4 告警）。

/// 写字符串值；已相同则跳过（幂等）。`changed` 返回是否真的写入。
bool WriteString(const wchar_t* subKey, const wchar_t* valueName, const wchar_t* value,
                 REGSAM view, bool* changed) noexcept {
  if (changed != nullptr) {
    *changed = false;
  }
  HKEY key = nullptr;
  if (::RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, nullptr, 0,
                        KEY_READ | KEY_WRITE | view, nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  // 先比较。
  wchar_t existing[1024] = {};
  DWORD bytes = sizeof(existing) - sizeof(wchar_t);
  DWORD type = 0;
  const LSTATUS readStatus =
      ::RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(existing), &bytes);
  if (readStatus == ERROR_SUCCESS && type == REG_SZ && ::wcscmp(existing, value) == 0) {
    ::RegCloseKey(key);
    return true;
  }
  const DWORD valueBytes =
      static_cast<DWORD>((::wcslen(value) + 1) * sizeof(wchar_t));
  const LSTATUS status = ::RegSetValueExW(key, valueName, 0, REG_SZ,
                                          reinterpret_cast<const BYTE*>(value), valueBytes);
  ::RegCloseKey(key);
  if (status != ERROR_SUCCESS) {
    return false;
  }
  if (changed != nullptr) {
    *changed = true;
  }
  return true;
}

/// 写 DWORD 值；已相同则跳过（幂等）。
bool WriteDword(const wchar_t* subKey, const wchar_t* valueName, DWORD value, REGSAM view,
                bool* changed) noexcept {
  if (changed != nullptr) {
    *changed = false;
  }
  HKEY key = nullptr;
  if (::RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, nullptr, 0,
                        KEY_READ | KEY_WRITE | view, nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  DWORD existing = 0;
  DWORD bytes = sizeof(existing);
  DWORD type = 0;
  const LSTATUS readStatus = ::RegQueryValueExW(key, valueName, nullptr, &type,
                                                reinterpret_cast<LPBYTE>(&existing), &bytes);
  if (readStatus == ERROR_SUCCESS && type == REG_DWORD && existing == value) {
    ::RegCloseKey(key);
    return true;
  }
  const LSTATUS status = ::RegSetValueExW(key, valueName, 0, REG_DWORD,
                                          reinterpret_cast<const BYTE*>(&value), sizeof(value));
  ::RegCloseKey(key);
  if (status != ERROR_SUCCESS) {
    return false;
  }
  if (changed != nullptr) {
    *changed = true;
  }
  return true;
}

/// 读取字符串值（校验用）。
bool ReadString(const wchar_t* subKey, const wchar_t* valueName, REGSAM view,
                std::wstring* out) noexcept {
  if (out == nullptr) {
    return false;
  }
  HKEY key = nullptr;
  if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, KEY_READ | view, &key) != ERROR_SUCCESS) {
    return false;
  }
  wchar_t buffer[1024] = {};
  DWORD bytes = sizeof(buffer) - sizeof(wchar_t);
  DWORD type = 0;
  const LSTATUS status = ::RegQueryValueExW(key, valueName, nullptr, &type,
                                            reinterpret_cast<LPBYTE>(buffer), &bytes);
  ::RegCloseKey(key);
  if (status != ERROR_SUCCESS || type != REG_SZ) {
    return false;
  }
  *out = buffer;
  return true;
}

/// 读取 DWORD（校验用）。
bool ReadDword(const wchar_t* subKey, const wchar_t* valueName, REGSAM view, DWORD* out) noexcept {
  if (out == nullptr) {
    return false;
  }
  HKEY key = nullptr;
  if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, KEY_READ | view, &key) != ERROR_SUCCESS) {
    return false;
  }
  DWORD value = 0;
  DWORD bytes = sizeof(value);
  DWORD type = 0;
  const LSTATUS status = ::RegQueryValueExW(key, valueName, nullptr, &type,
                                            reinterpret_cast<LPBYTE>(&value), &bytes);
  ::RegCloseKey(key);
  if (status != ERROR_SUCCESS || type != REG_DWORD) {
    return false;
  }
  *out = value;
  return true;
}

/// 差异生效通知（语言栏/CTF 缓存刷新）。
void NotifyShell() noexcept {
  ::SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  DWORD_PTR result = 0;
  ::SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                        reinterpret_cast<LPARAM>(L"Software\\Microsoft\\CTF"),
                        SMTO_ABORTIFHUNG, 1000, &result);
}

/// 删除本 TIP 的两棵子树（当前视图 + 两套 WOW64 视图）。
void DeleteAllKeys() noexcept {
  ::RegDeleteTreeW(HKEY_LOCAL_MACHINE, kClsidKey);
  ::RegDeleteTreeW(HKEY_LOCAL_MACHINE, kCtfTipKey);
  for (const REGSAM view : {static_cast<REGSAM>(KEY_WOW64_32KEY),
                            static_cast<REGSAM>(KEY_WOW64_64KEY)}) {
    HKEY tipParent = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\CTF\\TIP", 0,
                        KEY_ALL_ACCESS | view, &tipParent) == ERROR_SUCCESS) {
      ::RegDeleteTreeW(tipParent, kTipClsid);
      ::RegCloseKey(tipParent);
    }
    HKEY classesParent = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Classes\\CLSID", 0,
                        KEY_ALL_ACCESS | view, &classesParent) == ERROR_SUCCESS) {
      ::RegDeleteTreeW(classesParent, kTipClsid);
      ::RegCloseKey(classesParent);
    }
  }
}

/// 回滚：删掉本 TIP 刚写下的全部注册项（P0-45 失败注入点之一）。
void Rollback() noexcept {
  DeleteAllKeys();
}

}  // namespace

ErrorCode Registrar::Register(const std::wstring& installDir) noexcept {
  if (installDir.empty()) {
    return ErrorCode::InstallBadPath;
  }
  const std::wstring dllPath = JoinPath(installDir, OwnDllName());
  if (!FileExists(dllPath)) {
    NA_LOG_EP(ErrorCode::InstallFileOpFailed, "text service DLL missing", dllPath.c_str());
    return ErrorCode::InstallFileOpFailed;
  }
  const std::wstring iconPath = JoinPath(installDir, kIconFileName);

  bool ok = true;
  // ── 1) COM 注册（本视图）
  ok = ok && WriteString(kClsidKey, L"", kTextServiceName, 0, nullptr);
  ok = ok && WriteString(kInprocServer32Key, L"", dllPath.c_str(), 0, nullptr);
  ok = ok && WriteString(kInprocServer32Key, L"ThreadingModel", kThreadingModel, 0, nullptr);

  // ── 2) CTF 类别与语言配置（两个视图都写）
  for (const REGSAM view : {static_cast<REGSAM>(KEY_WOW64_32KEY),
                            static_cast<REGSAM>(KEY_WOW64_64KEY)}) {
    ok = ok && WriteDword(kCtfTipKey, L"Enable", 1, view, nullptr);
    ok = ok && WriteDword(kCtfCategoryKeyboardKey, L"Enable", 1, view, nullptr);
    ok = ok && WriteDword(kCtfCategoryDisplayAttributeKey, L"Enable", 1, view, nullptr);
    ok = ok && WriteDword(kCtfLanguageRootKey, L"Enable", 1, view, nullptr);
    ok = ok && WriteString(kCtfLanguageProfileKey, L"Description", kProfileDescription, view,
                           nullptr);
    ok = ok && WriteString(kCtfLanguageProfileKey, L"IconFile", iconPath.c_str(), view, nullptr);
    ok = ok && WriteDword(kCtfLanguageProfileKey, L"IconIndex", 0, view, nullptr);
    ok = ok && WriteDword(kCtfLanguageProfileKey, L"Enable", 1, view, nullptr);
  }

  if (!ok) {
    NA_LOG_E(ErrorCode::InstallRegisterFailed, "registry write failed; rolling back");
    Rollback();
    return ErrorCode::InstallRegisterFailed;
  }
  if (!RegisterProfileWithTsfApi(installDir)) {
    Rollback();
    return ErrorCode::InstallRegisterFailed;
  }
  NotifyShell();
  return ErrorCode::Ok;
}

ErrorCode Registrar::Unregister() noexcept {
  // 本视图 + 另两个 WOW64 视图都要清（A3：注销/重启后残留为 0）。
  UnregisterProfileWithTsfApi();
  DeleteAllKeys();
  NotifyShell();
  return ErrorCode::Ok;
}

ErrorCode Registrar::Verify(const std::wstring& installDir) noexcept {
  if (installDir.empty()) {
    return ErrorCode::InstallBadPath;
  }
  std::wstring registeredDll;
  if (!ReadString(kInprocServer32Key, L"", 0, &registeredDll)) {
    NA_LOG_E(ErrorCode::InstallRegisterFailed, "InprocServer32 value missing");
    return ErrorCode::InstallRegisterFailed;
  }
  const std::wstring expected = JoinPath(installDir, OwnDllName());
  if (_wcsicmp(registeredDll.c_str(), expected.c_str()) != 0) {
    NA_LOG_EP(ErrorCode::InstallRegisterFailed, "InprocServer32 mismatch", registeredDll.c_str());
    return ErrorCode::InstallRegisterFailed;
  }
  DWORD enable = 0;
  if (!ReadDword(kCtfTipKey, L"Enable", 0, &enable) || enable != 1) {
    NA_LOG_E(ErrorCode::InstallRegisterFailed, "CTF TIP Enable missing");
    return ErrorCode::InstallRegisterFailed;
  }
  // DLL 可加载性（P0-36：双宿主加载的前提）。
  HMODULE module = ::LoadLibraryExW(expected.c_str(), nullptr,
                                    LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
  if (module == nullptr) {
    NA_LOG_EP(ErrorCode::InstallFileOpFailed, "text service DLL cannot be loaded",
              expected.c_str());
    return ErrorCode::InstallFileOpFailed;
  }
  ::FreeLibrary(module);

  // 词库存在性：`dict\main.dict` 必须存在且非空。
  // 这条是"装完能不能用"的必要条件，和 DLL 能不能加载同级 —— 词库缺失时注册
  // 一切正常、语言列表里也有条目，只是打任何编码都没有候选，用户看到的是
  // "输入法坏了"，而只看注册项和 DLL 的自检会放行。
  // 只做存在性 + 非空：crc / entries / syllables 这些**格式**合法性由 dictc 和
  // 单测负责。让注册助手去解析 main.dict 会把 TSF 注册和词典格式耦死，格式一
  // 升级注册助手就得跟着改（ARCHITECTURE §12 / §13 已写明这个边界）。
  const std::wstring mainDict = JoinPath(JoinPath(installDir, L"dict"), L"main.dict");
  WIN32_FILE_ATTRIBUTE_DATA dictAttrs = {};
  if (::GetFileAttributesExW(mainDict.c_str(), GetFileExInfoStandard, &dictAttrs) == FALSE) {
    NA_LOG_EP(ErrorCode::InstallFileOpFailed, "dictionary missing", mainDict.c_str());
    return ErrorCode::InstallFileOpFailed;
  }
  const ULONGLONG dictBytes =
      (static_cast<ULONGLONG>(dictAttrs.nFileSizeHigh) << 32) | dictAttrs.nFileSizeLow;
  if (dictBytes == 0) {
    NA_LOG_EP(ErrorCode::InstallFileOpFailed, "dictionary is empty", mainDict.c_str());
    return ErrorCode::InstallFileOpFailed;
  }
  if (!VerifyProfileWithTsfApi()) {
    return ErrorCode::InstallRegisterFailed;
  }
  return ErrorCode::Ok;
}

}  // namespace reghelper
}  // namespace noadime
