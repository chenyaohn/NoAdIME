; SPDX-License-Identifier: GPL-3.0-only
;
; NoAdIME - Windows 10/11 本地中英文输入法（TSF）
; Copyright (C) 2026 NoAdIME contributors
;
; 卸载序列（ARCHITECTURE 10.4 / 12.8 / 裁决 A5）。
;
; 卸载策略：
;   - 交互式卸载先显示独立选项页，选择“保留”或“全部删除”；
;   - 保留 → 用户数据与安装文件夹均保留，config\build.ver 也保留为下次覆盖安装的标记；
;   - 删除 → 四项用户数据与整个安装文件夹递归删除，禁止部分删除；
;   - `main.dict` 属于程序数据，随程序一起删除，不在保护范围内；
;   - 禁止部分删除（不存在"删词频但留词库"这种状态）。
; A3 判定口径：注销/重启后无条目 + 注册表两处残留 0 + 安装目录残留 0。

!include "LogicLib.nsh"
!include "FileFunc.nsh"

Function un.onInit
  ; 静默卸载永远采用保守默认值；交互式卸载由选项页覆盖。
  StrCpy $DeleteUserData "0"
FunctionEnd

; 独立选项页：一次决定“数据 + 安装文件夹”如何处理。
Function un.UninstallDataPage
  !insertmacro MUI_HEADER_TEXT "卸载选项" "决定用户数据与安装文件夹是否保留"
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}

  ${NSD_CreateLabel} 0 0 100% 24u \
    "卸载程序后是否还要使用这次导入的词库、词频、自定义短语和输入设置？"
  Pop $1

  ${NSD_CreateRadioButton} 0 34u 100% 16u "保留用户数据和安装文件夹（推荐）"
  Pop $UninstallKeepRadio
  ${NSD_CreateLabel} 12u 53u -12u 30u \
    "移除输入法注册和可立即删除的程序文件；用户数据与安装标记保留。若 TSF 模块仍被系统进程占用，请先重启 Windows，再同路径安装。"
  Pop $2

  ${NSD_CreateRadioButton} 0 92u 100% 16u "删除用户数据和整个安装文件夹"
  Pop $UninstallRemoveRadio
  ${NSD_CreateLabel} 12u 111u -12u 38u \
    "删除词频、已导入词库、自定义短语、输入设置以及安装目录中的全部内容。此操作不可恢复。"
  Pop $3

  ${NSD_CreateLabel} 0 158u 100% 28u "安装位置：$INSTDIR"
  Pop $4

  ${NSD_Check} $UninstallKeepRadio
  nsDialogs::Show
FunctionEnd

Function un.UninstallDataPageLeave
  ${NSD_GetState} $UninstallRemoveRadio $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $DeleteUserData "1"
  ${Else}
    StrCpy $DeleteUserData "0"
  ${EndIf}
FunctionEnd

; `$R0 = 1` 表示 $INSTDIR 等于 $R1 或位于其下。语义与安装侧 IsPrefix 一致，
; 但卸载器只能调用 un. 前缀函数，因此保留这一份独立实现。
Function un.IsPrefix
  Push $R2
  Push $R3
  Push $R4
  StrCpy $R0 "0"
  StrLen $R2 $R1
  StrCpy $R3 $INSTDIR $R2
  StrCmp $R3 "" un_is_prefix_done
  StrCmp $R3 $R1 0 un_is_prefix_done
  StrCmp $INSTDIR $R1 un_is_prefix_exact
  StrCpy $R4 $INSTDIR 1 $R2
  StrCmp $R4 "\" un_is_prefix_hit
  Goto un_is_prefix_done
  un_is_prefix_exact:
  un_is_prefix_hit:
    StrCpy $R0 "1"
  un_is_prefix_done:
  Pop $R4
  Pop $R3
  Pop $R2
FunctionEnd

Function un.HasDotDot
  Push $R1
  Push $R2
  Push $R3
  StrCpy $R0 "0"
  StrLen $R1 $INSTDIR
  StrCpy $R2 "0"
  un_has_dot_dot_loop:
    IntCmp $R2 $R1 un_has_dot_dot_done un_has_dot_dot_done
    StrCpy $R3 $INSTDIR 2 $R2
    StrCmp $R3 ".." un_has_dot_dot_hit
    IntOp $R2 $R2 + 1
    Goto un_has_dot_dot_loop
  un_has_dot_dot_hit:
    StrCpy $R0 "1"
  un_has_dot_dot_done:
  Pop $R3
  Pop $R2
  Pop $R1
FunctionEnd

Function un.DirectoryExists
  ; 返回 $R0=1 表示 $INSTDIR 本身存在；空目录也视为存在。
  System::Call 'kernel32::GetFileAttributesW(w "$INSTDIR") i .r1'
  StrCpy $R0 "0"
  ${If} $1 != -1
    IntOp $1 $1 & 16
    ${If} $1 != 0
      StrCpy $R0 "1"
    ${EndIf}
  ${EndIf}
FunctionEnd

Function un.SecureCleanupDirectory
  StrCpy $0 "1"
  CreateDirectory "$COMMONPROGRAMDATA\NoAdIME"
  CreateDirectory "$COMMONPROGRAMDATA\NoAdIME\Cleanup"

  System::Call 'kernel32::GetFileAttributesW(w "$COMMONPROGRAMDATA\NoAdIME") i .r1'
  ${If} $1 == -1
    Return
  ${EndIf}
  IntOp $1 $1 & 1024
  ${If} $1 != 0
    Return
  ${EndIf}
  System::Call 'kernel32::GetFileAttributesW(w "$COMMONPROGRAMDATA\NoAdIME\Cleanup") i .r1'
  ${If} $1 == -1
    Return
  ${EndIf}
  IntOp $1 $1 & 1024
  ${If} $1 != 0
    Return
  ${EndIf}

  ExecWait '"$WINDIR\System32\icacls.exe" "$COMMONPROGRAMDATA\NoAdIME" /setowner "*S-1-5-32-544" /C /Q' $2
  ${If} $2 != 0
    Return
  ${EndIf}
  ExecWait '"$WINDIR\System32\icacls.exe" "$COMMONPROGRAMDATA\NoAdIME" /inheritance:r /grant:r "*S-1-5-18:(OI)(CI)F" "*S-1-5-32-544:(OI)(CI)F" /C /Q' $2
  ${If} $2 != 0
    Return
  ${EndIf}
  ExecWait '"$WINDIR\System32\icacls.exe" "$COMMONPROGRAMDATA\NoAdIME\Cleanup" /inheritance:r /grant:r "*S-1-5-18:(OI)(CI)F" "*S-1-5-32-544:(OI)(CI)F" /C /Q' $2
  ${If} $2 != 0
    Return
  ${EndIf}
  System::Call 'kernel32::GetFileAttributesW(w "$COMMONPROGRAMDATA\NoAdIME") i .r1'
  ${If} $1 == -1
    Return
  ${EndIf}
  IntOp $1 $1 & 1024
  ${If} $1 != 0
    Return
  ${EndIf}
  System::Call 'kernel32::GetFileAttributesW(w "$COMMONPROGRAMDATA\NoAdIME\Cleanup") i .r1'
  ${If} $1 == -1
    Return
  ${EndIf}
  IntOp $1 $1 & 1024
  ${If} $1 != 0
    Return
  ${EndIf}
  StrCpy $0 "0"
FunctionEnd

Function un.ValidateInstallFolder
  ; 删除模式在注销、改注册表或删除任何文件之前运行。
  ; 返回 $0=0 表示可以递归删除，$0=1 表示拒绝。
  StrCpy $0 "1"
  StrLen $R2 "$INSTDIR"
  ${If} $R2 <= 3
    Return
  ${EndIf}
  ${If} $R2 > 200
    Return
  ${EndIf}
  ${IfNot} ${FileExists} "$INSTDIR\config\build.ver"
    Return
  ${EndIf}
  Call un.HasDotDot
  ${If} $R0 == "1"
    Return
  ${EndIf}

  ReadEnvStr $R1 "SystemRoot"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "windir"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramFiles"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramFiles(x86)"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramW6432"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "SystemDrive"
  StrCpy $R1 "$R1\ProgramData"
  Call un.IsPrefix
  ${If} $R0 == "1"
    Return
  ${EndIf}
  ReadEnvStr $R1 "SystemDrive"
  StrCpy $R1 "$R1\Users"
  Call un.IsPrefix
  ${If} $R0 == "1"
    Return
  ${EndIf}
  StrCpy $0 "0"
FunctionEnd

Function un.PrepareCleanupState
  ; 在任何破坏性卸载操作前先提交可恢复状态。
  ; 如果上一轮哨兵仍存在，说明 Windows 尚未处理到队列末尾，不能重复排入路径删除。
  StrCpy $0 "1"
  StrCpy $8 "0"
  StrCpy $4 ""
  StrCpy $5 "0"
  ReadRegDWORD $8 HKLM "${APP_KEY}" "CleanupPending"
  ReadRegStr $4 HKLM "${APP_KEY}" "CleanupMarkerPath"
  ReadRegDWORD $5 HKLM "${APP_KEY}" "CleanupMarkerReady"
  ${If} $8 == 1
    StrCpy $CleanupMarkerPath $4
    StrCpy $CleanupMarkerReady $5
    ${If} $CleanupMarkerReady == 1
      IfFileExists "$CleanupMarkerPath" un_prepare_pending un_prepare_new_marker
      un_prepare_pending:
        StrCpy $0 "2"
        Return
      un_prepare_new_marker:
        ; 哨兵已消失，旧队列已处理；可以再尝试一次清理。
    ${EndIf}
  ${EndIf}

  StrCpy $CleanupOldInstallDir "$INSTDIR"
  StrCpy $CleanupMarkerPath ""
  Call un.SecureCleanupDirectory
  ${If} $0 != "0"
    Goto un_prepare_failed
  ${EndIf}
  ClearErrors
  GetTempFileName $CleanupMarkerPath "$COMMONPROGRAMDATA\NoAdIME\Cleanup"
  IfErrors un_prepare_failed
  StrCmp $CleanupMarkerPath "" un_prepare_failed

  ClearErrors
  WriteRegStr HKLM "${APP_KEY}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${APP_KEY}" "CleanupMarkerPath" "$CleanupMarkerPath"
  WriteRegDWORD HKLM "${APP_KEY}" "CleanupMarkerReady" 0
  WriteRegDWORD HKLM "${APP_KEY}" "CleanupPending" 1
  IfErrors un_prepare_failed
  StrCpy $0 "0"
  Return

  un_prepare_failed:
    ; 未开始注销/删除文件；清掉本次新哨兵，并恢复原有恢复状态。
    ${If} $CleanupMarkerPath != ""
      Delete "$CleanupMarkerPath"
    ${EndIf}
    ${If} $8 == 1
      WriteRegStr HKLM "${APP_KEY}" "CleanupMarkerPath" "$4"
      WriteRegDWORD HKLM "${APP_KEY}" "CleanupMarkerReady" $5
      WriteRegDWORD HKLM "${APP_KEY}" "CleanupPending" 1
    ${Else}
      DeleteRegValue HKLM "${APP_KEY}" "CleanupMarkerPath"
      DeleteRegValue HKLM "${APP_KEY}" "CleanupMarkerReady"
      DeleteRegValue HKLM "${APP_KEY}" "CleanupPending"
    ${EndIf}
    StrCpy $0 "1"
FunctionEnd

Function un.ScheduleBootCleanup
  ; 在下次启动、TSF 宿主加载之前再次删除整个目录。仅依赖
  ; PendingFileRenameOperations 无法删除关机阶段被 TSF 重新创建的数据文件。
  StrCpy $0 "1"
  Call un.SecureCleanupDirectory
  ${If} $0 != "0"
    Return
  ${EndIf}
  SetOutPath "$COMMONPROGRAMDATA\NoAdIME\Cleanup"
  File "finish-uninstall.ps1"
  IfFileExists "$COMMONPROGRAMDATA\NoAdIME\Cleanup\finish-uninstall.ps1" 0 un_boot_cleanup_failed
  ExecWait '"$WINDIR\System32\icacls.exe" "$COMMONPROGRAMDATA\NoAdIME\Cleanup\finish-uninstall.ps1" /inheritance:r /grant:r "*S-1-5-18:F" "*S-1-5-32-544:F" /C /Q' $2
  ${If} $2 != 0
    Delete "$COMMONPROGRAMDATA\NoAdIME\Cleanup\finish-uninstall.ps1"
    Return
  ${EndIf}

  ; 使用命令行任务定义，兼容 Windows 10/11 不同版本的 Task XML schema。
  ; PowerShell 和本脚本路径由受控常量组成，均不含空格。
  ExecWait '"$WINDIR\System32\schtasks.exe" /Create /TN "NoAdIME Cleanup" /SC ONSTART /DELAY 0000:02 /RU SYSTEM /RL HIGHEST /TR "$WINDIR\System32\WindowsPowerShell\v1.0\powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $COMMONPROGRAMDATA\NoAdIME\Cleanup\finish-uninstall.ps1" /F' $2
  ClearErrors
  FileOpen $1 "$COMMONPROGRAMDATA\NoAdIME\Cleanup\schedule-task.log" w
  ${IfNot} ${Errors}
    FileWrite $1 "schtasks exit code: $2$\r$\n"
    FileClose $1
  ${EndIf}
  ${If} $2 != 0
    Goto un_boot_cleanup_failed
  ${EndIf}
  Delete "$COMMONPROGRAMDATA\NoAdIME\Cleanup\schedule-task.log"
  StrCpy $0 "0"
  Return

  un_boot_cleanup_failed:
    StrCpy $0 "1"
FunctionEnd

Function un.DeleteBootCleanupTask
  ; 返回 $0=0 表示任务不存在或删除成功。
  StrCpy $0 "1"
  ExecWait '"$WINDIR\System32\schtasks.exe" /Delete /TN "NoAdIME Cleanup" /F' $1
  ${If} $1 == 0
    StrCpy $0 "0"
    Return
  ${EndIf}
  ExecWait '"$WINDIR\System32\schtasks.exe" /Query /TN "NoAdIME Cleanup"' $1
  ${If} $1 != 0
    StrCpy $0 "0"
  ${EndIf}
FunctionEnd

Function un.QueueCleanupMarker
  ; 在目标目录删除请求之后追加一个唯一文件删除请求，作为重启队列屏障。
  StrCpy $0 "1"
  ${If} $CleanupMarkerPath == ""
    Return
  ${EndIf}
  IfFileExists "$CleanupMarkerPath" 0 un_queue_marker_failed
  System::Call 'kernel32::MoveFileExW(w "$CleanupMarkerPath", p 0, i 4) i .r1'
  ${If} $1 == 0
    Goto un_queue_marker_failed
  ${EndIf}
  ; MoveFileExW 已成功登记删除，即使随后注册表写入失败也要保留重启标志。
  SetRebootFlag true
  ClearErrors
  WriteRegDWORD HKLM "${APP_KEY}" "CleanupMarkerReady" 1
  IfErrors un_queue_marker_failed
  StrCpy $0 "0"
  Return
  un_queue_marker_failed:
    StrCpy $0 "1"
FunctionEnd

Function un.RemoveInstallFolder
  ; 本函数只负责一次整目录删除。删除失败不会继续清理 data/dict/config，
  ; 也不会清除 APP_KEY；安装器会在下次启动时先恢复这里的状态。
  StrCpy $FolderCleanupStatus "2"
  SetOutPath "$TEMP"
  SetRebootFlag false
  ClearErrors
  RMDir /r /REBOOTOK "$INSTDIR"
  ; 若递归后只剩空根目录，仍需显式移除该目录项。
  ClearErrors
  RMDir "$INSTDIR"

  Call un.DirectoryExists
  ${If} $R0 == "1"
    Goto un_remove_folder_remains
  ${EndIf}
  Goto un_remove_folder_done

  un_remove_folder_remains:
    ; 目录仍存在时，只有 NSIS 明确设置了重启标志才认为删除已排队。
    IfRebootFlag un_remove_folder_pending un_remove_folder_failed

  un_remove_folder_pending:
    Call un.ScheduleBootCleanup
    ${If} $0 != "0"
      Goto un_remove_folder_failed
    ${EndIf}
    Call un.QueueCleanupMarker
    ${If} $0 != "0"
      Goto un_remove_folder_failed
    ${EndIf}
    SetRebootFlag true
    StrCpy $FolderCleanupStatus "1"
    Return

  un_remove_folder_done:
    ; 整个目录已不存在，才清除恢复记录。
    Call un.DeleteBootCleanupTask
    ${If} $0 != "0"
      Goto un_remove_folder_failed
    ${EndIf}
    Delete "$CleanupMarkerPath"
    DeleteRegKey HKLM "${APP_KEY}"
    RMDir /r "$COMMONPROGRAMDATA\NoAdIME\Cleanup"
    RMDir "$COMMONPROGRAMDATA\NoAdIME"
    StrCpy $FolderCleanupStatus "0"
    Return

  un_remove_folder_failed:
    ; 保留 CleanupPending=1 / Ready=0，安装器以后可以重试；不谎报成功。
    StrCpy $FolderCleanupStatus "2"
FunctionEnd

; 卸载节里的 Call 只能调用 `un.` 前缀的函数（NSIS 硬性规则）。
Function un.UninstallMain
  ; 静默卸载默认保留；只有构建期测试开关可覆盖此默认值。
  ${If} ${Silent}
    StrCpy $DeleteUserData "0"
    !ifdef NOADIME_TEST_DELETE_USER_DATA
      StrCpy $DeleteUserData "1"
    !endif
  ${EndIf}

  SetRebootFlag false
  StrCpy $FolderCleanupStatus "0"

  ; 删除模式必须先验证路径并提交恢复状态。验证或状态提交失败时，任何
  ; TSF 注册、注册表和文件都不动，避免出现“删了一半、失去识别标记”。
  ${If} $DeleteUserData == "1"
    Call un.ValidateInstallFolder
    ${If} $0 != "0"
      MessageBox MB_ICONSTOP|MB_OK \
        "为保护系统安全，NoAdIME 未删除以下目录，也未执行其他卸载清理：$\r$\n$\r$\n$INSTDIR$\r$\n$\r$\n安装标记缺失或路径不安全。请先检查安装目录。"
      SetErrorLevel 25
      Return
    ${EndIf}
    Call un.PrepareCleanupState
    ${If} $0 == "2"
      MessageBox MB_ICONEXCLAMATION|MB_OK \
        "上一次卸载的重启清理仍未完成。请先重启 Windows，再运行安装器完成清理。此次没有改动文件。"
      SetErrorLevel 24
      Return
    ${EndIf}
    ${If} $0 != "0"
      MessageBox MB_ICONSTOP|MB_OK \
        "无法建立卸载恢复标记，因此没有开始删除。请检查 %ProgramData%\NoAdIME\Cleanup 的写入权限后重试。"
      SetErrorLevel 25
      Return
    ${EndIf}
  ${EndIf}

  ; ── 1) 注销 TIP（两个位宽都要清）
  ${If} ${FileExists} "$INSTDIR\noadime-reg-x64.exe"
    ExecWait '"$INSTDIR\noadime-reg-x64.exe" unregister' $0
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\noadime-reg-x86.exe"
    ExecWait '"$INSTDIR\noadime-reg-x86.exe" unregister' $0
  ${EndIf}

  ; 兜底：即使注册助手已被删除，也直接清两棵子树（含 WOW6432Node 视图）。
  DeleteRegKey HKLM "SOFTWARE\Classes\CLSID\${TIP_CLSID}"
  DeleteRegKey HKLM "SOFTWARE\Classes\WOW6432Node\CLSID\${TIP_CLSID}"
  DeleteRegKey HKLM "SOFTWARE\Microsoft\CTF\TIP\${TIP_CLSID}"
  DeleteRegKey HKLM "SOFTWARE\WOW6432Node\Microsoft\CTF\TIP\${TIP_CLSID}"
  DeleteRegValue HKCU "Control Panel\International\User Profile\zh-Hans-CN" \
    "0804:${TIP_CLSID}{C7D2B4A5-1E3F-4A6B-8C9D-0E1F2A3B4C5D}"

  ; 先通知 CTF/Explorer 释放 TIP。这里不使用 /REBOOTOK 删除单个 DLL：
  ; 删除分支由后面的整目录事务统一安排；保留分支则让锁定 DLL 留在原处，
  ; 安装器通过 PrecheckInstall 检测并阻止重启前同路径覆盖。
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Software\Microsoft\CTF" /TIMEOUT=1000
  StrCpy $3 "0"
  IfFileExists "$INSTDIR\noadime-tsf-x64.dll" 0 un_wait_x86
  un_wait_x64_loop:
    ClearErrors
    FileOpen $9 "$INSTDIR\noadime-tsf-x64.dll" a
    IfErrors 0 un_wait_x64_released
    IntOp $3 $3 + 1
    IntCmp $3 10 un_wait_x86
    Sleep 300
    Goto un_wait_x64_loop
  un_wait_x64_released:
    FileClose $9
  un_wait_x86:
  StrCpy $3 "0"
  IfFileExists "$INSTDIR\noadime-tsf-x86.dll" 0 un_wait_done
  un_wait_x86_loop:
    ClearErrors
    FileOpen $9 "$INSTDIR\noadime-tsf-x86.dll" a
    IfErrors 0 un_wait_x86_released
    IntOp $3 $3 + 1
    IntCmp $3 10 un_wait_done
    Sleep 300
    Goto un_wait_x86_loop
  un_wait_x86_released:
    FileClose $9
  un_wait_done:

  ; ── 2) 两种卸载策略严格分离。
  ${If} $DeleteUserData == "1"
    ; 删除模式不逐项删 data/dict/config，也不提前删除 build.ver。
    ; 整目录删除仅在最后执行一次，RMDir /r /REBOOTOK 负责登记锁定项。
  ${Else}
    ; 保留模式只删除 payload 清单中的程序文件，绝不使用 *.dll/*.exe 通配。
    ; 这样不会误删用户自己放在安装目录中的文件，也不会留下按路径生效的
    ; 重启删除项去误删下次安装生成的新 DLL。
    Delete "$INSTDIR\noadime-tsf-x64.dll"
    Delete "$INSTDIR\noadime-tsf-x86.dll"
    Delete "$INSTDIR\noadime-reg-x64.exe"
    Delete "$INSTDIR\noadime-reg-x86.exe"
    Delete "$INSTDIR\noadime-dict-x64.exe"
    Delete "$INSTDIR\noadime-settings.exe"
    Delete "$INSTDIR\dict\main.dict"
    Delete "$INSTDIR\dict\scheme.bin"
    Delete "$INSTDIR\dict\BUILD-NOTES.txt"
    Delete "$INSTDIR\noadime.ico"
    Delete "$INSTDIR\LICENSE"
    Delete "$INSTDIR\LICENSES.md"
    Delete "$INSTDIR\README.md"
    Delete "$INSTDIR\BUILD-NOTES.md"
    Delete "$INSTDIR\custom_phrases.sample.txt"
    Delete "$INSTDIR\import-dict.cmd"

    ; 仅清理安装事务中间目录和程序日志。data、dict\user.dict、config\build.ver
    ; 一律保留；不递归删除用户可写的 tools/ 或其它未知目录。
    SetOutPath "$TEMP"
    RMDir /r "$INSTDIR\${STAGING_DIR}"
    RMDir /r "$INSTDIR\${BACKUP_DIR}"
    ; .keep-data / .keep-dict 可能是上一次安装中断时尚未恢复的用户数据，保留以供人工恢复。
    RMDir /r "$INSTDIR\data\logs"
    RMDir "$INSTDIR\dict"
    RMDir "$INSTDIR\data"
    RMDir "$INSTDIR\tools"

    ; 生成准确的保留数据清单。先确保 data 目录存在，避免 FileOpen 静默失败。
    StrCpy $6 "0"
    StrCpy $7 ""
    ${If} ${FileExists} "$INSTDIR\data\userfreq.bin"
      StrCpy $6 "1"
      StrCpy $7 "$7  data\userfreq.bin        (user word frequency)$\r$\n"
    ${EndIf}
    ${If} ${FileExists} "$INSTDIR\dict\user.dict"
      StrCpy $6 "1"
      StrCpy $7 "$7  dict\user.dict           (imported dictionary)$\r$\n"
    ${EndIf}
    ${If} ${FileExists} "$INSTDIR\data\custom_phrases.txt"
      StrCpy $6 "1"
      StrCpy $7 "$7  data\custom_phrases.txt  (custom phrases)$\r$\n"
    ${EndIf}
    ${If} ${FileExists} "$INSTDIR\data\settings.ini"
      StrCpy $6 "1"
      StrCpy $7 "$7  data\settings.ini        (input settings)$\r$\n"
    ${EndIf}
    FindFirst $R8 $R9 "$INSTDIR\data\userfreq.bin.corrupt-*"
    ${If} $R9 != ""
      StrCpy $6 "1"
      StrCpy $7 "$7  data\userfreq.bin.corrupt-* (backup of a corrupt frequency file)$\r$\n"
      FindClose $R8
    ${EndIf}
    ${If} $6 == "1"
      CreateDirectory "$INSTDIR\data"
      ClearErrors
      FileOpen $1 "$INSTDIR\data\KEPT-DATA.txt" w
      ${IfNot} ${Errors}
        FileWrite $1 "NoAdIME was uninstalled. The following user data was kept:$\r$\n"
        FileWrite $1 "$7"
        FileWrite $1 "$\r$\nYou may delete this folder manually at any time.$\r$\n"
        FileClose $1
      ${EndIf}
    ${Else}
      Delete "$INSTDIR\data\KEPT-DATA.txt"
    ${EndIf}
  ${EndIf}

  ; 卸载入口和开始菜单项无论哪种模式都移除。APP_KEY 只在整目录删除成功后清除。
  DeleteRegKey HKLM "${UNINST_KEY}"
  Delete "$SMPROGRAMS\NoAdIME\NoAdIME 设置.lnk"
  RMDir "$SMPROGRAMS\NoAdIME"

  ${If} $DeleteUserData == "1"
    Call un.RemoveInstallFolder
    ${If} $FolderCleanupStatus == "0"
      StrCpy $RebootPending "0"
      StrCpy $5 "用户数据和整个安装文件夹已删除。"
    ${ElseIf} $FolderCleanupStatus == "1"
      StrCpy $RebootPending "1"
      StrCpy $5 "输入法注册已移除；部分文件正被 Windows 使用，已安排重启清理。请重启后再运行安装器，安装器会先核实旧目录已清理。"
      SetErrorLevel 10
    ${Else}
      StrCpy $RebootPending "1"
      StrCpy $5 "输入法注册已移除，但安装目录清理未完成。恢复状态已保留；如有待处理删除请先重启 Windows，再运行安装器恢复清理；若仍失败，请关闭占用程序或检查权限。清理完成前禁止同路径重装。"
      SetErrorLevel 25
    ${EndIf}
  ${Else}
    StrCpy $RebootPending "0"
    ${If} ${FileExists} "$INSTDIR\noadime-tsf-x64.dll"
      StrCpy $RebootPending "1"
    ${EndIf}
    ${If} ${FileExists} "$INSTDIR\noadime-tsf-x86.dll"
      StrCpy $RebootPending "1"
    ${EndIf}
    StrCpy $5 "程序已卸载；用户数据和安装文件夹已保留。"
    ${If} $RebootPending == "1"
      StrCpy $5 "$5 有输入法模块仍被进程占用；请重启 Windows 后再同路径安装。安装器会检查锁定文件是否已释放。"
    ${EndIf}
  ${EndIf}

  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Software\Microsoft\CTF" /TIMEOUT=1000

  MessageBox MB_ICONINFORMATION|MB_OK \
    "NoAdIME 已卸载。$\r$\n$\r$\n$5$\r$\n$\r$\nWindows 需要注销或重启才会刷新输入法列表，请重新登录后确认 NoAdIME 不再出现。"
FunctionEnd
