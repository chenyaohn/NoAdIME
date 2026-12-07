; SPDX-License-Identifier: GPL-3.0-only
;
; NoAdIME - Windows 10/11 本地中英文输入法（TSF）
; Copyright (C) 2026 NoAdIME contributors
;
; 页面定义与路径校验（ARCHITECTURE 10.2 / 12.8）。
;
; 只用 NSIS 内建指令（`StrCpy` / `StrLen` / `StrCmp`）+ 本文件内的两个小助手，
; 不依赖任何第三方 NSIS 插件（N-23 零第三方依赖）。

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "nsDialogs.nsh"

!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Install ${APP_NAME} ${APP_VERSION}"
!define MUI_WELCOMEPAGE_TEXT "A local Chinese/English input method for Windows 10/11.$\r$\n$\r$\nNo network access, no telemetry, no ads."
!define MUI_LICENSEPAGE_TEXT_TOP "Licensed under the GNU General Public License version 3 only."
!define MUI_DIRECTORYPAGE_TEXT_TOP "Choose an install folder. Drive roots and system folders are rejected."

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
UninstPage custom un.UninstallDataPage un.UninstallDataPageLeave
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

!insertmacro MUI_LANGUAGE "English"

; ---------------------------------------------------------------------------
; `IsPrefix`：$R0 = 1 表示 $INSTDIR **等于** $R1，或位于 $R1 之下（子目录）
;
; 这里原来有两处独立缺陷，一起改掉了：
;
; ① `System::Call 'kernel32::lstrcmpiA(t r3, t r1)'` 在 `Unicode true` 的安装器里
;    是错的：`System::Call` 的 `t` 类型在 Unicode 构建下是 `wchar_t*`，而
;    `lstrcmpiA` 按 `char*` 解释同一块内存 —— 宽串 `C:\Windows` 的字节是
;    `C\0:\0W\0…`，当 ANSI 读只有一个字符 `"C"`。于是**只比较了首字符**。
;    后果不是"比较不准"而是功能阻断：黑名单里 6 条前缀在 C: 盘上首字符全是
;    `C`，任何 `C:\…` 路径都被判成命中 → 装不进系统盘。
;    NSIS 的 `StrCmp` 本身大小写不敏感（敏感的是 `StrCmpS`），直接用它即可，
;    顺带消掉"依赖 kernel32 某个导出"这层。
;
; ② `StrCpy $R3 $INSTDIR $R2` 取前 N 字符再比，是**字符串前缀**不是**路径前缀**：
;    `D:\WindowsApps` 会被 `D:\Windows` 命中、`D:\ProgramDataX` 会被
;    `D:\ProgramData` 命中。所以字符相等之后还要看第 N+1 个字符是不是路径分隔符
;    （或者是字符串结束，即完全相等）。
; ---------------------------------------------------------------------------
Function IsPrefix
  ; 入参：$R1 = 前缀（非空，不带结尾反斜杠）；出参：$R0
  Push $R2
  Push $R3
  Push $R4
  StrCpy $R0 "0"
  StrLen $R2 $R1
  StrCpy $R3 $INSTDIR $R2
  StrCmp $R3 "" done          ; $INSTDIR 比前缀短 → 不是前缀
  StrCmp $R3 $R1 0 done       ; 前 N 个字符不等（大小写不敏感）
  StrCmp $INSTDIR $R1 exact   ; 完全相等 → 命中
  StrCpy $R4 $INSTDIR 1 $R2   ; 第 N+1 个字符
  StrCmp $R4 "\" hit          ; 必须是分隔符，才算"在其之下"
  Goto done
  exact:
  hit:
    StrCpy $R0 "1"
  done:
  Pop $R4
  Pop $R3
  Pop $R2
FunctionEnd

; ---------------------------------------------------------------------------
; `HasDotDot`：$R0 = 1 表示 $INSTDIR 含 ".."
; ---------------------------------------------------------------------------
Function HasDotDot
  Push $R1
  Push $R2
  Push $R3
  StrCpy $R0 "0"
  StrLen $R1 $INSTDIR
  StrCpy $R2 "0"
  loop:
    IntCmp $R2 $R1 done done
    StrCpy $R3 $INSTDIR 2 $R2
    StrCmp $R3 ".." hit
    IntOp $R2 $R2 + 1
    Goto loop
  hit:
    StrCpy $R0 "1"
  done:
  Pop $R3
  Pop $R2
  Pop $R1
FunctionEnd

; ---------------------------------------------------------------------------
; 目录安全校验：拒绝 10.2 列出的路径。交互页和安装前预检都会调用，
; 避免静默安装绕过目录页回调。
; ---------------------------------------------------------------------------
Function ValidateInstallDir
  StrCpy $PathRejected "0"

  ; ① 盘符根目录（"D:\" 长度 = 3）
  StrLen $2 "$INSTDIR"
  ${If} $2 <= 3
    StrCpy $PathRejected "1"
    Goto validate_install_dir_done
  ${EndIf}

  ; ⑤ 长度 > 200
  ${If} $2 > 200
    StrCpy $PathRejected "1"
    Goto validate_install_dir_done
  ${EndIf}

  ; ⑤ 含 ".."
  Call HasDotDot
  ${If} $R0 == "1"
    StrCpy $PathRejected "1"
    Goto validate_install_dir_done
  ${EndIf}

  ; ② %SystemRoot%（含其所有子目录）
  ReadEnvStr $R1 "SystemRoot"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      StrCpy $PathRejected "1"
      Goto validate_install_dir_done
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "windir"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      StrCpy $PathRejected "1"
      Goto validate_install_dir_done
    ${EndIf}
  ${EndIf}

  ; ③ Program Files / Program Files (x86) / ProgramW6432
  ReadEnvStr $R1 "ProgramFiles"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      StrCpy $PathRejected "1"
      Goto validate_install_dir_done
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramFiles(x86)"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      StrCpy $PathRejected "1"
      Goto validate_install_dir_done
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramW6432"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      StrCpy $PathRejected "1"
      Goto validate_install_dir_done
    ${EndIf}
  ${EndIf}

  ; ④ 系统保留目录
  ReadEnvStr $R1 "SystemDrive"
  StrCpy $R1 "$R1\ProgramData"
  Call IsPrefix
  ${If} $R0 == "1"
    StrCpy $PathRejected "1"
    Goto validate_install_dir_done
  ${EndIf}
  ReadEnvStr $R1 "SystemDrive"
  StrCpy $R1 "$R1\Users"
  Call IsPrefix
  ${If} $R0 == "1"
    StrCpy $PathRejected "1"
    Goto validate_install_dir_done
  ${EndIf}

  validate_install_dir_done:
FunctionEnd

Function .onVerifyInstDir
  Call ValidateInstallDir
  ${If} $PathRejected == "1"
    MessageBox MB_ICONEXCLAMATION|MB_OK \
      "This folder cannot be used:$\r$\n$\r$\n  - drive roots, Windows, Program Files and system-reserved folders are not allowed.$\r$\n$\r$\nPlease choose an empty folder (or create a new sub-folder such as D:\NoAdIME)."
    Abort
  ${EndIf}

  ; ⑥ 非空目录只有存在本产品的 build.ver 标记时才允许正常覆盖。
  ; 1.1.0 的删除卸载器可能在删除 build.ver 后留下 data/dict；这种旧残留没有
  ; 可验证的归属标记，因此不能静默接管。允许用户在看到准确路径和不可逆警告后
  ; 显式确认清空；默认按钮为 No。清理不使用 /REBOOTOK，避免旧路径的待删项
  ; 在重装后误删新文件。若文件仍被占用，清理失败并中止，重启后可再次尝试。
  ${If} ${FileExists} "$INSTDIR\*.*"
  ${AndIfNot} ${FileExists} "$INSTDIR\config\build.ver"
    MessageBox MB_ICONEXCLAMATION|MB_YESNO|MB_DEFBUTTON2 \
      "This folder contains files but has no NoAdIME install marker:$\r$\n$\r$\n$INSTDIR$\r$\n$\r$\nThis may be residue from an incomplete NoAdIME 1.1.0 uninstall. Choosing Yes permanently deletes ALL contents of this folder, including data and dictionaries. Back up anything you need first. Continue?" IDYES legacy_cleanup
    Abort

    legacy_cleanup:
      SetOutPath "$TEMP"
      ClearErrors
      RMDir /r "$INSTDIR"
      IfErrors legacy_cleanup_failed
      Call DirectoryExists
      ${If} $R0 == "1"
        Goto legacy_cleanup_failed
      ${EndIf}
      Goto legacy_cleanup_done

    legacy_cleanup_failed:
      MessageBox MB_ICONSTOP|MB_OK \
        "The selected folder could not be completely cleared. NoAdIME installation was stopped. Close programs using files in this folder, restart Windows if necessary, and try again."
      Abort

    legacy_cleanup_done:
  ${EndIf}
FunctionEnd
