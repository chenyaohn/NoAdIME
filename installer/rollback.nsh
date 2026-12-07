; SPDX-License-Identifier: GPL-3.0-only
;
; NoAdIME - Windows 10/11 本地中英文输入法（TSF）
; Copyright (C) 2026 NoAdIME contributors
;
; [X] 回滚序列与错误码文案（ARCHITECTURE 10.3 / P1-05）。
;
; 触发点（P0-45 验收要求的三个注入失败位置）：
;   1. [R] 任一注册步失败
;   2. [C3] 复制阶段失败
;   3. [V] 自检失败
; 三种情况都必须恢复到"安装前状态"：注册项清空、新文件删除、旧文件还原、
; 用户数据目录（data / dict\user.dict）原样保留。

!include "LogicLib.nsh"
!include "FileFunc.nsh"

Function RestorePreviousInstallState
  StrCpy $R5 "0"
  DeleteRegKey HKLM "${UNINST_KEY}"
  ClearErrors
  DeleteRegKey HKLM "${APP_KEY}"
  ClearErrors

  ${If} $PreviousInstallPresent == "1"
    WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "$PreviousDisplayName"
    WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "$PreviousDisplayVersion"
    WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "$PreviousPublisher"
    WriteRegStr HKLM "${UNINST_KEY}" "InstallDir" "$PreviousInstallDir"
    WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$PreviousDisplayIcon"
    WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" "$PreviousUninstallString"
    WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" "$PreviousNoModify"
    WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" "$PreviousNoRepair"
    WriteRegStr HKLM "${APP_KEY}" "InstallDir" "$PreviousAppInstallDir"
    IfErrors 0 +2
      StrCpy $R5 "1"
  ${EndIf}
FunctionEnd

Function RollbackAll
  StrCpy $R6 "0"

  ; 1) 先注销两个位宽（即使从未注册成功，也执行一次，保证幂等）
  ${If} ${FileExists} "$INSTDIR\noadime-reg-x64.exe"
    ExecWait '"$INSTDIR\noadime-reg-x64.exe" unregister' $1
    ${If} $1 != "0"
      StrCpy $R6 "1"
    ${EndIf}
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\noadime-reg-x86.exe"
    ExecWait '"$INSTDIR\noadime-reg-x86.exe" unregister' $2
    ${If} $2 != "0"
      StrCpy $R6 "1"
    ${EndIf}
  ${EndIf}

  ; 2) 删除本次新写入的文件（按 payload.list 的白名单，避免误删用户数据）
  ClearErrors
  Delete "$INSTDIR\noadime-tsf-x64.dll"
  Delete "$INSTDIR\noadime-tsf-x86.dll"
  Delete "$INSTDIR\noadime-reg-x64.exe"
  Delete "$INSTDIR\noadime-reg-x86.exe"
  Delete "$INSTDIR\noadime-settings.exe"
  Delete "$SMPROGRAMS\NoAdIME\NoAdIME 设置.lnk"
  RMDir "$SMPROGRAMS\NoAdIME"
  Delete "$INSTDIR\noadime-dict-x64.exe"
  Delete "$INSTDIR\noadime-dict-x86.exe"
  Delete "$INSTDIR\noadime.ico"
  ; 不能 RMDir /r dict：dict\user.dict 是用户数据，回滚的承诺是"用户数据原样保留"。
  ; （第 4 步会在需要时从 .keep-dict 还原它，先删掉就还原不回来了。）
  Delete "$INSTDIR\dict\main.dict"
  Delete "$INSTDIR\dict\scheme.bin"
  Delete "$INSTDIR\dict\BUILD-NOTES.txt"
  Delete "$INSTDIR\config\build.ver"
  RMDir "$INSTDIR\config"
  IfErrors 0 +2
    StrCpy $R6 "1"

  ; 3) 还原备份的旧程序文件
  ${If} ${FileExists} "$INSTDIR\${BACKUP_DIR}\*.*"
    ClearErrors
    CopyFiles /SILENT "$INSTDIR\${BACKUP_DIR}\*.*" "$INSTDIR"
    IfErrors 0 +2
      StrCpy $R6 "1"
    ClearErrors
    RMDir /r "$INSTDIR\${BACKUP_DIR}"
    IfErrors 0 +2
      StrCpy $R6 "1"
  ${EndIf}

  ; 4) 还原用户数据目录（升级场景）
  ${If} ${FileExists} "$INSTDIR\${KEEP_DATA_DIR}\*.*"
    ClearErrors
    Rename "$INSTDIR\${KEEP_DATA_DIR}" "$INSTDIR\data"
    IfErrors 0 +2
      StrCpy $R6 "1"
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\${KEEP_DICT_DIR}\user.dict"
    ClearErrors
    CreateDirectory "$INSTDIR\dict"
    ; CopyFiles 的目标参数是目录（同 install-commit.nsh 里那处 bug 的成因）。
    CopyFiles /SILENT "$INSTDIR\${KEEP_DICT_DIR}\user.dict" "$INSTDIR\dict"
    IfErrors 0 +2
      StrCpy $R6 "1"
    ${IfNot} ${FileExists} "$INSTDIR\dict\user.dict"
      StrCpy $R6 "1"
    ${EndIf}
    ClearErrors
    RMDir /r "$INSTDIR\${KEEP_DICT_DIR}"
    IfErrors 0 +2
      StrCpy $R6 "1"
  ${EndIf}

  ; 5) 清理 staging
  ClearErrors
  RMDir /r "$INSTDIR\${STAGING_DIR}"
  IfErrors 0 +2
    StrCpy $R6 "1"

  ; 全新安装失败时，删除本次由样例复制出的短语文件；升级失败则保留用户数据。
  ${If} $PreviousInstallPresent == "0"
    Delete "$INSTDIR\data\custom_phrases.txt"
    ${If} ${FileExists} "$INSTDIR\data\custom_phrases.txt"
      StrCpy $R6 "1"
    ${EndIf}
  ${EndIf}

  ; 5a) 中间目录的空壳也要清掉（实测：一次失败的安装留下空的 .keep-data）。
  ; 这里**只能**用不带 /r 的 RMDir：还原失败时 .keep-data 里可能还压着
  ; 用户数据（data\ 本来是 Rename 进去的），递归删就等于回滚把用户数据删了 ——
  ; 而回滚的承诺恰恰是"用户数据原样保留"。目录为空时静默删掉，非空时留着。
  RMDir "$INSTDIR\${KEEP_DATA_DIR}"
  RMDir "$INSTDIR\${KEEP_DICT_DIR}"

  ; 5b) 安装前目录不存在的话，回滚后必须也"不存在"。
  ; payload.list 里的文档类文件原来没有列进本函数，一次失败安装会在
  ; D:\NoAdIME 里留下 LICENSE / README.md / BUILD-NOTES.md / LICENSES.md /
  ; custom_phrases.sample.txt / import-dict.cmd 六个文件和 data\logs、dict\、
  ; tools\ 三个空目录 —— 那已经不是"恢复到安装前状态"了。
  ; 全部逐文件点名删；空目录用不带 /r 的 RMDir，非空（有用户数据）就留着。
  ClearErrors
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\LICENSES.md"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\BUILD-NOTES.md"
  Delete "$INSTDIR\custom_phrases.sample.txt"
  Delete "$INSTDIR\import-dict.cmd"
  Delete "$INSTDIR\dict\BUILD-NOTES.txt"
  IfErrors 0 +2
    StrCpy $R6 "1"
  RMDir "$INSTDIR\data\logs"
  RMDir "$INSTDIR\data"
  RMDir "$INSTDIR\dict"
  RMDir "$INSTDIR\tools"
  RMDir "$INSTDIR"

  ; 6) 结论（P1-05：必须给出"已回滚"的明确结论 + 错误码）
  Call RestorePreviousInstallState
  ${If} $R5 != "0"
    StrCpy $R6 "1"
  ${EndIf}
  ${If} $R6 == "0"
    MessageBox MB_ICONSTOP|MB_OK \
      "Installation failed and the previous state has been restored (rollback completed).$\r$\n$\r$\nError code: 21 (InstallRegisterFailed / InstallFileOpFailed).$\r$\nSee data\logs\noadime.log for details."
  ${Else}
    MessageBox MB_ICONSTOP|MB_OK \
      "Installation failed, but rollback was incomplete.$\r$\n$\r$\nBackups may remain in:$\r$\n$INSTDIR\${BACKUP_DIR}$\r$\n$INSTDIR\${KEEP_DATA_DIR}$\r$\n$INSTDIR\${KEEP_DICT_DIR}$\r$\n$\r$\nClose programs using the install folder and inspect those paths before retrying."
  ${EndIf}
FunctionEnd
