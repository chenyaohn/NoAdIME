; SPDX-License-Identifier: GPL-3.0-only
;
; NoAdIME - Windows 10/11 本地中英文输入法（TSF）
; Copyright (C) 2026 NoAdIME contributors
;
; 主安装脚本（ARCHITECTURE 10.3 / 12.8 / T05-S3）。
;
; 事务模型：
;   [P] 预检 → [S] 解包到 .staging → [C1..C3] 提交 → [R] 注册 → [V] 自检 → [F] 收尾
;   任一步失败 → 跳到 rollback.nsh 的 [X] 序列，恢复安装前状态（P0-45）。
; 卸载保护（A5）：一次确认列明四项用户数据，取消则全部保留，**禁止部分删除**。

Unicode true

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "WinVer.nsh"

!define APP_NAME "NoAdIME"
!define APP_PUBLISHER "NoAdIME contributors"
!define APP_VERSION "1.1.0"
!define TIP_CLSID "{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\NoAdIME"
!define APP_KEY "Software\NoAdIME"
!define STAGING_DIR ".staging"
!define BACKUP_DIR ".backup"
!define KEEP_DATA_DIR ".keep-data"
!define KEEP_DICT_DIR ".keep-dict"

Name "${APP_NAME} ${APP_VERSION}"
BrandingText "${APP_NAME} ${APP_VERSION}"
OutFile "..\dist\NoAdIME-${APP_VERSION}-setup.exe"
InstallDir "D:\NoAdIME"
InstallDirRegKey HKLM "${UNINST_KEY}" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
SetCompressorDictSize 64
CRCCheck on

; 用户数据删除开关：1 = 用户明确选择删除；0 = 保留（默认）。
Var DeleteUserData
; 卸载选项页的两个单选按钮。
Var UninstallKeepRadio
Var UninstallRemoveRadio
; 路径校验失败标记
Var PathRejected
; 卸载后是否还有模块被宿主进程占用、只能靠重启删除（1 = 有）。
; 用来决定卸载完成弹窗里要不要追加"重启后自动清除"的说明。
Var RebootPending

; 注意：文件名不能叫 pages.nsh —— MUI2.nsh 内部 `!include "Pages.nsh"`，
; Windows 大小写不敏感，会命中本目录的同名文件，导致 MUI 的页面宏全部未定义。
!include "ui-pages.nsh"
!include "install-commit.nsh"
!include "rollback.nsh"
!include "uninstall.nsh"

Function .onInit
  StrCpy $DeleteUserData "0"
  StrCpy $PathRejected "0"

  ; 仅支持 Windows 10/11（需求基线；Win7 明确不在范围内）。
  ${IfNot} ${AtLeastWin10}
    MessageBox MB_ICONSTOP "NoAdIME requires Windows 10 or Windows 11."
    Abort
  ${EndIf}

  ; 已安装过则沿用上次目录。
  ReadRegStr $0 HKLM "${UNINST_KEY}" "InstallDir"
  ; 用户选择“保留”卸载后，Uninstall 键会正常消失，但 APP_KEY 保留安装路径，
  ; 使下一次安装能直接覆盖同一目录并沿用 data/dict。
  ${If} $0 == ""
    ReadRegStr $0 HKLM "${APP_KEY}" "InstallDir"
  ${EndIf}
  ${If} $0 != ""
    StrCpy $INSTDIR $0
  ${EndIf}
FunctionEnd

Function .onInstSuccess
  ; 语言栏/CTF 缓存需要注销或重启后才完全刷新（A3 判定口径）。
  MessageBox MB_ICONINFORMATION|MB_OK \
    "NoAdIME has been installed.$\r$\n$\r$\nWindows may need a sign-out or restart before the input method appears in the language list."
FunctionEnd

Section "NoAdIME" SecMain
  Call PrecheckInstall
  ${If} $PathRejected == "1"
    Abort
  ${EndIf}
  ; 预检的失败必须由这里收口：PrecheckInstall 通过 $0 报告结果，
  ; 而下面 CommitPayload / RegisterTips / VerifyInstall 每个函数开头都会把
  ; $0 重置成 "0"。少了这两行，预检失败（22 缺管理员 / 23 磁盘不足）会被
  ; 下一次赋值直接抹掉，安装照常往下走，只在最后留下一个莫名的退出码。
  ${If} $0 != "0"
    Abort
  ${EndIf}

  Call StagePayload
  Call CommitPayload
  ${If} $0 != "0"
    Call RollbackAll
    SetErrorLevel 21
    Abort
  ${EndIf}

  Call RegisterTips
  ${If} $0 != "0"
    Call RollbackAll
    SetErrorLevel 21
    Abort
  ${EndIf}

  Call VerifyInstall
  ${If} $0 != "0"
    Call RollbackAll
    SetErrorLevel 21
    Abort
  ${EndIf}

  Call FinalizeInstall
SectionEnd

Section "Uninstall"
  Call un.UninstallMain
SectionEnd
