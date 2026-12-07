; SPDX-License-Identifier: GPL-3.0-only
;
; NoAdIME - Windows 10/11 本地中英文输入法（TSF）
; Copyright (C) 2026 NoAdIME contributors
;
; [P]~[F] 分阶段提交与自检（ARCHITECTURE 10.3 / 12.8）。
; 约定：下列函数失败时把 `$0` 置为 "1"（0 = 成功），由 noadime.nsi 决定是否回滚。

!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "WinMessages.nsh"

Function CapturePreviousInstallState
  ; 保存升级前的卸载登记，供失败回滚恢复。以 DisplayVersion 作为
  ; “存在可恢复旧安装”的标记；只有 APP_KEY 而没有有效卸载项视为残留。
  StrCpy $PreviousInstallPresent "0"
  StrCpy $PreviousDisplayName ""
  StrCpy $PreviousDisplayVersion ""
  StrCpy $PreviousPublisher ""
  StrCpy $PreviousInstallDir ""
  StrCpy $PreviousDisplayIcon ""
  StrCpy $PreviousUninstallString ""
  StrCpy $PreviousNoModify "0"
  StrCpy $PreviousNoRepair "0"
  StrCpy $PreviousAppInstallDir ""

  ReadRegStr $PreviousDisplayVersion HKLM "${UNINST_KEY}" "DisplayVersion"
  ${If} $PreviousDisplayVersion == ""
    Return
  ${EndIf}
  ReadRegStr $PreviousDisplayName HKLM "${UNINST_KEY}" "DisplayName"
  ReadRegStr $PreviousPublisher HKLM "${UNINST_KEY}" "Publisher"
  ReadRegStr $PreviousInstallDir HKLM "${UNINST_KEY}" "InstallDir"
  ReadRegStr $PreviousDisplayIcon HKLM "${UNINST_KEY}" "DisplayIcon"
  ReadRegStr $PreviousUninstallString HKLM "${UNINST_KEY}" "UninstallString"
  ReadRegDWORD $PreviousNoModify HKLM "${UNINST_KEY}" "NoModify"
  ReadRegDWORD $PreviousNoRepair HKLM "${UNINST_KEY}" "NoRepair"
  ReadRegStr $PreviousAppInstallDir HKLM "${APP_KEY}" "InstallDir"
  ${If} $PreviousInstallDir != ""
    IfFileExists "$PreviousInstallDir\config\build.ver" 0 +2
      StrCpy $PreviousInstallPresent "1"
  ${EndIf}
FunctionEnd

Function DirectoryExists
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

Function SecureCleanupDirectory
  ; 返回 $0=0 表示 ProgramData 状态目录已存在且仅 SYSTEM/Administrators
  ; 可写。调用方已提升到管理员。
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

Function ScheduleBootCleanup
  StrCpy $0 "1"
  Call SecureCleanupDirectory
  ${If} $0 != "0"
    Return
  ${EndIf}

  SetOutPath "$COMMONPROGRAMDATA\NoAdIME\Cleanup"
  File "finish-uninstall.ps1"
  IfFileExists "$COMMONPROGRAMDATA\NoAdIME\Cleanup\finish-uninstall.ps1" 0 schedule_boot_cleanup_failed
  ExecWait '"$WINDIR\System32\icacls.exe" "$COMMONPROGRAMDATA\NoAdIME\Cleanup\finish-uninstall.ps1" /inheritance:r /grant:r "*S-1-5-18:F" "*S-1-5-32-544:F" /C /Q' $2
  ${If} $2 != 0
    Delete "$COMMONPROGRAMDATA\NoAdIME\Cleanup\finish-uninstall.ps1"
    Return
  ${EndIf}

  ExecWait '"$WINDIR\System32\schtasks.exe" /Create /TN "NoAdIME Cleanup" /SC ONSTART /DELAY 0000:02 /RU SYSTEM /RL HIGHEST /TR "$WINDIR\System32\WindowsPowerShell\v1.0\powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $COMMONPROGRAMDATA\NoAdIME\Cleanup\finish-uninstall.ps1" /F' $2
  ClearErrors
  FileOpen $1 "$COMMONPROGRAMDATA\NoAdIME\Cleanup\schedule-task.log" w
  ${IfNot} ${Errors}
    FileWrite $1 "schtasks exit code: $2$\r$\n"
    FileClose $1
  ${EndIf}
  ${If} $2 != 0
    Goto schedule_boot_cleanup_failed
  ${EndIf}
  Delete "$COMMONPROGRAMDATA\NoAdIME\Cleanup\schedule-task.log"
  StrCpy $0 "0"
  Return

  schedule_boot_cleanup_failed:
    StrCpy $0 "1"
FunctionEnd

Function DeleteBootCleanupTask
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

; ---------------------------------------------------------------------------
; 卸载未完成恢复：APP_KEY CleanupPending 是阻止同路径重装的持久状态。
; 哨兵删除请求排在安装目录的 /REBOOTOK 请求之后；哨兵消失只代表重启队列
; 已处理到该屏障，之后仍必须再次检查并清理旧目录，不能仅凭哨兵消失就安装。
; ---------------------------------------------------------------------------
Function ValidateCleanupTarget
  ; 入参/目标：$INSTDIR；返回：$0=0 安全，$0=1 不安全。
  StrCpy $0 "1"
  StrLen $2 "$INSTDIR"
  ${If} $2 <= 3
    Return
  ${EndIf}
  ${If} $2 > 200
    Return
  ${EndIf}
  Call HasDotDot
  ${If} $R0 == "1"
    Return
  ${EndIf}
  ReadEnvStr $R1 "SystemRoot"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "windir"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramFiles"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramFiles(x86)"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramW6432"
  ${If} $R1 != ""
    Call IsPrefix
    ${If} $R0 == "1"
      Return
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "SystemDrive"
  StrCpy $R1 "$R1\ProgramData"
  Call IsPrefix
  ${If} $R0 == "1"
    Return
  ${EndIf}
  ReadEnvStr $R1 "SystemDrive"
  StrCpy $R1 "$R1\Users"
  Call IsPrefix
  ${If} $R0 == "1"
    Return
  ${EndIf}
  StrCpy $0 "0"
FunctionEnd

Function QueueCleanupMarker
  ; 入参：$CleanupMarkerPath 是已经创建并登记在 APP_KEY 的唯一空文件。
  ; 返回：$0=0 已由 Windows 接受延迟删除请求；$0=1 失败。
  StrCpy $0 "1"
  ${If} $CleanupMarkerPath == ""
    Return
  ${EndIf}
  IfFileExists "$CleanupMarkerPath" 0 queue_marker_failed
  System::Call 'kernel32::MoveFileExW(w "$CleanupMarkerPath", p 0, i 4) i .r1'
  ${If} $1 == 0
    Goto queue_marker_failed
  ${EndIf}
  ; MoveFileExW 已成功登记删除，即使随后注册表写入失败也要保留重启标志。
  SetRebootFlag true
  ClearErrors
  WriteRegDWORD HKLM "${APP_KEY}" "CleanupMarkerReady" 1
  IfErrors queue_marker_failed
  StrCpy $0 "0"
  Return
  queue_marker_failed:
    StrCpy $0 "1"
FunctionEnd

Function CreateCleanupMarker
  ; 创建独一无二的哨兵；GetTempFileName 会实际创建空文件。
  ; 保存旧恢复状态：若新标记写入失败，不能留下半套 CleanupPending。
  StrCpy $4 ""
  StrCpy $5 "0"
  StrCpy $6 "0"
  ReadRegStr $4 HKLM "${APP_KEY}" "CleanupMarkerPath"
  ReadRegDWORD $5 HKLM "${APP_KEY}" "CleanupMarkerReady"
  ReadRegDWORD $6 HKLM "${APP_KEY}" "CleanupPending"
  StrCpy $0 "1"
  StrCpy $CleanupMarkerPath ""
  Call SecureCleanupDirectory
  ${If} $0 != "0"
    Goto create_marker_failed
  ${EndIf}
  ClearErrors
  GetTempFileName $CleanupMarkerPath "$COMMONPROGRAMDATA\NoAdIME\Cleanup"
  IfErrors create_marker_failed
  StrCmp $CleanupMarkerPath "" create_marker_failed
  ClearErrors
  WriteRegStr HKLM "${APP_KEY}" "InstallDir" "$CleanupOldInstallDir"
  WriteRegStr HKLM "${APP_KEY}" "CleanupMarkerPath" "$CleanupMarkerPath"
  WriteRegDWORD HKLM "${APP_KEY}" "CleanupMarkerReady" 0
  WriteRegDWORD HKLM "${APP_KEY}" "CleanupPending" 1
  IfErrors create_marker_failed
  StrCpy $0 "0"
  Return
  create_marker_failed:
    ${If} $CleanupMarkerPath != ""
      Delete "$CleanupMarkerPath"
    ${EndIf}
    ${If} $6 == 1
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

Function RecoverPendingCleanup
  ; .onInit 调用。返回 $0=0 可继续安装，$0=1 必须中止。
  StrCpy $0 "1"
  StrCpy $INSTDIR $CleanupOldInstallDir
  Call ValidateCleanupTarget
  ${If} $0 != "0"
    MessageBox MB_ICONSTOP "NoAdIME has an incomplete uninstall, but the recorded cleanup path is unsafe. Installation was stopped without changing files."
    SetErrorLevel 25
    Return
  ${EndIf}

  StrCpy $CleanupMarkerPath ""
  StrCpy $CleanupMarkerReady "0"
  ReadRegStr $CleanupMarkerPath HKLM "${APP_KEY}" "CleanupMarkerPath"
  ReadRegDWORD $CleanupMarkerReady HKLM "${APP_KEY}" "CleanupMarkerReady"

  ; Ready=1 且哨兵仍在：重启尚未处理到队列末尾屏障。
  ${If} $CleanupMarkerReady == 1
    IfFileExists "$CleanupMarkerPath" recovery_wait_for_reboot recovery_retry_after_barrier
    recovery_wait_for_reboot:
      MessageBox MB_ICONEXCLAMATION|MB_OK "A previous NoAdIME uninstall is waiting for Windows restart cleanup.$\r$\n$\r$\nRestart Windows first, then run this installer again. The old install folder will be verified before any new files are copied."
      SetErrorLevel 24
      Return
  ${EndIf}

  ; Ready=0 表示卸载可能在排入目录删除后、排入哨兵前中断。
  ; 重新排入整目录删除请求，然后把唯一哨兵追加到队列末尾。
  Call DirectoryExists
  ${If} $R0 == "1"
    Goto recovery_retry_after_barrier
  ${EndIf}
  Goto recovery_cleanup_complete

  recovery_retry_after_barrier:
    SetOutPath "$TEMP"
    SetRebootFlag false
    ClearErrors
    RMDir /r /REBOOTOK "$INSTDIR"
    Call DirectoryExists
    ${If} $R0 == "0"
      Goto recovery_cleanup_complete
    ${EndIf}

    IfRebootFlag recovery_queue_barrier recovery_cleanup_failed

  recovery_queue_barrier:
    Call ScheduleBootCleanup
    ${If} $0 != "0"
      Goto recovery_cleanup_failed
    ${EndIf}
    ; 恢复路径不信任注册表中旧的哨兵路径；每次重试都创建全新的受控路径。
    ; 若进程在 MoveFileEx 成功后、Ready=1 写入前中断，旧哨兵可能成为一个
    ; 无害的额外队列项；新的哨兵仍会排在本轮目录删除请求之后。
    Call CreateCleanupMarker
    ${If} $0 != "0"
      Goto recovery_cleanup_failed
    ${EndIf}

    Call QueueCleanupMarker
    ${If} $0 != "0"
      Goto recovery_cleanup_failed
    ${EndIf}
    SetRebootFlag true
    MessageBox MB_ICONEXCLAMATION|MB_OK "Windows still has NoAdIME files to remove. A restart cleanup marker has been registered. Restart Windows, then run this installer again. Installation will remain blocked until the old folder is gone."
    SetErrorLevel 24
    StrCpy $0 "1"
    Return

  recovery_cleanup_failed:
    MessageBox MB_ICONSTOP "NoAdIME could not complete the previous uninstall. The recovery state has been retained and installation is blocked. Restart Windows if a deletion is pending; otherwise close programs using the old folder, check its permissions, and run this installer again. Old path: $INSTDIR"
    SetErrorLevel 25
    StrCpy $0 "1"
    Return

  recovery_cleanup_complete:
    ; 到达哨兵或目录从未需要重启删除。再次执行普通递归删除，随后显式尝试
    ; 删除空根目录；不能只用 *.* 判断，因为空目录本身也必须从安装路径移除。
    SetOutPath "$TEMP"
    ClearErrors
    RMDir /r "$INSTDIR"
    ClearErrors
    RMDir "$INSTDIR"
    Call DirectoryExists
    ${If} $R0 == "1"
      Goto recovery_cleanup_failed
    ${EndIf}

    Call DeleteBootCleanupTask
    ${If} $0 != "0"
      Goto recovery_cleanup_failed
    ${EndIf}
    Delete "$CleanupMarkerPath"
    DeleteRegKey HKLM "${APP_KEY}"
    RMDir /r "$COMMONPROGRAMDATA\NoAdIME\Cleanup"
    RMDir "$COMMONPROGRAMDATA\NoAdIME"
    StrCpy $0 "0"
FunctionEnd

; ---------------------------------------------------------------------------
; [P] 预检：管理员、磁盘空间、既有安装
; ---------------------------------------------------------------------------
Function PrecheckInstall
  StrCpy $0 "0"

  ; 管理员权限（P0-47：缺失 → 退出码 22）
  ; 不能用 UserInfo::GetAccountType：它判的是"这个账号属不属于 Administrators"，
  ; UAC 过滤令牌下照样返回 "Admin"，于是预检放行，一直走到 [R] 才由注册助手
  ; 报 "administrator rights required"，最终表现为 21（InstallRegisterFailed）
  ; 而不是 22。实测就是这么翻的：非提权会话下装出 21，用户看到的错误码是错的。
  ; shell32::IsUserAnAdmin 判的是**当前令牌**有没有提权，这才是要的语义。
  System::Call 'shell32::IsUserAnAdmin() i .r1'
  ${If} $1 == 0
    MessageBox MB_ICONSTOP "Administrator rights are required to install NoAdIME.$\r$\n$\r$\nRight-click the installer and choose Run as administrator."
    SetErrorLevel 22
    StrCpy $0 "1"
    Return
  ${EndIf}

  ; 目录页回调在 /S 静默安装时不会执行，因此这里必须再校验一次。
  Call ValidateInstallDir
  ${If} $PathRejected == "1"
    SetErrorLevel 25
    StrCpy $0 "1"
    Return
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\*.*"
  ${AndIfNot} ${FileExists} "$INSTDIR\config\build.ver"
    ; 交互模式已由目录页显示不可逆确认；静默模式无法确认，必须直接拒绝。
    SetErrorLevel 25
    StrCpy $0 "1"
    Return
  ${EndIf}

  ; 磁盘剩余空间 ≥ 100 MB
  ; 用安装目录**所在盘的根**去问：$INSTDIR 在全新安装时还不存在，
  ; GetDiskFreeSpaceEx 对一个不存在的路径会失败并把结果留空，而 LogicLib 的
  ; `<` 是整数比较，"" 当 0 用 —— "" < 100 恒为真，于是全新安装被误判
  ; "磁盘空间不足"，退出码 23，但文件其实全装上了（实测就是这个现象）。
  StrCpy $2 "$INSTDIR" 3
  ClearErrors
  ${DriveSpace} "$2" "/D=F /S=M" $3
  ${If} $3 == ""
    ; 读不到就不拦：让真正写盘时的失败去报错，也别凭一个空值拒绝安装。
    StrCpy $3 "0"
  ${EndIf}
  ${If} $3 < 100
    MessageBox MB_ICONSTOP "At least 100 MB of free disk space is required on $2"
    SetErrorLevel 23
    StrCpy $0 "1"
  ${EndIf}

  ; 既有安装的模块是否仍被进程加载着（→ 退出码 24）
  ; 触发场景：卸载后**没重启**就重装到同一目录。此时 noadime-tsf-x64.dll 还
  ; 被 explorer.exe 或别的 TSF 宿主映射着，映射中的 PE 映像拒绝一切写打开与
  ; 删除，于是 CommitPayload 拷不进去、走到 RollbackAll，用户只看到一个 21。
  ; 21 说的是"安装失败"，但用户能采取的唯一动作是"先重启" —— 而这个信息
  ; 一个字都没传达出去。实测两次复现（两次成功安装 vs 两次 21，唯一变量
  ; 就是目标路径上存在一个被映射的同名 DLL）。
  ; 探测手段：以追加方式打开（需要写权限，但不写任何字节）。文件不存在时
  ; 不进入下面这段，所以不会误创建文件。
  ; 两个 DLL 都要探：32 位宿主映射的是 x86 那个，只探 x64 会漏。
  StrCpy $5 "0"
  ${If} ${FileExists} "$INSTDIR\noadime-tsf-x64.dll"
    ClearErrors
    FileOpen $4 "$INSTDIR\noadime-tsf-x64.dll" a
    ${If} ${Errors}
      StrCpy $5 "1"
    ${Else}
      FileClose $4
    ${EndIf}
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\noadime-tsf-x86.dll"
    ClearErrors
    FileOpen $4 "$INSTDIR\noadime-tsf-x86.dll" a
    ${If} ${Errors}
      StrCpy $5 "1"
    ${Else}
      FileClose $4
    ${EndIf}
  ${EndIf}
  ${If} $5 == "1"
    MessageBox MB_ICONSTOP \
      "NoAdIME is still installed in:$\r$\n    $INSTDIR$\r$\n$\r$\nIts text-service module is currently loaded by a running program (usually explorer.exe), so it cannot be replaced while Windows is running.$\r$\n$\r$\nRestart Windows, then run this installer again.$\r$\n(Or choose a different installation folder.)"
    SetErrorLevel 24
    StrCpy $0 "1"
    Return
  ${EndIf}
FunctionEnd

; ---------------------------------------------------------------------------
; [S] 解包到 .staging（只写新文件，不触碰既有文件）
; ---------------------------------------------------------------------------
Function StagePayload
  SetOutPath "$INSTDIR\${STAGING_DIR}"
  File /r "..\build\payload\*.*"
FunctionEnd

; ---------------------------------------------------------------------------
; [C1..C3] 提交：备份既有 → 就位新文件 → 恢复用户数据目录
; ---------------------------------------------------------------------------
Function CommitPayload
  SetOutPath "$INSTDIR"
  StrCpy $0 "0"

  ; [C1] 升级场景：先把用户数据目录改名保留
  ${If} ${FileExists} "$INSTDIR\data\*.*"
    ClearErrors
    Rename "$INSTDIR\data" "$INSTDIR\${KEEP_DATA_DIR}"
    ${If} ${Errors}
      SetErrorLevel 23
      StrCpy $0 "1"
      Return
    ${EndIf}
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\dict\user.dict"
    ClearErrors
    Rename "$INSTDIR\dict" "$INSTDIR\${KEEP_DICT_DIR}"
    ${If} ${Errors}
      SetErrorLevel 23
      StrCpy $0 "1"
      Return
    ${EndIf}
  ${EndIf}

  ; [C2] 既有程序文件 → .backup
  ; **只处理 payload 白名单里的同名文件**，不能用 `*.dll` / `*.exe` 通配。
  ; 通配版删的是"这个目录下所有 dll/exe"，而目录页允许用户选任意子目录
  ; （只拒绝盘符根 / Windows / Program Files / ProgramData / Users）。
  ; 又因为 `FinalizeInstall` 收尾会把 `.backup` 整个 `RMDir /r`，
  ; 备份等于没备份 —— 用户在 `D:\Tools` 里装一次，他自己的程序文件就永久消失。
  ; 安装器只该动"上一次自己装的同名文件"，这也是回滚能还原的范围。
  CreateDirectory "$INSTDIR\${BACKUP_DIR}"
  ${If} ${FileExists} "$INSTDIR\noadime-tsf-x64.dll"
    CopyFiles /SILENT "$INSTDIR\noadime-tsf-x64.dll" "$INSTDIR\${BACKUP_DIR}"
    Delete "$INSTDIR\noadime-tsf-x64.dll"
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\noadime-tsf-x86.dll"
    CopyFiles /SILENT "$INSTDIR\noadime-tsf-x86.dll" "$INSTDIR\${BACKUP_DIR}"
    Delete "$INSTDIR\noadime-tsf-x86.dll"
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\noadime-reg-x64.exe"
    CopyFiles /SILENT "$INSTDIR\noadime-reg-x64.exe" "$INSTDIR\${BACKUP_DIR}"
    Delete "$INSTDIR\noadime-reg-x64.exe"
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\noadime-reg-x86.exe"
    CopyFiles /SILENT "$INSTDIR\noadime-reg-x86.exe" "$INSTDIR\${BACKUP_DIR}"
    Delete "$INSTDIR\noadime-reg-x86.exe"
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\noadime-settings.exe"
    CopyFiles /SILENT "$INSTDIR\noadime-settings.exe" "$INSTDIR\${BACKUP_DIR}"
    Delete "$INSTDIR\noadime-settings.exe"
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\noadime-dict-x64.exe"
    CopyFiles /SILENT "$INSTDIR\noadime-dict-x64.exe" "$INSTDIR\${BACKUP_DIR}"
    Delete "$INSTDIR\noadime-dict-x64.exe"
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\noadime.ico"
    CopyFiles /SILENT "$INSTDIR\noadime.ico" "$INSTDIR\${BACKUP_DIR}"
    Delete "$INSTDIR\noadime.ico"
  ${EndIf}

  ; [C3] 把 .staging 内容搬到顶层
  ; 子目录逐层显式列举，**不依赖 `CopyFiles` 到底递不递归**：NSIS 官方文档没有
  ; 写清这一点（`/FILESONLY` 这个开关名反而暗示默认会带目录），而两种语义在
  ; 真实安装器上的差异我这边没能实测到，所以按"两种语义下都正确"来写：
  ; 若递归，整体复制会合并进已存在的 `$INSTDIR\dict`；若不递归，就靠下面第二
  ; 条 `CopyFiles` 把 `dict\` 搬过去。两种情况 `main.dict` 都到位。
  ; 代价是"payload 结构变了要同步改这里" —— 这条约束由 `scripts\package.cmd`
  ; 的构建期断言兜住（子目录集合对不上就 exit /b 1）。
  ;
  ; 错误标志：NSIS 的错误标志是"粘"的，而且 `RMDir` 也会置位（"任一文件或目录
  ; 删不掉就置错误标志"）。所以每步 `ClearErrors` 后立刻查，`RMDir /r .staging`
  ; 放到全部检查之后，避免它把 `CopyFiles` 的失败标志覆盖掉。
  ClearErrors
  CreateDirectory "$INSTDIR\dict"
  CopyFiles /SILENT "$INSTDIR\${STAGING_DIR}\*.*" "$INSTDIR"
  ${If} ${Errors}
    SetErrorLevel 23
    StrCpy $0 "1"
    Return
  ${EndIf}
  ClearErrors
  CopyFiles /SILENT "$INSTDIR\${STAGING_DIR}\dict\*.*" "$INSTDIR\dict"
  ${If} ${Errors}
    SetErrorLevel 23
    StrCpy $0 "1"
    Return
  ${EndIf}
  RMDir /r "$INSTDIR\${STAGING_DIR}"

  ; 恢复用户数据
  ${If} ${FileExists} "$INSTDIR\${KEEP_DATA_DIR}\*.*"
    RMDir /r "$INSTDIR\data"
    Rename "$INSTDIR\${KEEP_DATA_DIR}" "$INSTDIR\data"
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\${KEEP_DICT_DIR}\user.dict"
    CreateDirectory "$INSTDIR\dict"
    CopyFiles /SILENT "$INSTDIR\${KEEP_DICT_DIR}\user.dict" "$INSTDIR\dict"
    RMDir /r "$INSTDIR\${KEEP_DICT_DIR}"
  ${EndIf}

  ; 用户短语样例：不存在才复制
  ; CopyFiles 的第二个参数是**目录**，不是目标文件名。原来这里写的是
  ; "$INSTDIR\data\custom_phrases.txt"，SHFileOperation 拿一个文件名当目录，
  ; 静默失败 —— data\ 建出来了、custom_phrases.txt 永远不存在（实测安装后
  ; data\ 下空空如也）。先复制进目录，再改名。
  ${IfNot} ${FileExists} "$INSTDIR\data\custom_phrases.txt"
    CreateDirectory "$INSTDIR\data"
    CopyFiles /SILENT "$INSTDIR\custom_phrases.sample.txt" "$INSTDIR\data"
    Rename "$INSTDIR\data\custom_phrases.sample.txt" "$INSTDIR\data\custom_phrases.txt"
  ${EndIf}
FunctionEnd

; ---------------------------------------------------------------------------
; [R] 注册两个位宽（任一失败 → 两个都 unregister 并回滚）
; ---------------------------------------------------------------------------
Function RegisterTips
  StrCpy $0 "0"
  ExecWait '"$INSTDIR\noadime-reg-x64.exe" register --dir "$INSTDIR"' $1
  ${If} $1 != "0"
    StrCpy $0 "1"
  ${EndIf}
  ExecWait '"$INSTDIR\noadime-reg-x86.exe" register --dir "$INSTDIR"' $2
  ${If} $2 != "0"
    StrCpy $0 "1"
  ${EndIf}
  ${If} $0 != "0"
    ; 半注册状态必须清干净，否则语言列表会出现残条。
    ExecWait '"$INSTDIR\noadime-reg-x64.exe" unregister' $3
    ExecWait '"$INSTDIR\noadime-reg-x86.exe" unregister' $4
  ${EndIf}
FunctionEnd

; ---------------------------------------------------------------------------
; [V] 自检
; ---------------------------------------------------------------------------
Function VerifyInstall
  StrCpy $0 "0"

  ; 先验"东西真的落地了"。这一步不是重复劳动：payload 里 dict\ 子树曾经在
  ; [C3] 的 CopyFiles 通配符里被整棵丢掉，而注册助手照样返回 0 —— 只看退出码
  ; 的验收会放行一个没有词库的安装。
  ${IfNot} ${FileExists} "$INSTDIR\dict\main.dict"
    StrCpy $0 "1"
  ${EndIf}
  ${IfNot} ${FileExists} "$INSTDIR\dict\scheme.bin"
    StrCpy $0 "1"
  ${EndIf}
  ${IfNot} ${FileExists} "$INSTDIR\noadime-tsf-x64.dll"
    StrCpy $0 "1"
  ${EndIf}
  ${IfNot} ${FileExists} "$INSTDIR\noadime-tsf-x86.dll"
    StrCpy $0 "1"
  ${EndIf}
  ${IfNot} ${FileExists} "$INSTDIR\noadime-reg-x64.exe"
    StrCpy $0 "1"
  ${EndIf}
  ${IfNot} ${FileExists} "$INSTDIR\noadime-reg-x86.exe"
    StrCpy $0 "1"
  ${EndIf}
  ${IfNot} ${FileExists} "$INSTDIR\noadime-settings.exe"
    StrCpy $0 "1"
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\.staging\*.*"
    StrCpy $0 "1"
  ${EndIf}

  ExecWait '"$INSTDIR\noadime-reg-x64.exe" verify --dir "$INSTDIR"' $1
  ${If} $1 != "0"
    StrCpy $0 "1"
  ${EndIf}
  ExecWait '"$INSTDIR\noadime-reg-x86.exe" verify --dir "$INSTDIR"' $2
  ${If} $2 != "0"
    StrCpy $0 "1"
  ${EndIf}
FunctionEnd

; ---------------------------------------------------------------------------
; [F] 收尾：写版本文件、登记卸载信息、刷新外壳
; ---------------------------------------------------------------------------
Function FinalizeInstall
  StrCpy $0 "0"
  ClearErrors
  CreateDirectory "$INSTDIR\config"
  IfErrors finalize_install_failed
  ClearErrors
  FileOpen $3 "$INSTDIR\config\build.ver" w
  IfErrors finalize_install_failed
  FileWrite $3 "${APP_VERSION}$\r$\n"
  IfErrors finalize_install_file_failed
  FileClose $3

  ClearErrors
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\noadime.ico"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
  IfErrors finalize_install_failed

  ; 可选恢复值可能不存在；DeleteRegValue 在“值不存在”时也会设置
  ; NSIS 错误标志，因此不能把这些删除操作并入上面的写入检查。
  ClearErrors
  DeleteRegValue HKLM "${APP_KEY}" "CleanupPending"
  DeleteRegValue HKLM "${APP_KEY}" "CleanupMarkerReady"
  DeleteRegValue HKLM "${APP_KEY}" "CleanupMarkerPath"
  ClearErrors
  WriteRegStr HKLM "${APP_KEY}" "InstallDir" "$INSTDIR"
  IfErrors finalize_install_failed

  ClearErrors
  WriteUninstaller "$INSTDIR\uninstall.exe"
  IfErrors finalize_install_failed
  IfFileExists "$INSTDIR\uninstall.exe" 0 finalize_install_failed

  ClearErrors
  CreateDirectory "$SMPROGRAMS\NoAdIME"
  IfErrors finalize_install_failed
  CreateShortCut "$SMPROGRAMS\NoAdIME\NoAdIME 设置.lnk" "$INSTDIR\noadime-settings.exe"
  IfFileExists "$SMPROGRAMS\NoAdIME\NoAdIME 设置.lnk" 0 finalize_install_failed

  RMDir /r "$INSTDIR\${BACKUP_DIR}"
  RMDir /r "$INSTDIR\${KEEP_DATA_DIR}"
  RMDir /r "$INSTDIR\${KEEP_DICT_DIR}"

  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Software\Microsoft\CTF" /TIMEOUT=1000
  Return

  finalize_install_file_failed:
    FileClose $3
  finalize_install_failed:
    StrCpy $0 "1"
FunctionEnd
