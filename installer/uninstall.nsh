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
    "只移除程序与输入法注册。下次安装可直接覆盖，继续使用旧数据和设置。"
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

; 仅当目录带有 NoAdIME 的 build.ver 标记且不是受限系统目录时，才允许递归删除。
; 这既满足“选择删除时整目录清理”，也避免被篡改的 InstallDir 把系统目录当目标。
Function un.RemoveInstallFolder
  StrLen $R2 "$INSTDIR"
  ${If} $R2 <= 3
    Goto un_remove_folder_unsafe
  ${EndIf}
  ${IfNot} ${FileExists} "$INSTDIR\config\build.ver"
    Goto un_remove_folder_unsafe
  ${EndIf}
  Call un.HasDotDot
  ${If} $R0 == "1"
    Goto un_remove_folder_unsafe
  ${EndIf}

  ReadEnvStr $R1 "SystemRoot"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Goto un_remove_folder_unsafe
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "windir"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Goto un_remove_folder_unsafe
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramFiles"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Goto un_remove_folder_unsafe
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramFiles(x86)"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Goto un_remove_folder_unsafe
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "ProgramW6432"
  ${If} $R1 != ""
    Call un.IsPrefix
    ${If} $R0 == "1"
      Goto un_remove_folder_unsafe
    ${EndIf}
  ${EndIf}
  ReadEnvStr $R1 "SystemDrive"
  StrCpy $R1 "$R1\ProgramData"
  Call un.IsPrefix
  ${If} $R0 == "1"
    Goto un_remove_folder_unsafe
  ${EndIf}
  ReadEnvStr $R1 "SystemDrive"
  StrCpy $R1 "$R1\Users"
  Call un.IsPrefix
  ${If} $R0 == "1"
    Goto un_remove_folder_unsafe
  ${EndIf}

  SetOutPath "$TEMP"
  RMDir /r /REBOOTOK "$INSTDIR"
  Return

  un_remove_folder_unsafe:
    MessageBox MB_ICONSTOP|MB_OK \
      "为保护系统安全，未递归删除以下安装目录：$\r$\n$\r$\n$INSTDIR$\r$\n$\r$\n该目录不是有效的 NoAdIME 安装目录，或位于系统保留位置。程序和用户数据已按清单清理。"
FunctionEnd

; 卸载节里的 Call 只能调用 `un.` 前缀的函数（NSIS 硬性规则）。
Function un.UninstallMain
  ; ── 1) 静默分支的保守默认值
  ; 交互式路径已在 un.UninstallDataPageLeave 中写入选择。静默卸载不显示页面，
  ; 因此这里明确走“保留”，绝不能依赖 MessageBox/页面在 /S 下的隐式行为。
  ${If} ${Silent}
    StrCpy $DeleteUserData "0"
    ; 构建期测试开关，只用于无人值守执行删除分支；发布包装不定义。
    !ifdef NOADIME_TEST_DELETE_USER_DATA
      StrCpy $DeleteUserData "1"
    !endif
  ${EndIf}

  ; ── 2) 注销 TIP（两个位宽都要清）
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
  ; Win10/11 语言条使用当前用户 InputMethodTips；只删 HKLM 会留下可切换残条。
  DeleteRegValue HKCU "Control Panel\International\User Profile\zh-Hans-CN" \
    "0804:${TIP_CLSID}{C7D2B4A5-1E3F-4A6B-8C9D-0E1F2A3B4C5D}"
  DeleteRegKey HKLM "${UNINST_KEY}"
  Delete "$SMPROGRAMS\NoAdIME\NoAdIME 设置.lnk"
  RMDir "$SMPROGRAMS\NoAdIME"

  ; ── 2b) 让常驻进程先把 TIP 卸下来，再删文件
  ; 顺序是有讲究的：注册表刚被清空 + 广播 WM_SETTINGCHANGE 之后，
  ; MSCTF 会把不再被引用的文本服务模块从宿主进程里卸载。先广播、后删文件，
  ; 才有一线机会不重启就删掉正被映射的 DLL。原来这两句放在第 5 步（文件已经
  ; 删过一轮之后）才发广播，等于把唯一能救场的时机浪费在事后。
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Software\Microsoft\CTF" /TIMEOUT=1000

  ; 广播之后**等**宿主把模块放掉 —— 但不用固定的 Sleep。
  ; 这里原来写的是 `Sleep 800`，实测（真机）800 ms 之后 DLL 仍被 explorer.exe
  ; 与另一个 TSF 宿主映射着，删除照旧失败。固定等待的问题在于它是赌：
  ; 赌短了没用，赌长了白等。改成"最多等 3 秒（10 × 300ms），一旦可写就立刻往下"。
  ; 判定手段是 FileOpen 追加打开（要写权限，但不写任何字节）：
  ; 被映像映射的 PE 文件会拒绝一切写打开，所以"能打开"就等于"已经放掉"。
  ; 文件不存在时整段跳过（否则 FileOpen "a" 会把它创建出来）。
  StrCpy $3 "0"
  IfFileExists "$INSTDIR\noadime-tsf-x64.dll" 0 wait_done
  wait_loop:
    ClearErrors
    FileOpen $9 "$INSTDIR\noadime-tsf-x64.dll" a
    IfErrors 0 wait_released
    IntOp $3 $3 + 1
    IntCmp $3 10 wait_done
    Sleep 300
    Goto wait_loop
  wait_released:
    FileClose $9
  wait_done:

  ; ── 3) 删程序文件（先删程序，再按用户选择处理数据）
  ; **不要** `RMDir /r "$INSTDIR\dict"`：dict\ 里躺着用户数据 dict\user.dict。
  ; 原来这一行在第 4 步之前执行，等于无论用户选"保留"还是"删除"，user.dict
  ; 都已经先被删掉了 —— 这就是 A5 明令禁止的"部分删除路径"：词频和短语被
  ; 保留、已导入词库却消失。程序数据逐文件点名删，用户数据只由第 4 步处置。
  Delete "$INSTDIR\dict\main.dict"
  Delete "$INSTDIR\dict\scheme.bin"
  Delete "$INSTDIR\dict\BUILD-NOTES.txt"
  ; TIP 的两个 DLL 用 /REBOOTOK。
  ; 实测（真机，卸载后立即核查）：noadime-tsf-x64.dll 留在原地，
  ; `tasklist /m noadime-tsf-x64.dll` 显示 explorer.exe 正加载着它 ——
  ; 这既是"Windows 真的把这个 TIP 激活了"的铁证，也是残留的成因：
  ; 映射中的 PE 映像持有不带 FILE_SHARE_DELETE 的句柄，Delete 必然失败。
  ; NSIS 的 Delete 失败时**不中止**、只把错误码放进 $0，于是卸载器
  ; 报告成功、程序目录看着也空了，只剩一个 DLL，A3 的"安装目录残留 0"直接挂。
  ; /REBOOTOK 的语义正是这个场景：现在删不掉就登记进 PendingFileRenameOperations，
  ; 由系统在下次启动时删除。两个注册助手同理会撞上"文件正在执行"。
  ; 注意 `/REBOOTOK` 写在路径**前面**。
  Delete /REBOOTOK "$INSTDIR\noadime-tsf-x64.dll"
  Delete /REBOOTOK "$INSTDIR\noadime-tsf-x86.dll"
  Delete /REBOOTOK "$INSTDIR\noadime-reg-x64.exe"
  Delete /REBOOTOK "$INSTDIR\noadime-reg-x86.exe"
  Delete /REBOOTOK "$INSTDIR\noadime-settings.exe"
  ; 通配的这两行保留，用来兜住未来新增的模块；它们删不掉的会由上面
  ; 显式的 /REBOOTOK 那四行负责登记。
  Delete "$INSTDIR\*.dll"
  Delete "$INSTDIR\*.exe"
  Delete "$INSTDIR\noadime.ico"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\LICENSES.md"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\BUILD-NOTES.md"
  Delete "$INSTDIR\custom_phrases.sample.txt"
  Delete "$INSTDIR\import-dict.cmd"
  RMDir /r "$INSTDIR\tools"

  ; ── 4) 用户数据：四项同去同留（禁止部分删除）
  ${If} $DeleteUserData == "1"
    ; 「删」在这里不是一次性动作，是一个需要复核的循环。
    ; 原因来自真机实测：跑到第 4 步时 TIP 可能仍然活着（第 3 步的 /REBOOTOK 已经
    ; 说明 DLL 还删不掉、宿主还映射着它），而活着的 TIP 会在下一个写盘周期把刚被
    ; 删掉的 userfreq.bin 原样写回来。于是"选了删除"的结果变成"卸载器说删了、
    ; 重启之后文件还在" —— A3 的"安装目录残留 0"挂掉，而且是不可解释地挂掉。
    ; 处理办法是复核：三类文件全部消失才收手，最多 5 轮、每轮 400 ms。
    ; 多删几次无害（Delete 对不存在的文件不算错）。
    StrCpy $4 "0"
    delete_user_data_loop:
      Delete "$INSTDIR\data\userfreq.bin"
      Delete "$INSTDIR\dict\user.dict"
      Delete "$INSTDIR\data\custom_phrases.txt"
      Delete "$INSTDIR\data\settings.ini"
      ; 词频文件的两个伴生物（见 src/core/user/UserFreqStore.cpp:96 与 :411）：
      ;   userfreq.bin.corrupt-<epochms>  损坏文件被改名备份出来的，是同一份数据的
      ;                                   另一个拷贝 —— 用户选删除就必须一起删，
      ;                                   否则"已删除"是谎话
      ;   userfreq.bin.tmp-<pid>-<n>      原子写的中转文件，写失败会留在原地，纯垃圾
      ; 原来这两个通配一条都没有，卸载完 data\ 里会平白多出若干掉落物（QA 复核 N-5）。
      Delete "$INSTDIR\data\userfreq.bin.corrupt-*"
      IntOp $4 $4 + 1
      ${IfNot} ${FileExists} "$INSTDIR\data\userfreq.bin"
      ${AndIfNot} ${FileExists} "$INSTDIR\dict\user.dict"
      ${AndIfNot} ${FileExists} "$INSTDIR\data\custom_phrases.txt"
      ${AndIfNot} ${FileExists} "$INSTDIR\data\settings.ini"
        Goto delete_user_data_done
      ${EndIf}
      IntCmp $4 5 delete_user_data_done
      Sleep 400
      Goto delete_user_data_loop
    delete_user_data_done:
    Delete "$INSTDIR\data\KEPT-DATA.txt"
    ; 复核窗口过了还在的，说明活着的宿主根本不肯放手。再删一次，这次带
    ; /REBOOTOK：删不掉就登记进 PendingFileRenameOperations，由系统下次启动删除。
    ; 这一步是必需的而不是多余的 —— 少了它，被写回来的词频文件会一直活到重启之后，
    ; 用户明明选了删除却永远删不掉，而且没有任何机制会再碰它一次。
    Delete /REBOOTOK "$INSTDIR\data\userfreq.bin"
    Delete /REBOOTOK "$INSTDIR\dict\user.dict"
    Delete /REBOOTOK "$INSTDIR\data\custom_phrases.txt"
    Delete /REBOOTOK "$INSTDIR\data\settings.ini"
  ${Else}
    ; 保留说明文件，让用户知道留下的东西是什么（A3 例外条款）。
    ; **只列实际存在的文件**。原来这里无条件写死三行，而实测那一轮只造了
    ; custom_phrases.txt，另外两行对应的路径压根没生成过 —— 于是这份专门
    ; 用来告诉用户"留下了什么"的文件，向用户承诺了三个不存在的文件。
    ; 一个说假话的说明文件比没有说明文件更糟：用户会照着它去找、去找不到、
    ; 然后合理怀疑整个卸载过程。逐项 FileExists 判定，存在才写。
    ; 第二件事：一条都数不出来时**根本不写这个文件**（QA 复核 N-8）。文案是
    ; "The following user data was kept:"，紧跟零条内容，等于自相矛盾。
    ; 所以先累计"留下了一条吗"和"清单正文"，最后才决定要不要落盘。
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
    ; 损坏备份也是用户数据（同一份词频的旧拷贝），存在就要在清单里出现，
    ; 否则 C.3b 的"完备性"不成立。NSIS 没有通配版 FileExists，只能用 FindFirst
    ; 探一次；探不到时 $R9 为空串，此时不调 FindClose（句柄本来就没建立）。
    FindFirst $R8 $R9 "$INSTDIR\data\userfreq.bin.corrupt-*"
    ${If} $R9 != ""
      StrCpy $6 "1"
      StrCpy $7 "$7  data\userfreq.bin.corrupt-* (backup of a corrupt frequency file)$\r$\n"
      FindClose $R8
    ${EndIf}
    ${If} $6 == "1"
      FileOpen $1 "$INSTDIR\data\KEPT-DATA.txt" w
      FileWrite $1 "NoAdIME was uninstalled. The following user data was kept:$\r$\n"
      FileWrite $1 "$7"
      FileWrite $1 "$\r$\nYou may delete this folder manually at any time.$\r$\n"
      FileClose $1
    ${Else}
      ; 什么都没留下 → 不写说明文件；顺手把上一次卸载可能留下的旧说明清掉，
      ; 否则它会继续对用户承诺一堆早就被删掉的文件。
      Delete "$INSTDIR\data\KEPT-DATA.txt"
    ${EndIf}
  ${EndIf}

  ; data\userfreq.bin.tmp-<pid>-<n> 是原子写的中转文件，没有任何语义、谁都不会去读。
  ; 它跟"保留哪四项"无关，所以在 if/else 之外无条件清。
  Delete "$INSTDIR\data\userfreq.bin.tmp-*"

  ; ── 5) 收尾
  ; 用户选择“删除”时，递归移除整个安装目录；函数内置 build.ver 与系统目录校验，
  ; 防止被篡改的 InstallDir 指向盘符根或系统目录。选择“保留”时只清程序中间目录，
  ; data / dict / config\build.ver 均保留，下一次安装可原位覆盖并恢复旧数据。
  ${If} $DeleteUserData == "1"
    DeleteRegKey HKLM "${APP_KEY}"
    Call un.RemoveInstallFolder
  ${EndIf}

  ; 安装器自己的中间目录先清掉（它们只可能是安装/回滚没走完留下的残渣）。
  RMDir /r "$INSTDIR\${STAGING_DIR}"
  RMDir /r "$INSTDIR\${BACKUP_DIR}"
  RMDir /r "$INSTDIR\${KEEP_DATA_DIR}"
  RMDir /r "$INSTDIR\${KEEP_DICT_DIR}"
  ; data\logs 是程序自己的日志，不是用户数据，跟着程序一起走。
  RMDir /r "$INSTDIR\data\logs"
  RMDir "$INSTDIR\tools"
  ${If} $DeleteUserData == "1"
    RMDir /r "$INSTDIR\config"
  ${EndIf}
  RMDir "$INSTDIR\dict"
  RMDir "$INSTDIR\data"
  RMDir "$INSTDIR"

  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'

  ; ── 6) 是否还有被宿主进程占着、只能靠重启删掉的模块？
  ; 不检测就等于向用户撒谎：卸载器返回 0、弹窗说"已卸载"，而目录里还躺着
  ; 一个 DLL（实测就是这么发生的）。检测到了就把话说清楚，并明确告知
  ; 删除已由系统登记，重启后自动完成 —— 而不是让用户自己去猜。
  ;
  ; 检测对象是四个模块，不只两个 TSF DLL：两个注册助手（noadime-reg-*.exe）
  ; 同样是"可能正在执行的 exe"，/REBOOTOK 删不掉时一样会产生待删登记。
  ; 只探两个 DLL 会让"reg 助手删不掉"这种情形完全静默（QA 复核 N-4）。
  StrCpy $RebootPending "0"
  ${If} ${FileExists} "$INSTDIR\noadime-tsf-x64.dll"
  ${OrIf} ${FileExists} "$INSTDIR\noadime-tsf-x86.dll"
  ${OrIf} ${FileExists} "$INSTDIR\noadime-reg-x64.exe"
  ${OrIf} ${FileExists} "$INSTDIR\noadime-reg-x86.exe"
    StrCpy $RebootPending "1"
  ${EndIf}
  ; 用户选了删除、数据文件却还在（活着的 TIP 又写回来了）→ 同样属于"重启后才干净"。
  ; 保留分支里那三个文件是**故意**留下的，绝不能算进这里，所以必须用
  ; $DeleteUserData 把关，否则每一次正常卸载都会被误报成"待重启"。
  ${If} $DeleteUserData == "1"
  ${AndIf} ${FileExists} "$INSTDIR\data\userfreq.bin"
    StrCpy $RebootPending "1"
  ${EndIf}
  ${If} $DeleteUserData == "1"
  ${AndIf} ${FileExists} "$INSTDIR\data\settings.ini"
    StrCpy $RebootPending "1"
  ${EndIf}
  ${If} $DeleteUserData == "1"
  ${AndIf} ${FileExists} "$INSTDIR\*.*"
    StrCpy $RebootPending "1"
  ${EndIf}

  ; 再读一次 NSIS 自己的 reboot flag（QA 复核 N-6：原来整个脚本从头到尾没读过它）。
  ; 这是"系统确实登记了待删条目"的唯一正面证据：/REBOOTOK 只有在当时删不掉的情况下
  ; 才会登记并置位这个 flag。只靠 FileExists 反推是不成立的 —— 文件还在 ≠ 登记成功。
  ; 因此 flag=1 才敢说"已登记、重启自动删"；flag=0 就只说"重启后再看一眼"。
  ; 这里**不清除** flag：留着它，卸载器退出时会自己问一句"是否立即重启"，
  ; 而那正好是此刻唯一能让目录真正变干净的动作。
  StrCpy $8 "0"
  IfRebootFlag 0 +2
    StrCpy $8 "1"

  StrCpy $2 ""
  ${If} $8 == "1"
    StrCpy $2 "$\r$\n$\r$\nNote: some files are still held by a running process (normally explorer.exe). Windows has scheduled them for deletion and will remove them automatically the next time you restart."
  ${ElseIf} $RebootPending == "1"
    StrCpy $2 "$\r$\n$\r$\nNote: some files could not be removed because a running process (normally explorer.exe) holds them. Restart Windows and check the install folder again."
  ${EndIf}

  ; ── 7) A3 判定提示：语言列表要注销/重启后才刷新
  ;
  ; 关于退出码，必须先说清楚一件事（QA 复核 N-2，这条推翻了本项目验收脚本的既有假设）：
  ; `uninstall.exe /S` 的退出码**不是**卸载结果。NSIS 卸载器会先把自身复制到
  ; %TEMP%\~nsu<N>.tmp\Un.exe 再执行，外层 stub 立刻以 0 退出，真实卸载在另一个
  ; 进程里再跑十几秒。所以任何"看退出码 0 就判通过"的验证都是竞态误判。
  ; 下面这个 SetErrorLevel 只对"直接运行 %TEMP% 里的 Un.exe"或"在同一进程里"
  ; 有意义，对调用 uninstall.exe 的人无效 —— 写它是因为不写就彻底没有信号，
  ; 写了至少留一个可被有耐心的验证者读到的结论。正确的验收姿势见
  ; docs/manual-acceptance.md C.0（等 Un 进程退出 / 轮询目标状态）。
  ${If} $RebootPending == "1"
    SetErrorLevel 10
  ${EndIf}

  StrCpy $5 "用户数据和安装文件夹已保留；下次安装可直接覆盖并沿用旧数据。"
  ${If} $DeleteUserData == "1"
    StrCpy $5 "已按选择清理用户数据和安装文件夹；仍被占用的文件将在重启后删除。"
  ${EndIf}

  MessageBox MB_ICONINFORMATION|MB_OK \
    "NoAdIME 已卸载。$\r$\n$\r$\n$5$\r$\n$\r$\nWindows 需要注销或重启才会刷新输入法列表，请重新登录后确认 NoAdIME 不再出现。$2"
FunctionEnd
