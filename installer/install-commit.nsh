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
  CreateDirectory "$INSTDIR\config"
  FileOpen $3 "$INSTDIR\config\build.ver" w
  FileWrite $3 "${APP_VERSION}$\r$\n"
  FileClose $3

  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\noadime.ico"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${APP_KEY}" "InstallDir" "$INSTDIR"
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1

  WriteUninstaller "$INSTDIR\uninstall.exe"

  CreateDirectory "$SMPROGRAMS\NoAdIME"
  CreateShortCut "$SMPROGRAMS\NoAdIME\NoAdIME 设置.lnk" "$INSTDIR\noadime-settings.exe"

  RMDir /r "$INSTDIR\${BACKUP_DIR}"
  RMDir /r "$INSTDIR\${KEEP_DATA_DIR}"
  RMDir /r "$INSTDIR\${KEEP_DICT_DIR}"

  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Software\Microsoft\CTF" /TIMEOUT=1000
FunctionEnd
