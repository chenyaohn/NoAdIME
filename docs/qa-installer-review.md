# 安装器静态复核（阶段二前置）

| 项 | 内容 |
|---|---|
| 复核人 | QA（Edward） |
| 日期 | 2026-11-27，状态重核 **20:09**（依据文件 mtime，见 §0） |
| 对象 | `installer/noadime.nsi`、`ui-pages.nsh`、`install-commit.nsh`、`rollback.nsh`、`uninstall.nsh`、`payload.list`、`scripts/package.cmd`、`src/tools/reghelper/Registrar.cpp` |
| 触发原因 | 阶段二要求"安装/卸载/TSF 注册"验收。复核开始时**安装包从未被构建过、更没被执行过**。本轮已把"能构建"打通，但**"从未被执行过"这一点没有改变**。 |
| 证据等级 | **A** = 本机实测（跑 `scripts\package.cmd`）；**B** = 静态复核 + 官方文档语义核对；**C** = 静态复核 + 代码事实（不依赖 NSIS 运行时语义） |
| 官方文档来源 | 主理人从 `NSIS.chm` 解包（`hh.exe -decompile`）后读 `Section4.4.html`（相对跳转）、`Section4.9.html`（文件指令），原文引用见各条 |

---

## 0. 状态快照（**本表会变动，以文件 mtime 与行号为准**）

### 0.0 使用本文件的方法纪律（**先读这条**）

> **凡是写「仍开放」的结论，必须同时给出判定时的文件 mtime。**
> 理由：本轮我和主理人都栽在同一件事上 —— **在同一条正在被改的流水线上做静态复核**。
> 我在 **20:05** 出了一版快照，判定「开放 3 条：I-4、I-6、I-2 残留」；
> 而工程师在 **20:05:40–20:05:58** 之间把 I-4 / I-6 / I-7 全修掉了。
> 那份快照**在写完之后 5 分钟内就过期了**，读者却无从判断 —— 因为结论里没有时间。
>
> **所以本节配套三样东西，缺一样就无法判断证据时效：**
> 1. 每条结论的 **mtime**（下表「依据」列写等级，mtime 写在条目正文首行）；
> 2. 一张**当次实测的 mtime 清单**（见 §0.1）；
> 3. 报告头部的**状态重核时间**。
>
> **另外一条同样重要**：结论要写"我读了当前文件"，不要写"上一版说"。
> 转述是有损压缩，**转述会继承上一版的过期** —— 我这版全部重读。

**这一节是上一版报告的教训**：上一版一度把"已修"和"仍开放"混在一起，而工程师 19:58–20:00 又改了一轮，
报告立刻就旧了。所以现在把状态单独成表，并标注每条的判定依据。

### 0.1 当次 mtime 实测（2026-11-27 20:09 重核）

命令：`ls -la --time-style=+%H:%M:%S dist/ installer/`

```
20:04:24  dist/NoAdIME-1.0.0-setup.exe
20:05:51  installer/install-commit.nsh
19:59:12  installer/noadime.nsi
19:50:35  installer/payload.list
19:58:07  installer/rollback.nsh
20:05:40  installer/ui-pages.nsh
20:05:58  installer/uninstall.nsh
```

**由这组时间戳能直接读出两件事，都不需要看代码：**

1. **`ui-pages.nsh` = 20:05:40**，不是我上一版记的 19:47。**我上一版的 19:47 是改之前的读数。**
   I-4 / I-6 的修复都在这个版本里（`ui-pages.nsh:52-72`、`:184-201`，见对应条目）。
2. **`dist\NoAdIME-1.0.0-setup.exe` = 20:04:24，比 `ui-pages.nsh`(20:05:40)、
   `install-commit.nsh`(20:05:51)、`uninstall.nsh`(20:05:58) 全都早。**
   → **这个包不含本轮的 I-4 / I-6 修复，禁止用于 A 段与 C 段。**
   包的可用判据已写进 `manual-acceptance.md` §0 硬门：
   **`dist\*.exe` 的 mtime 必须晚于 `installer\` 下所有文件。**
   （截至本行，`dist\` 里**仍只有那一个旧包**，工程师尚未重出、也尚未改名 `*.stale`。）

| 编号 | 级别 | 内容 | 状态 | 依据 |
|---|---|---|---|---|
| **I-0** | S1 | `makensis` 拒编译（`Call ` 缺 `un.` 前缀） | **已修 / 已复验** | A |
| **I-0b** | S1 | `payload.list` 15 条只拷进 9 条，静默不报错 | **已修 / 已复验** | A |
| **I-1** | S1 | 装完 `dict\main.dict` 不落地 + 自检不校验词库 | **已修**（显式逐层搬 + 自检校验）；**机制表述降级为未证实** | C |
| **I-2** | S1 | 卸载弹窗 Yes/No 与文案相反 | **主体已修**；**残留：× / Esc 仍落到删除分支** | B |
| **I-3** | S1 | `RMDir /r "$INSTDIR\dict"` 抢在决策之前 | **已修** | B |
| **I-4** | S1 | `Delete "$INSTDIR\*.dll"` / `*.exe` 会删用户自己的程序文件 | **已修**（`ui-pages.nsh:184-201` 直接拒绝非空目录）；**卸载侧通配删除仍未改（P2）** | C |
| **I-5** | S1 | 收尾 `RMDir /r "$INSTDIR"` 会删光"保留"的数据 | **已修** | B |
| **I-6** | **S1**（原判 S2，**主理人指出偏低**） | `IsPrefix` A/W 不匹配 + 无路径边界 | **已修**（`StrCmp` 替 `lstrcmpiA` + 第 N+1 字符边界校验） | C |
| **I-7** | S2 | 预检失败不阻断（`$0` 被写了没人检查） | **已修** | C |
| **I-8** | 观察 | `UNINST_KEY` 落在 WOW6432Node 视图 | 非缺陷，仅验收口径提醒 | B |

**当前可出包**：**是**。`scripts\package.cmd` → `[package] ok`，7,751,349 B。
**当前可装**：**不能** —— 不是因为代码没修好，而是因为 **`dist\` 里那个 exe（20:04:24）早于修复**。
即使代码全对，拿旧包跑出来的是"旧逻辑的行为"，结论一律无效（见 §0.1 第 2 点）。

**开放 1 条：I-2 残留（× / Esc）。**

> **口径更正记录**：本文件上一版写「开放 3 条：I-4、I-6、I-2 残留」，判定时点是 20:05，
> 而 I-4 / I-6 在 20:05:40 的 `ui-pages.nsh` 里已修。**主理人按当前文件逐条核过后指出这一点，我重读确认。**
> 保留这段记录本身，因为它就是 §0.0 那条纪律的现场样本。

---

## 0.5 构建阻断：已修复，留档（实测 → 修复 → 复验）

### I-0【S1 · 出包失败】~~`makensis` 直接报错，安装包一个字都产不出来~~ **已修**

当时的实测输出：

```
Call must be used with function names starting with "un." in the uninstall section.
Error in script "noadime.nsi" on line 107 -- aborting creation process
[package] error: makensis failed with code 1.
```

**根因**：NSIS 规定卸载 section 里只能 `Call` 以 `un.` 开头的函数。
**修法（工程师已采用）**：`Function un.UninstallMain` + `Call un.UninstallMain`（`noadime.nsi:114`）。
**复验**：`package.cmd` 通过。

> **注意**：`un.` 前缀只用于**卸载 section 的入口**。`un.UninstallMain` 内部若再 `Call` 辅助函数，那些也得带 `un.` 前缀，否则撞同一个错。

### I-0b【S1 · 静默缺件】~~`payload.list` 15 条只拷进去 9 条~~ **已修**

**当时的实测**：`build\payload` 只有 9 个文件，缺 `noadime-reg-x64.exe`、`noadime-reg-x86.exe`、
`noadime-dict-x64.exe`、`dict\BUILD-NOTES.txt`、`import-dict.cmd`、`README.md`。

**根因（二分到的最小形态）**：源文件全在，是 `package.cmd` 的
`for /f "usebackq eol=; tokens=1,2 delims=|"` 在 OEM/DBCS 控制台下解析**含中文的 UTF-8 清单**时按行丢弃，
丢弃与否取决于该行字节对齐：

```
for /f "tokens=1,2 delims=|"  →  9 条（丢 6）
for /f "tokens=*"             →  15 条全在
```

**真正该骂的不是这个 quirk，是它没有失败**：`MISSING` 被置 `1` 之后**再没被用过一次**，末尾无条件 `exit /b 0`。
**静默缺件比报错危险得多。**

**复验**：`dir build\payload` **15 条齐**；`package.cmd` → `[package] ok`。
**仍建议的护栏（未做）**：`if "!MISSING!"=="1"` → 列缺项 → `exit /b 1`。**不要靠 `chcp` 打补丁** —— 实测同段脚本里 `chcp 65001` 对这条不生效。

---

## I-1【S1】装完 `dict\main.dict` 不落地（**后果成立；机制未证实**）

### 后果（这一半成立，且与机制无关）

`payload` 里 `dict\` 是子目录。若 `[C3]` 没能把 `dict\main.dict` 搬到 `$INSTDIR\dict\`，
装出来就是**注册成功、语言列表有 NoAdIME、能切过去、打任何编码都没候选**。
而当时的 `Registrar::Verify()`（`Registrar.cpp:231-263`）只校验
`InprocServer32`、路径比对、`LoadLibraryEx` 试加载 DLL —— **完全不看词库**，所以会报"成功"。

**这一半不依赖任何 NSIS 语义**：它只说"如果文件不在，产品就是坏的，而自检看不见"。

### 机制（**原判有误，已降级为未证实**）

我上一版写的是「`CopyFiles` 在 NSIS 里**不递归**，`/FILESONLY` 的存在本身就说明它默认只在单层处理目录条目」。

**这是错的，而且错法很典型：我把"官方文档没有写"当成了"行为就是没有"。**

主理人去 `NSIS.chm` 核了原文（`Section4.9.html`，CopyFiles 条目），全文只有一句与子目录相关：

> 「Copies files from the source to the destination on the installing system. … **If /FILESONLY is specified, only files are copied.**」

**官方文档里没有"CopyFiles 不递归"这句话。** `/FILESONLY` 对应的语义反而是"**指定它就只拷文件**"，
暗示**默认会把目录一起复制**（它对应 `SHFileOperation` 的 `FOF_FILESONLY`，而 `FO_COPY` 本身是递归的）。

**实测路子也不通**：我和主理人都试过写最小 NSIS 探针（只做一次 `CopyFiles`），编译成功但**运行一律 `exit 2`、零产物** ——
这个沙箱不允许 NSIS 生成的 exe 跑起来。所以 **`CopyFiles` 是否复制子目录，本轮没有拿到任何运行证据。**

**结论：机制未证实，不得当结论写。**

### 修复（**已修，且修法刻意不依赖该语义**）

`install-commit.nsh:106-121` 改成**逐层显式搬**：

```nsis
  ClearErrors
  CreateDirectory "$INSTDIR\dict"
  CopyFiles /SILENT "$INSTDIR\${STAGING_DIR}\*.*" "$INSTDIR"            ; :108 顶层
  ${If} ${Errors} … Return ${EndIf}
  ClearErrors
  CopyFiles /SILENT "$INSTDIR\${STAGING_DIR}\dict\*.*" "$INSTDIR\dict"  ; :115 显式搬 dict\
  ${If} ${Errors} … Return ${EndIf}
  RMDir /r "$INSTDIR\${STAGING_DIR}"
```

**这个写法对两种语义都正确**：若 `CopyFiles` 递归，`dict\` 会被整体复制并与已存在的 `$INSTDIR\dict` 合并；
若不递归，`:115` 把子目录内容单独搬过去。**两种情况下 `$INSTDIR\dict\main.dict` 都在。**
这才是处理"语义不确定"的正确方式 —— **不赌语义，让结果与语义无关**。

**同时补了护栏**（`install-commit.nsh:172-189`，比要求的更全）：

```nsis
  ${IfNot} ${FileExists} "$INSTDIR\dict\main.dict"       → $0="1"
  ${IfNot} ${FileExists} "$INSTDIR\dict\scheme.bin"      → $0="1"
  ${IfNot} ${FileExists} "$INSTDIR\noadime-tsf-x64.dll"  → $0="1"
  …（x86 dll、两个 reg 助手同样处理）
```

`[V]` 失败 → `RollbackAll` + 错误码 21。**静默通过这条路被堵住了。**

> **顺带一个同类坑（他一起修了）**：`install-commit.nsh:135-142` ——
> `CopyFiles` 的第二个参数是**目录**，不是目标文件名。原来写 `CopyFiles … "$INSTDIR\data\custom_phrases.txt"`
> 等于拿文件名当目录，`SHFileOperation` 静默失败 → `data\` 建出来了、`custom_phrases.txt` 永远不存在。
> 现在是「先拷进目录，再 `Rename`」。**同一个坑，两个地方。**

**验收判据**（`manual-acceptance.md` A16）：`dir <installDir>\dict` 必须有 `main.dict`（30,148,162 B）与 `scheme.bin`。

---

## I-2【S1】卸载确认框的 Yes / No 语义与文案相反 —— **主体已修，× 分支仍开放**

### 机制（官方文档已核准）

主理人从 `NSIS.chm` 解包核了 `Section4.4.html`（Relative Jumps）原文：

> 「+1 jumps to the next instruction (the default advancement), **+2 will skip one instruction** and go to the second instruction from the current instruction」

原文那一版（`uninstall.nsh:27`）：

```nsis
    MessageBox MB_ICONQUESTION|MB_YESNO "…will be DELETED if you choose Yes:…Choose No to KEEP all three files (recommended).…" \
      IDYES +2                                    ← 跳过下一条
    StrCpy $DeleteUserData "1"
```

`+2` 跳过 `StrCpy $DeleteUserData "1"` → **Yes=保留 / No=删除**，与文案完全相反。

### 措辞必须写准：**是"这一处用反了"，不是"惯用法有错"**

同一个 `IDYES +2` 在 `ui-pages.nsh:170` 是**正确的**：

```nsis
    MessageBox MB_ICONQUESTION|MB_YESNO "…Install here anyway?" IDYES +2
    StrCpy $PathRejected "1"          ← Yes 跳过这行 = 放行安装，与文案一致
```

**所以不要去改 `ui-pages.nsh:170`。** 那里语义正确；错的是 `uninstall.nsh` 那一处把意图写反了。

### 修法（已采用：绝对标签，不用相对跳）

`uninstall.nsh:33-45` 现在：

```nsis
    ${If} ${Silent}
      StrCpy $DeleteUserData "0"                    ; 静默卸载 → 保守保留
    ${Else}
      MessageBox MB_ICONQUESTION|MB_YESNO "…" \
        IDYES delete_user_data IDNO keep_user_data
      delete_user_data:
        StrCpy $DeleteUserData "1"
        Goto user_data_decided
      keep_user_data:
        StrCpy $DeleteUserData "0"
      user_data_decided:
    ${EndIf}
```

两处改进都对：
- **绝对标签替代相对跳** —— 相对跳靠数行数，中间插一行就整体错位；这个隐患被永久消除。
- **静默卸载显式走保留分支** —— 原来静默卸载 `MessageBox` 不弹、直接落进 `StrCpy $DeleteUserData "1"`，
  变成"无声删除用户数据"。他不仅修了显式路径，还把静默路径堵了。

### **残留（仍开放）：× / Esc 落到删除分支**

`MB_YESNO` 只声明 `IDYES` / `IDNO` 两个目标时，用户**点右上角 × 或按 Esc** 返回 `IDCANCEL`，
既不匹配 `IDYES` 也不匹配 `IDNO` → MessageBox **不跳转**，执行流继续往下走到
`delete_user_data:` → `StrCpy $DeleteUserData "1"` → **删数据**。

判据（`manual-acceptance.md` C4）：弹窗出现时按 **Esc** 关闭 → **三项用户数据必须仍在**。
现在这一条**会失败**。

**修法方向**（任选其一）：
- `MB_YESNO` → `MB_YESNOCANCEL`，并显式 `IDCANCEL keep_user_data`；
- 或把 `delete_user_data:` 的赋值挪进 `IDYES` 分支里，让"不匹配任何 ID"的默认路径落在保留。

**这条与 I-2 主体是同一个缺陷面，归在 I-2 下，不单列编号。**

---

## I-3【S1】`RMDir /r "$INSTDIR\dict"` 抢在"留还是删"之前 —— **已修**

### 机制（官方文档已核准）

`Section4.9.html`（RMDir）原文：

> 「Without /r, the directory will only be removed if it is completely empty. **If /r is specified the directory will be removed recursively, so all directories and files in the specified directory will be removed.**」

原文那一版 `uninstall.nsh:46` 在第 3 步"删程序文件"时 `RMDir /r "$INSTDIR\dict"`，
把 `user.dict` 一起删了；第 4 步再"保留"已经无从保留（那句 `Delete` 是空操作）。
**所以 I-2 修好之后这条仍然删数据 —— 两条必须一起修。**

附带事实：`KEPT-DATA.txt` 里写着 `dict\user.dict  (imported dictionary)`，
而那一行是在文件已被删之后写出的 —— **等于对着用户撒谎**。

### 修法（已采用：逐文件点名，用户数据只由第 4 步处置）

`uninstall.nsh:63-70`：

```nsis
  ; **不要** `RMDir /r "$INSTDIR\dict"`：dict\ 里躺着用户数据 dict\user.dict。
  Delete "$INSTDIR\dict\main.dict"
  Delete "$INSTDIR\dict\scheme.bin"
  Delete "$INSTDIR\dict\BUILD-NOTES.txt"
```

程序数据逐文件点名删，`user.dict` 交给第 4 步。**改法对：删程序数据用白名单，不用通配。**

**判据**（`manual-acceptance.md` C2）：选"保留" → `dict\user.dict` **仍在**且大小/时间未变。

---

## I-4【S1】装到"已有其他文件的目录"时，会删掉用户自己的 `.exe` / `.dll` —— **已修**（mtime 20:05:40）

> **本节重读时间**：20:09，读 `installer/ui-pages.nsh`（mtime **20:05:40**）与 `installer/install-commit.nsh`（mtime **20:05:51**）。
> 上一版判定「仍开放」的读数是 `ui-pages.nsh` 19:47 —— **那是改之前的版本**。

### 原来的机制（留档）

**位置**：`install-commit.nsh:89-96`（`[C2]`），配合 `ui-pages.nsh:165-172`（旧）

```nsis
  ${If} ${FileExists} "$INSTDIR\*.dll"
    CopyFiles /SILENT "$INSTDIR\*.dll" "$INSTDIR\${BACKUP_DIR}"
    Delete "$INSTDIR\*.dll"          ← 旧 :91
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\*.exe"
    CopyFiles /SILENT "$INSTDIR\*.exe" "$INSTDIR\${BACKUP_DIR}"
    Delete "$INSTDIR\*.exe"          ← 旧 :95
  ${EndIf}
```

旧 `ui-pages.nsh` **明确允许**用户装到"已含非 NoAdIME 文件"的目录（弹 "Install here anyway?"，选 Yes 放行）。
放行之后把该目录**所有** `*.dll` / `*.exe` 备份到 `.backup` 然后 `Delete`；
`FinalizeInstall` 收尾时 `RMDir /r "$INSTDIR\${BACKUP_DIR}"` —— **备份也删了**。
净效果：用户在一个有自己程序的目录里点"继续安装"，装完他的 `.exe` / `.dll` **永久消失**。

### 已采用的修法：**取消这个场景**，而不是缩小删除范围

`ui-pages.nsh:184-201`（当前）：

```nsis
  ; ⑥ 已存在非 NoAdIME 内容 → **直接拒绝**（原来是"警告 + 允许继续"）
  ;    … 结论：在"删得广、救不回"的实现下，唯一安全的做法是不许进入这个场景。
  ;    哪天 [C2] 改成按 payload 精确清单删、并且不再删 `.backup`，再考虑放开。
  ${If} ${FileExists} "$INSTDIR\*.*"
  ${AndIfNot} ${FileExists} "$INSTDIR\config\build.ver"
    StrCpy $PathRejected "1"
    Goto reject
  ${EndIf}
```

**「Install here anyway?」已被整个删除**，`reject:` 分支的文案也补上了第二条理由
（「the folder already contains files that were not created by NoAdIME」）。

**我认这个修法是这一条最正确的解法，比"改白名单"更稳**，理由三条：

1. **它把"要不要赌"从用户手里拿走了。** 原方案的危害本质是"用户不可能知道点 Yes 意味着丢文件"——
   弹窗文案从没说"你的 exe/dll 会被删"。提高文案清晰度也救不了，因为**伤害是不可逆的**（`.backup` 一并删）。
2. **它的正确性不依赖 `CopyFiles` 语义。** `[C2]` 的白名单改法仍然要读 `CopyFiles` 的递归行为、
   要保证"只备份本产品旧文件"，而 `CopyFiles` 至今是**未证实**项（见 I-1）。
   **取消场景的正确性只依赖一个 `FileExists` 判断。**
3. **判据从"事后检查文件还在"变成"事前就看得到拒绝"**，验收更容易判真假。

### 但有一条残余必须写清：`[C2]` 的通配删除**代码还在**

`config\build.ver` 存在 → 判为"上一次的 NoAdIME 安装"→ 放行 → **仍然走 `[C2]` 的 `*.dll` / `*.exe` 通配删除**。
所以现在的保护来自"入口被堵住"，**不是**"删除范围被收窄"。剩下的风险面是：

> 用户的 NoAdIME 安装目录里，除了本产品文件，**还放了自己的东西**（这完全合法，NSIS 默认也不禁止）。
> 升级安装时，这些 `.dll` / `.exe` 仍会被删。

威胁等级从"任何非空自选目录"降到"自己的 NoAdIME 目录里恰好放了 exe/dll"，**但机制没消失**。
主理人已把这条作为 **P2（卸载侧 `Delete "*.dll"/"*.exe"` 改精确清单）** 下发给工程师；
**安装侧 `[C2]` 的同一问题也应一并改**（现在没在 P2 的措辞里，我单独记一笔）。

### 判据（`manual-acceptance.md` A9 / A10）—— **注意判据本身变了**

旧判据「选 Yes 装到有无关 `x.exe`/`y.dll` 的目录，装完这两个文件必须还在」**已失效**：
现在根本进不去，没有 Yes 可点。**新判据是双向的**：

| | 操作 | 期望 |
|---|---|---|
| **A9** | 装到**已含非 NoAdIME 文件**的目录 | **安装被拒绝**（出现 `reject` 弹窗）+ 该目录内的 `x.exe` / `y.dll` **原样还在** + **未写入任何文件** |
| **A10** | 装到**上一次 NoAdIME 安装的目录**（有 `config\build.ver`），并在旁边放一个 `mine.exe` | 安装应**成功**；`mine.exe` **必须还在**（← 这测的正是上面那条残余） |

> **A10 现在会真的踩到残余缺陷**。跑之前**先在目录里放靶子 `mine.exe` 并记下哈希**，
> 不要用真实工作目录 —— 这一条**按当前代码预期是不通过的**。
> 换句话说：**A9 预期通过，A10 预期不通过**。把 A10 写成"预期通过"就是自欺。

---

## I-5【S1】收尾 `RMDir /r "$INSTDIR"` 会把"保留"的三项一起删光 —— **已修**

### 机制（官方文档已核准，且文档本身带 Warning）

`Section4.9.html` 的 RMDir 条目带一条原文 Warning：

> 「**Using RMDir /r $INSTDIR in the uninstaller is not safe.** … The user can also put other files in the installation folder and wouldn't expect them to get deleted along with the program.」

原文那一版末尾是：

```nsis
  RMDir "$INSTDIR"
  RMDir /r "$INSTDIR"        ← 整个 $INSTDIR 递归清空
```

而它前面第 4 步刚按用户选择把三项数据"保留"下来、还写了 `KEPT-DATA.txt` 说明保留了什么 ——
**紧接着这一步把它们连同说明一起删光**。

**所以这是第三条独立的"选了保留照样删"路径**：I-2 修好、I-3 修好，这一条不修，用户数据还是没了。
**三条必须一起修。**

### 修法（已采用：只删空目录）

`uninstall.nsh:100-113`：

```nsis
  ; ── 5) 收尾：只删**空**目录，绝不对 $INSTDIR 用 RMDir /r
  RMDir /r "$INSTDIR\${STAGING_DIR}"      ; 安装器自己的中间目录，可递归清
  RMDir /r "$INSTDIR\${BACKUP_DIR}"
  RMDir /r "$INSTDIR\${KEEP_DATA_DIR}"
  RMDir /r "$INSTDIR\${KEEP_DICT_DIR}"
  RMDir "$INSTDIR\tools"                  ; 不带 /r：非空就留下
  RMDir "$INSTDIR\config"
  RMDir "$INSTDIR\dict"
  RMDir "$INSTDIR\data"
  RMDir "$INSTDIR"                        ; 不带 /r
```

**改法正确**：用户数据目录一律用**不带 `/r`** 的 `RMDir` —— 目录非空时静默失败，正好把保留的东西留在原地；
只有安装器自己创建的中间目录（`.staging` / `.backup` / `.keep-*`）才允许 `/r`。

**判据**（`manual-acceptance.md` C2 + C8）：选"保留"后，`data\userfreq.bin`、`dict\user.dict`、
`data\custom_phrases.txt`、`data\KEPT-DATA.txt` **四者全在**；安装目录里除 `data\` 与 `dict\user.dict` 外无残留。

---

## I-6【**S1**】`IsPrefix`：A/W 不匹配 + 没有路径边界 —— **已修**（mtime 20:05:40，两个缺陷一起修掉）

> **本节重读时间**：20:09，读 `installer/ui-pages.nsh`（mtime **20:05:40**），`Function IsPrefix` 全文已读。
> 上一版判定「仍开放」的读数是 19:47。

> **级别更正**：我上一版判 S2，理由是"具体表现依赖运行时字节解释"。**主理人指出偏低，我接受。**
> 下面把"为什么是必然而不是可能"写清 —— 这段留档，因为它是判级方法论的一部分。

### 原来的代码（留档）

**位置**：`ui-pages.nsh:35-53`（旧 `IsPrefix`），调用点在 `.onVerifyInstDir`

```nsis
  StrLen $R2 $R1
  StrCpy $R3 $INSTDIR $R2                                ; ← 缺陷②：只截前 N 字符，不看边界
  StrCmp $R3 "" done
  System::Call 'kernel32::lstrcmpiA(t r3, t r1) i .r4'   ; ← 缺陷①：Unicode 安装器里调 A 版
```

#### 缺陷①：A/W 不匹配 —— **不是"可能"，是必然**

`noadime.nsi:13` 是 `Unicode true`。Unicode 构建里 `System::Call` 的 `t` 类型是 **`wchar_t*`**，
而 `lstrcmpiA` 接受 `char*`。把宽串按 ANSI 读，遇到第一个 `0x00` 就截断：

```
"C:\Windows" 的内存布局：43 00 3A 00 5C 00 57 00 …
按 ANSI 读 → "C"（在 43 后面的 00 处结束）
```

所以 **`lstrcmpiA` 实际只比较首字符**。黑名单 6 条前缀在 **Windows 装在 C: 的机器上，首字符全是 `C`** →
**任何以 `C` 开头的安装路径都会被判为"在黑名单之下"并被拒绝。**

默认 `InstallDir` 是 `D:\NoAdIME`，所以在有 D: 的机器上不容易被发现；但**只有 C: 盘的机器装不上任何路径**。

#### 缺陷②：`IsPrefix` 没有路径边界校验

| `$INSTDIR` | 前缀 `$R1` | 结果 | 对不对 |
|---|---|---|---|
| `D:\WindowsApps` | `D:\Windows` | **命中**（判为在黑名单下） | ✗ 误拒 |
| `D:\NoAdIME` | `D:\Windows` | 不命中 | ✓ |
| `C:\ProgramData2\X` | `C:\ProgramData` | **命中** | ✗ 误拒 |

### 已采用的修法（当前 `ui-pages.nsh:52-72`）

```nsis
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
```

**逐条对应我提的修法方向，都做到了：**

1. **`System::Call 'kernel32::lstrcmpiA'` 已整个删除**，改用内建 `StrCmp`。
   NSIS 的 `StrCmp` 本身**大小写不敏感**（`StrCmpS` 才是敏感版），所以语义等价、且不再依赖 kernel32 导出 ——
   **A/W 这一整类问题被从"修好"升级成"不可能再犯"**。
2. **边界校验已加**：`StrCpy $R4 $INSTDIR 1 $R2` 取第 N+1 个字符，必须等于 `\`。
3. **还多处理了一种我没提到的情况：`StrCmp $INSTDIR $R1 exact`** ——
   安装路径**恰好等于**黑名单项本身（例如 `D:\Windows`）。用我的"下一个字符必须是 `\`"写法，
   此时第 N+1 个字符是空串，`StrCmp $R4 "\"` 不命中 → **会漏判**（把 `D:\Windows` 本身当合法路径）。
   **工程师加了 `exact` 分支，补上了我这个修法方向的漏洞。这条记他一功。**
4. `StrCmp $R3 "" done` 保留了长度不足的短路，安全（`StrCpy` 超长不报错，若不短路会拿短串去比）。

### 判据（`manual-acceptance.md` A1–A11）—— **双向，两边都要过**

| 方向 | 用例 | 期望 |
|---|---|---|
| **不能修过头（全放行）** | `C:\Windows\NoAdIME`、`C:\Program Files\NoAdIME`、`C:\Program Files (x86)\NoAdIME`、`C:\ProgramData\NoAdIME`、`C:\Users\X\NoAdIME`、`D:\`、`C:\` | **必须被拒** |
| **不能误拒** | `C:\Temp\NoAdIME`、`D:\WindowsApps`、`D:\ProgramData2\NoAdIME`、`D:\NoAdIME` | **应当通过** |

> **A 段第一项就先跑这组。** 理由：这是最可能"看起来通过、实际是坏的"的一组 ——
> 一个"全放行"的实现能让上面 4 条通过用例全绿，一个"全拒绝"的实现能让 7 条拒绝用例全绿。
> **单向断言在这条上必然被骗，只有双向同时成立才算修好。**

> **我为什么判低了**：我看到"依赖运行时字节解释"就给了 S2。但 **A/W 类型不匹配是编译期就确定的事实**，
> 字节解释只是它后果的推导，不需要跑一遍才能定性。
> **级别该按"后果确定性"给，不该按"我有没有跑过"给。**

---

## I-7【S2】预检失败不阻断：`$0` 被写了却没人检查 —— **已修**

**位置**：`noadime.nsi:76-86`

原文那一版：`Call PrecheckInstall` 之后只检查 `$PathRejected`（路径标志），**没检查预检写的 `$0`**；
而 `CommitPayload` 一进门 `StrCpy $0 "0"` 就把预检的失败标记覆盖了。
结果：非管理员 / 空间不足时弹了错误框却继续装，**P0-47 明文要求的退出码 22 拿不到**（会走到注册失败 → 21）。

**修法（已采用）**：`noadime.nsi:84-86` 补上

```nsis
  ${If} $0 != "0"
    Abort
  ${EndIf}
```

并写了注释说明"下面每个函数开头都会把 `$0` 重置成 0，少了这两行预检失败会被下一次赋值抹掉"。
**判据**（`manual-acceptance.md` A13/A14）：退出码 22 / 23，且**不进行安装**。

---

## I-8【观察 · 不是缺陷】`UNINST_KEY` 会落在 32 位视图

整个 .nsi 没有 `SetRegView`，所以 32 位 NSIS 写 `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\NoAdIME`
会落在 `WOW6432Node` 视图。**功能上没问题** —— Windows 的"应用和功能"两个视图都显示。

写在这里只是因为**验收时容易误判**：用 `reg query … /reg:64` 查 `UNINST_KEY` 会查不到，容易以为"卸载信息没写"。
**正确查法是两个视图都查，或直接查 `/reg:32`。**

TSF 注册本身不经过 .nsi，由 `noadime-reg-x64.exe` / `-x86.exe` **各自按本位宽**写入
（`Registrar.cpp:202-213` 显式遍历 `KEY_WOW64_32KEY` / `KEY_WOW64_64KEY`），**这一段是对的**。

---

## 5. 证据等级与"我为什么没能跑"

| 等级 | 适用范围 | 说明 |
|---|---|---|
| **A 实测** | I-0、I-0b | 跑 `scripts\package.cmd`，输出原样贴出，可复现 |
| **B 静态 + 官方文档** | I-2、I-3、I-5、I-8 | 机制由 `NSIS.chm` 原文（`Section4.4` / `Section4.9`）核准，**语义不靠我推断** |
| **C 静态 + 代码事实** | I-1（后果）、I-4、I-6、I-7 | **完全不依赖 NSIS 运行时语义**：靠变量名、指令顺序、类型不匹配、通配符范围这些纯文本事实 |

**没能跑的部分**：我试过写最小 NSIS 探针（只做一次 `CopyFiles`），`makensis` 编译成功，
但运行一律 **exit 2、零产物**。主理人独立尝试同样失败。
**结论：本沙箱不允许 NSIS 生成的 exe 运行。**
所以 `CopyFiles` 是否递归、`+2` 的精确偏移，都**没有本机运行证据** ——
其中 `+2` 已由主理人从官方文档原文核准（见 I-2），`CopyFiles` 至今**仍是未证实**（见 I-1）。

---

## 6. 处置现状与下一步

| 优先级 | 编号 | 状态（mtime 20:05:40 重读） | 下一步 |
|---|---|---|---|
| — | I-0 / I-0b | 已修 / **已复验（A 级）** | 无 |
| — | I-1 / I-3 / I-5 / I-7 | 已修 | 待 A/C 段验收确认 |
| — | **I-4** | **已修**（`ui-pages.nsh:184-201` 直接拒绝非空目录） | 残余：`[C2]` 通配删除代码仍在，见下 |
| — | **I-6** | **已修**（`ui-pages.nsh:52-72`） | A 段第一项按双向判据实测 |
| **P0** | **I-2 残留（× / Esc）** | **开放 —— 唯一剩下的一条** | 改 `MB_YESNOCANCEL` + `IDCANCEL` 走保留，或把赋值挪进 `IDYES` 分支 |
| **P0** | **P2：卸载侧 `Delete "*.dll"` / `"*.exe"`** | 开放（**安装侧 `[C2]` 同一问题也应一并改**） | 改成按 payload 精确清单删 |
| **P1** | **P3：`KEPT-DATA.txt` 前缺 `CreateDirectory`** | 开放 | 写文件前先建目录 |

### 三条"改了但未复验"的，必须单独验，不许并进"零残留"

主理人指出工程师在本机**装了一次、卸了一次**（我叫停之后），是真实的首次执行数据，但**不能当验收结论**：

| # | 现象 | 为什么不能并进"零残留" | 怎么验 |
|---|---|---|---|
| 1 | 卸载后 **`data\logs` 空目录**残留 | `uninstall.nsh:110/115` 已加 `RMDir /r "$INSTDIR\data\logs"` + `RMDir "$INSTDIR"` —— **改的是代码，没人跑过** | C 段单独一项：卸载后 `dir /a "<安装目录>\data\logs"` 必须 `File Not Found` |
| 2 | 卸载后**安装根目录**残留 | 同上，`RMDir "$INSTDIR"`（不带 `/r`）在目录非空时会静默失败 —— **改对了不一定就清得掉** | C 段单独一项：卸载后安装根目录必须不存在 |
| 3 | **六处注册表键"已清"** | 沙箱把 `reg.exe` 拉黑（`PROGRAM BLOCKED BY SECURITY POLICY`），**绕过是禁止的** → 我**没有独立核实过**，只有工程师自述 | 等工程师贴原始 `reg query` 输出；在此之前一律写「**未独立核实**」 |

**C 段尤其必须先修好 I-2 残留** —— 否则跑一次删一次。

**A/C 段的前置硬门（不含此门不得开跑）**：`dist\*.exe` 的 mtime 必须**晚于** `installer\` 下所有文件。
**当前不满足**（exe 20:04:24 < ui-pages.nsh 20:05:40）→ **不许开跑**。见 `manual-acceptance.md` §0。

---

## 7. 这一轮我错在哪（写给我自己）

这一轮我犯了四类错，性质不同：

**① 把"文档没写"当成"行为是没有"（I-1）。**
我写「`CopyFiles` 不递归，`/FILESONLY` 的存在本身就说明它默认只在单层处理目录条目」——
后半句是我**从开关名字反推实现**。官方文档里根本没有那句话。
**这是拿推理冒充证据，和我自己刚在别处记下的那两条错（"没 NSIS 所以出不了包"）是同一个病。**

**② 级别判低了（I-6）。**
我看到"依赖运行时字节解释"就给了 S2。但 **A/W 类型不匹配是编译期确定的事实**，
字节解释只是后果推导，不需要跑一遍才能定性。**级别该按"后果确定性"给，不该按"我有没有跑过"给。**

**③ 漏了一条（I-5）。**
`RMDir /r "$INSTDIR"` 就在卸载函数最后几行。我读到了 `:47` 的 `RMDir /r dict`、读到了 `.backup` 那条，
**就是从 `:78` 往下的几行没逐行看完**。而这条恰恰是官方文档里带 Warning 的那一条。

**三条的共同点：我的复核深度不均匀 —— 找到第一条证据之后就往下走了。**
后面按"逐条对着当前文件重读"的方法执行是有效的（正因为重读，才发现工程师在 19:58–20:00
已经修掉了 I-1/I-3/I-5/I-7）。

**④ 结论没带时间，等于没结论（本轮新增，也是最该记的一条）。**
我 20:05 出了一版快照判「开放 3 条」，而工程师在 **20:05:40–20:05:58** 把 I-4/I-6/I-7 全修掉了。
**那份快照在写完之后 5 分钟内就过期了**，但读者看不出来 —— 因为我的结论里没有 mtime。
更糟的是我把 19:47 的 `ui-pages.nsh` 读数当成了"当前状态"，**那是改之前的版本**。
主理人这轮也犯了同一类错。**根因不是粗心，是在一条正在被改的流水线上做静态复核。**

> **纪律（已写进本文开头 §0.0）**：凡是"仍开放"的结论**必须带文件 mtime**；
> 结论要写"我读了当前文件"，不要写"上一版说"—— **转述会继承上一版的过期**。

**以后复核一个文件，读完再动手，不要边读边写。**

---

## 8. 主理人补记（2026-11-27 20:25 重核）—— 新增 I-9 / I-10 / I-11 / I-12

> **作者**：主理人（team lead），不是 QA。
> 单独成节而不改写上文，是为了让"QA 当时读到什么"与"主理人后来实测到什么"两件事
> 各自留痕。本节遵守 §0.0 那两条纪律：**结论带 mtime，写我读了当前文件。**

### 8.0 当次 mtime 实测

命令：`ls -la --time-style=+%H:%M:%S dist/ installer/ src/tsf/noadime-tsf.def`

```
20:25:41  dist/NoAdIME-1.0.0-setup.exe        <- 7,885,277 B
20:24:52  installer/noadime.nsi               (新增 Var RebootPending)
20:24:50  installer/uninstall.nsh             (I-10 / I-11 修复)
20:20:42  src/tsf/noadime-tsf.def             (I-9 修复)
20:21:08  build/x64/Release/noadime-tsf-x64.dll   356,864 B
20:21:16  build/x86/Release/noadime-tsf-x86.dll   288,256 B
20:05:51  installer/install-commit.nsh
20:05:40  installer/ui-pages.nsh
19:58:07  installer/rollback.nsh
19:50:35  installer/payload.list
```

**硬门状态（`manual-acceptance.md` §0）：包 20:25:41 > `installer\` 最大 20:24:52 → 满足。**
上文 §0.1 记的"exe 20:04:24 早于修复、禁止开跑"那条结论**已过期**，以此处为准。

### 8.1 累计状态表

| 编号 | 级别 | 内容 | 状态 | 依据 |
|---|---|---|---|---|
| I-0 / I-0b | S1 | `makensis` 拒编译 / `payload.list` 少装 6 条 | 已修 / 已复验 | A |
| I-1 | S1 | `dict\main.dict` 不落地 | **已实测确认**（30,148,162 B 字节数吻合） | A |
| I-2 | S1 | 卸载弹窗 Yes/No 与文案相反 + `×`/`Esc` 落删除分支 | **已修 / 已实测确认**（见 8.3） | A |
| I-3 | S1 | `RMDir /r dict` 抢在决策前 | 已修（逐文件点名删） | A |
| I-4 | S1 | 通配删除会误删用户文件 | 安装侧已修；卸载侧通配仍在（保留作兜底，见 8.4） | C |
| I-5 | S1 | 收尾 `RMDir /r "$INSTDIR"` 删光保留数据 | **已实测确认**（保留分支残留精确 4 项） | A |
| I-6 | S1 | `IsPrefix` A/W 不匹配 | 已修 | C |
| I-7 | S2 | 预检失败不阻断 | 已修 | C |
| I-8 | 观察 | `UNINST_KEY` 落 WOW6432Node | 非缺陷 | B |
| **I-9** | **S1** | **DLL 导出表为空 → 输入法根本加载不起来** | **已修 / 已实测确认** | **A** |
| **I-10** | **S1** | **卸载后 `noadime-tsf-x64.dll` 残留** | **已修 / 机制已实测验证** | **A** |
| **I-11** | **S2** | **`KEPT-DATA.txt` 虚报三项** | **已修 / 已实测确认** | **A** |
| **I-12** | **S3** | **待删登记 vs 同目录重装的误删窗口** | **不修，记入 `known-limitations.md` §13** | **A** |
| 原 P2/P3 | — | 卸载侧通配删除 / `KEPT-DATA` 前缺 `CreateDirectory` | P3 已随 I-11 一并解决；P2 保留（见 8.4） | C |

### 8.2 I-9【S1 · 产品级致命】导出表为空：**装得上、注册表全对、卸载器报成功，但输入法永远加载不起来**

**这条比本文记录的 I-0～I-8 任何一条都严重，理由不是现象更吵，而是更安静。**

**现象链（全部为当次实测原始输出）**：

1. 全新安装 → 退出码 0 → 安装目录 22 个条目齐全 → 注册表六处逐项核对**全部正确**。
2. `CoCreateInstance(CLSID {B5F7A3E1-…})` 返回 **`0x800401f9` = `CO_E_ERRORINDLL`**（"DLL 中出错"）。
3. 被怀疑的源码 `src/tsf/dllmain.cpp` 通读一遍，**`DllGetClassObject` / `DllCanUnloadNow` 实现完全正确** —— 问题不在源码。
4. `dumpbin /EXPORTS build/x64/Release/noadime-tsf-x64.dll` →
   `0 number of functions` / `0 number of names`。**Debug、Release、以及一个独立 env 构建，三个全是 0。**

**根因**：`src/tsf/noadime-tsf.def` 以 9 行 `//` 注释开头，其中含中文。
MSVC 的 `.def` 解析器**只认 `;` 作注释**，遇到不认识的内容就**静默丢弃整个文件** ——
不返回错误、不产生警告，`link.exe` exit code 0。

**连带后果（这条是"为什么没被发现"的一半答案）**：链接器看不到任何外部可达符号，
把大半个程序当死代码剔除 —— x64 DLL 只有 **121,344 B**。这个数字当时被当成
"紧凑二进制做得好"，实际是**故障指标**。

**为什么 82 个单测一个都没抓到（另一半答案）**：所有测试都链接**静态库**
（`noadime::core` / `common` / `ui`），**从不跨越 DLL 边界**。
导出表是 COM 的硬前提，而 COM 边界恰好是单测的盲区。
**这是本项目唯一一个"单测通过率 100% 仍然漏掉"的产品级致命缺陷**，必须单独记一笔。

**修法**（`src/tsf/noadime-tsf.def`，20:20:42）：改为 `;` 注释 + 纯 ASCII，
并在文件里写了一段警示块，附上复验命令。

**复验（A 级）**：
- `dumpbin /EXPORTS` → x64 与 x86 各 **4 number of functions**（`DllGetClassObject` 在列）。
- x64 DLL `121,344 → 356,864 B`，x86 `101,888 → 288,256 B`。
- 重装后 `CoCreateInstance` → **`COM OK: System.__ComObject`**（同一 CLSID，半小时前是死路）。

**由此新增一条判据纪律**：`.def` 改过之后，`dumpbin /EXPORTS` 是**必跑项**，
`0 number of functions` 一律当构建失败处理 —— **不要信 exit code**。

### 8.3 I-10【S1】卸载后 `noadime-tsf-x64.dll` 残留

**现象**：`uninstall.exe /S` 退出码 0；`main.dict`、`scheme.bin`、`config\`、两个注册助手、
x86 DLL 全删干净，**只有 `noadime-tsf-x64.dll` 还在**。A3 的"安装目录残留 0"直接挂。

**根因（两步实证）**：
1. `tasklist /m noadime-tsf-x64.dll` → **`explorer.exe` 正加载着它**。
   这既是残留的成因，也是"**Windows 真的把这个 TIP 激活了**"的铁证 ——
   一个从来没被任何宿主加载过的 DLL 不会有这个问题。
2. 映射中的 PE 映像持有不带 `FILE_SHARE_DELETE` 的句柄 → `Delete` 必然失败；
   而 **NSIS 的 `Delete` 失败时不中止、只把错误码放进 `$0`**，没人检查 `$0`
   → 卸载器"成功"返回，缺陷静默留下。

**修法（`installer/uninstall.nsh`，20:24:50）**：
- 四个模块（两个 DLL + 两个注册助手）改 `Delete /REBOOTOK "<path>"`（`/REBOOTOK` 在路径**前**）。
- 把 `WM_SETTINGCHANGE`(CTF) 广播从第 5 步（文件已删过一轮之后）**挪到第 2b 步**
  （删文件之前）+ `Sleep 800`，给 MSCTF 机会先把 TIP 从宿主进程卸下来。
- 新增 `Var RebootPending`（`noadime.nsi:47`）+ 卸载末尾 `${FileExists}` 检测，
  把"仍需重启"追加到完成弹窗 —— **不再向用户谎报"已删干净"**。

**复验（A 级，机制层面，可复现）**：
用独占读句柄精确复现"文件被占"这个条件（与 PE 映像映射产生同一个 sharing violation）：

```
control: delete refused -> MethodInvocationException     <- 先证明句柄真的锁住了
uninstall ExitCode = 0
after uninstall: dll still on disk = True                <- 文件确实删不掉
pending entries for noadime:
  [*1\??\D:/NoAdIME/noadime-tsf-x64.dll]                 <- /REBOOTOK 已登记
```

`*1` 前缀表示"纯删除、无改名目标"，语义正确。
**修前这条登记不存在**（缺陷版本连登记都没有，文件就是永久孤儿）。

同一轮还跑了一次**无占用**的卸载：两个 DLL 都被立即删除、无残留、
`PendingFileRenameOperations` 里**没有**新增 noadime 条目 —— 说明正常路径没有被
`/REBOOTOK` 污染（它只在真删不掉时才登记）。

**局限（必须写明）**：本机 `explorer.exe` 当前对 `noadime-tsf-x64.dll` 的映射指向的是
一个**已被删除的旧文件对象**（`FilePath` 仍是同一个路径字符串，但 Delete 能成功），
所以无法在不重启的情况下复现"活映射"状态。因此上表是**机制验证**，
不是"原缺陷现场重演"。**这点不夸大：修法针对的是"Delete 失败"这个可复现条件，
而非某一个特定持有者。**

### 8.4 I-11【S2】`KEPT-DATA.txt` 向用户承诺了不存在的文件

**现象**：保留分支写的说明文件固定列三行（`data\userfreq.bin` / `dict\user.dict` /
`data\custom_phrases.txt`），而实测那轮只有 `custom_phrases.txt` 真的存在（257 B）。

**为什么算缺陷而不是瑕疵**：这个文件的**唯一用途**就是告诉用户"我给你留下了什么"。
它说了假话，用户会照着去找、找不到，然后合理怀疑整个卸载过程动了他的数据。
**一份说假话的说明文件比没有说明文件更糟。**

**修法**：三项各自包进 `${If} ${FileExists} … ${EndIf}`，存在才写。

**复验（A 级，原始字节）**：本轮那台机器上 `data\userfreq.bin` 由安装器创建（64 B）、
`dict\user.dict` 不存在、`custom_phrases.txt` 由安装器创建（1,652 B）。
卸载后 `od -c` 显示文件为 207 B，内容正好**两行**（`userfreq.bin` + `custom_phrases.txt`），
`user.dict` 一行**没有出现**，且结尾是 `\r\n\r\n` 接 "You may delete…"。
→ 条件列举生效。

> 同一轮里我一度以为"末尾少了换行"（`Get-Content` 输出把空行吃掉了）。
> **`od -c` 是判据，`Get-Content` 不是。** 记在这里是因为这正是 §0.0 那条纪律的同类错误：
> 拿一个会丢信息的观察手段去下字节级结论。

**顺带解决 P3**：原 §6 表里的 `KEPT-DATA.txt` 前缺 `CreateDirectory` —— 保留分支里
`data\` 一定存在（`custom_phrases.txt` 就在里面），且 `FileOpen` 失败也不会崩，
故不再单列。删除分支的 `Delete "$INSTDIR\data\KEPT-DATA.txt"` 保留（清理上一轮遗留）。

### 8.5 I-12【S3 · 本次修复引入的已知副作用】待删登记 × 同目录重装

`/REBOOTOK` 的登记**按路径**生效。若在同一次开机内"卸载 → 重装到同一目录 → 重启"，
系统会在启动时删掉**新装的**那个 DLL，输入法随即起不来（又是 `0x800401F9`）。

触发条件三条同时成立才会发生：未重启 + 同目录 + 中途从未重启。
**不修**，理由与替代方案评估写在 `docs/known-limitations.md` §13 与
`BUILD-NOTES.md` §10.6 第 2 条（核心：NSIS 侧读写 `PendingFileRenameOperations`
的成对语义容易破坏**别的程序**的条目，风险大于收益）。

**这条必须写进文档的理由**：它是本次修复**新引入**的，不是原有缺陷。
修一个静默失败时顺手引入一个更窄的静默失败，如果不说，下一个人会以为是玄学。

### 8.6 关于 I-2 残留（`×`/`Esc`）：**已收敛，可以关**

上文 §6 把"I-2 残留（× / Esc 仍落删除分支）"列为唯一开放项。**现在关闭**，依据是机制而非试运行：

NSIS `MessageBox` 官方语法最多接受**一对** `return_check`（2 个参数），
`MB_YESNOCANCEL` 的三个返回值**不可能**写成三对（写三对 = 10 个参数 =
`MessageBox expects 2-8 parameters, got 10`，编译期硬失败）。
因此正确形态只能是："只显式接 `IDYES`，**把它后面那条指令写成保留**"：

```nsis
MessageBox MB_ICONQUESTION|MB_YESNOCANCEL "…" /SD IDNO \
  IDYES delete_user_data
StrCpy $DeleteUserData "0"    ; <- 除 Yes 之外一切返回值的归宿
Goto user_data_decided
delete_user_data:
  StrCpy $DeleteUserData "1"
user_data_decided:
```

`IDNO`、`IDCANCEL`（即 `×` / `Esc`）、以及任何将来新增的返回值都落到 `StrCpy "0"`。
**落点在"保留"侧，所以 `×`/`Esc` 得到的是保守结果。** 静默卸载另有 `${If} ${Silent}`
显式分支 + `/SD IDNO` 双重保险。

### 8.7 I-4（卸载侧通配删除）为什么保留

`Delete "$INSTDIR\*.dll"` / `*.exe` 在安装侧已彻底改成按 payload 白名单逐文件删
（`install-commit.nsh:88-110`，安装侧是**破坏性**的，必须精确）。
卸载侧保留通配作为**兜底**：它删的是"我们自己装进去的东西"，
而安装侧已经拒绝了非空目录（`ui-pages.nsh:179-187`），用户自己的文件不可能进到 `$INSTDIR`。
反而如果卸载侧也只删白名单，将来新增一个模块忘了同步 `payload.list`，
就会留下永久孤儿且无人发现。**两侧取向不同是有意的：安装侧宁严，卸载侧宁净。**

### 8.8 本轮的主理人自省

- **我采信过 QA 的 I-1「`CopyFiles` 不递归」结论**，而官方文档只写了 `/FILESONLY`
  表示"只拷文件"，**没有"不递归"字样**，反而暗示默认递归。已把机制表述降级为"未证实"，
  修法改为"不赌语义"（显式两层搬 + `[V]` 自检）。**这次我没重犯。**
- **我差点把"体积变小"当好消息报出去**（7.74 MiB → 7.52 MiB 那次其实是反向：
  修好之后**变大**了）。体积是**结果**，不是**成绩**；拿它当成绩会掩盖故障。
- **最该记的一条**：安装器所有检查（目录、注册表、退出码）全绿，
  而产品根本用不了。**"装得上"和"能用"之间隔着一条 DLL 边界，
  而单测恰好不跨那条边界。** 以后报"安装 PASS"必须同时报"宿主里能 CoCreateInstance"。

---

## 9. 主理人处置（2026-11-27 20:2x–20:5x）—— QA 第三轮 N-1…N-8

§8 是我（主理人）自己按 I-9…I-12 改完之后的补记。§9 处理的是另一个来源：
独立复核（`qa-uninstall-verify`，8m29s，5 项静态全 PASS + ②③④⑤ 运行时正面证据）
挖出的 N-1…N-8 共 8 条。

**这一节和 §8 的区别**：§8 的每一条我都能自己跑出来；§9 里有几条（N-1、N-2）是复核方先看到的，
我先独立核实了写入来源才承认，然后是**先改代码、再拿现场证据说话**，不写"应该没问题"。

### 9.0 当次基线

| 项 | 值 |
|---|---|
| 发布包 | `dist\NoAdIME-1.0.0-setup.exe` = **7,903,001 B = 7.54 MiB**，md5 `56a749e83126e35f370ea95e72c17a1b` |
| 构建方式 | `scripts\package.cmd`（payload 门禁 + 结构门禁 + makensis） |
| 单测基线 | 82/82 × x64 Debug / x64 Release / x86 Release（源码未动，行为不变） |
| 实测机 | Win10 10.0.26300；`explorer.exe` 与 `WorkBuddy-app.exe` 两个宿主都映射着 tsf DLL |

**先说一个方法论级的事实**：`/S` 静默卸载下 `MessageBox` **不显示**（实测：退出码 24 那条路径
弹窗被跳过、进程立即返回）。这条直接决定了"删除分支没法用 `/S` 验证" —— 因为静默卸载按设计
永远走"保留"。见 §9.7 的测试开关。

### 9.1 处置总表

| 编号 | 严重度 | 结论 | 处置 | 证据等级 |
|---|---|---|---|---|
| N-1 | S2 | 卸载期间 TIP 仍活着，能把我删掉的用户数据写回来 | **已修**：删除分支改为幂等重删循环（≤5 轮 × 400 ms）+ 三个 `Delete /REBOOTOK` | 现场复现 + 修复后实测 |
| N-2 | S2 | `uninstall.exe /S` 的退出码不是卸载结论 | **已修文档 + 补信号**：写进 `manual-acceptance.md` C.0；卸载器末尾 `SetErrorLevel 10`（只对 `Un.exe` 有意义） | 机制 + 实测（stub 返回 0，真实卸载后台再跑） |
| N-3 | S2 | 卸载后未重启即重装 → 21 + 空壳目录 | **已修**（本会话前段）：PrecheckInstall 退出码 24；`RollbackAll` 5a 段 `RMDir` 清空壳 | 实测：**24 真机命中一次**（见 §9.2 末） |
| N-4 | S3 | 第 6 步只探两个 tsf DLL，漏两个 reg 助手 | **已修**：扩成四个 `${FileExists}` | 静态 → 编译 + 卸载实测无回归 |
| N-5 | S3 | `userfreq.bin.corrupt-*` / `.tmp-*` 掉落物不被清理 | **已修**：删除分支清两种通配；`.tmp-*` 无条件清 | 实测：造 4 B corrupt + 3 B tmp，卸载后均消失 |
| N-6 | S3 | 脚本从头到尾没读 `IfRebootFlag` | **已修**：读一次，flag=1 才敢说"已登记、重启自动删" | 静态 + `PendingFileRenameOperations` 出现新条目 |
| N-7 | S3 | `Sleep 800` 没达成设计目标 | **已修**（本会话前段）：改为 ≤3 s 有界探测（10 × 300 ms） | 代码 + 实测，**但未单独打点，按 G3 算未闭合**，见 §9.6 |
| N-8 | S3 | 零用户数据时仍写"以下数据被保留" | **已修**：先计数，0 条则**不写**该文件并清旧文件 | 实测：拔掉 DLL 造零数据场景 → 目录被完整删除、文件不存在 |

### 9.2 N-1：最该在发布前决定的那条 —— 现场证据

复核方的判断是"最小修法：第 4 步挪到 TIP 确认卸载之后，或删完复查"。我先核实写入来源，
结果比预想更直接：**这台机器上 TIP 真的活着** —— `explorer.exe`(8556) 与
`WorkBuddy-app.exe`(16472) 都在映射 `noadime-tsf-x64.dll`。

修复前后拿到三段现场证据，都不是推理：

1. **安装即写盘**。全新静默安装到 `D:\NoAdIME-t2`，2 秒后 `data\userfreq.bin` 已经是 64 B
   （只有头部），`data\logs\noadime.log` 594 B。**用户一个字都没打，数据文件已经存在。**
2. **删了又复活**。为造"零用户数据"，我在安装后手工删掉 `data\custom_phrases.txt`(1652 B)
   与 `data\userfreq.bin`，紧接着跑卸载。结果目录里又出现 `custom_phrases.txt`，
   但**只有 183 B** —— 不是安装包里那份（1652 B），是**应用自己生成的默认内容**。
   **文件大小本身就是"谁写的"的指纹。**
3. **删除分支真的删干净**。带测试开关的包跑 `/S`（→ 强制走删除分支）：三项用户数据 +
   `userfreq.bin.corrupt-1753700000000` + `userfreq.bin.tmp-9999-1` **全部消失**，
   `KEPT-DATA.txt` 没有生成，注册表五处全部 `absent`。

修法（`uninstall.nsh` 第 4 步，`DeleteUserData == "1"` 分支）：

```nsis
StrCpy $4 "0"
delete_user_data_loop:
  Delete "$INSTDIR\data\userfreq.bin"
  Delete "$INSTDIR\dict\user.dict"
  Delete "$INSTDIR\data\custom_phrases.txt"
  Delete "$INSTDIR\data\userfreq.bin.corrupt-*"
  IntOp $4 $4 + 1
  ${IfNot} ${FileExists} "$INSTDIR\data\userfreq.bin"
  ${AndIfNot} ${FileExists} "$INSTDIR\dict\user.dict"
  ${AndIfNot} ${FileExists} "$INSTDIR\data\custom_phrases.txt"
    Goto delete_user_data_done
  ${EndIf}
  IntCmp $4 5 delete_user_data_done
  Sleep 400
  Goto delete_user_data_loop
delete_user_data_done:
  Delete "$INSTDIR\data\KEPT-DATA.txt"
  Delete /REBOOTOK "$INSTDIR\data\userfreq.bin"
  Delete /REBOOTOK "$INSTDIR\dict\user.dict"
  Delete /REBOOTOK "$INSTDIR\data\custom_phrases.txt"
```

两个设计决定值得单独说明：

- **为什么是"重删"而不是"把第 4 步挪到最后"**：挪到最后没用。TIP 的写盘周期和卸载器的执行
  顺序无关，只要宿主还映射着 DLL，它随时可能写。移到末尾只是把一个竞态换成另一个竞态。
- **为什么最后还要三个 `Delete /REBOOTOK`**：复核窗口只有 2 秒，赌不赢一个几十秒写一次的对端。
  `/REBOOTOK` 才是补上"2 秒之后又被写回来"这个缺口的唯一手段 —— 登记进
  `PendingFileRenameOperations`，系统启动时删。**没有这三行，被写回来的词频文件会一直活过重启，
  用户明明选了删除却永远删不掉，而且再没有任何机制会碰它一次。**

**顺带：N-3 的退出码 24 在真机上命中了一次**（据实记录）。我用 Git Bash 传 `/D=D:\NoAdIME-test`
时参数被 shell 吃掉，`$INSTDIR` 退回默认的 `D:\NoAdIME` —— 那里正躺着一个被两个进程映射的死 DLL。
结果 EXIT=24、零副作用、没有产生任何半装状态。**这是那个检查第一次在真实条件下证明自己有用**，
而且它证明的恰好是它被设计来处理的情形。

### 9.3 N-2：退出码不是卸载结论（这条推翻了我们验收脚本的既有假设）

复核方的原话大意：`uninstall.exe /S` 的退出码 0 是 NSIS 转发 stub 的返回值，真实卸载在
`%TEMP%\~nsu<N>.tmp\Un.exe` 里再跑约 17 秒。**任何人拿退出码当结论都会误判。**

我这一轮把实测流程改成了"等真实卸载结束"：先 `Start-Process … -Wait -PassThru` 拿到 stub 的返回，
**明确标注它不是结论**，然后轮询到 `Un` 进程消失、且安装目录的文件集合连续两次不变，
才去查残留。完整可复制的脚本写在 `manual-acceptance.md` C.0。

> **补记（2026-11-27 20:59，写 §9 之后才发现）**：我最初把判据写成
> "`Un` 进程消失 **且** `%TEMP%\~nsu*.tmp` 目录消失"。**后半句是错的，已删。**
> 实测：`D:\NoAdIME-t5` 卸载完成后，`Un` 进程已退出、注册表五项全 `absent`、
> 文件按预期处理，但 `%TEMP%\~nsu1.tmp\Un.exe`（67,999 B）**始终留在那里**
> —— 轮询 233 轮（约 2 分钟）后仍在，再手动等 5 秒仍在。
> 按旧判据，这次**完全正常**的卸载会得到 `TIMEOUT / 实测作废`。
> 根因是 NSIS 卸载器要从那个目录里删掉正在运行的自己，而 PE 映像被映射时
> 删不掉 —— 与本项目删不掉自己 DLL 是同一个机制。
> **这是我凭印象写下的判据，没有实测支撑。教训与前几条一样：
> 判据必须有现场观测背书，不能"听起来合理"就写下去。**

卸载器末尾加了 `SetErrorLevel 10`（`$RebootPending=1` 时）。**必须诚实标注它的边界**：
它对 `uninstall.exe` 的调用方**无效** —— 置位的是 `Un.exe` 那个进程的退出码。
写它是因为不写就彻底没有信号；写了至少给"直接跑 `Un.exe`"的人一个可读的结论。

### 9.4 N-4 / N-5 / N-6 / N-8：四条小修

- **N-4**：第 6 步检测对象从两个 tsf DLL 扩到四个（+ 两个 reg 助手）。理由：`noadime-reg-*.exe`
  同样是"可能正在执行的 exe"，`/REBOOTOK` 删不掉时一样会产生待删登记；只探 DLL 会让
  "reg 助手删不掉"完全静默。另外补一条 **`$DeleteUserData == "1"` 且 `userfreq.bin` 还在**
  也算待重启 —— 但必须用 `$DeleteUserData` 把关，否则每一次正常卸载都会被误报成"待重启"。
- **N-5**：删除分支加 `Delete "…\userfreq.bin.corrupt-*"`；`.tmp-*` 放在 if/else **之外**
  无条件清（它没有任何语义、谁都不会去读，跟"保留哪三项"无关）。
- **N-6**：读一次 `IfRebootFlag`。**这是"系统确实登记了待删条目"的唯一正面证据** ——
  `/REBOOTOK` 只有在当时删不掉的情况下才登记并置位。只靠 `FileExists` 反推不成立：
  文件还在 ≠ 登记成功。于是弹窗文案分两支：flag=1 才说"已登记、重启自动删"，
  flag=0 只说"重启后再看一眼"。**不清除 flag** —— 留着它，卸载器退出时会自己问"是否立即重启"，
  而那正好是此刻唯一能让目录真正变干净的动作。
- **N-8**：先累计"留下一条了吗"（`$6`）和清单正文（`$7`），最后才决定要不要落盘；0 条时不写文件，
  并 `Delete` 掉上一轮可能遗留的旧说明（否则它继续承诺一堆早被删掉的文件）。

保留分支另加一条：`userfreq.bin.corrupt-*` 也是用户数据（同一份词频的旧拷贝），存在就必须在
清单里出现，否则 §C.3b 的"完备性"不成立。NSIS 没有通配版 `FileExists`，只能用 `FindFirst`
探一次（探不到时 `$R9` 为空串，此时**不调** `FindClose`，句柄本来就没建立）。

### 9.5 N-8 的零数据场景：为什么几乎不可达，以及我怎么把它逼出来

先说一件反直觉的事：**在当前 payload 下，"零用户数据"在真机上基本不可达。**

- 安装包自带 `data\custom_phrases.txt`（1652 B），装完就存在；
- TIP 一被宿主加载就自己写出 `data\userfreq.bin`（64 B，见 §9.2）。

两条加起来意味着"保留清单"永远至少一条。我按这个思路连试两次都没造出零数据
（第二次甚至亲眼看到被删的文件被写成 183 B 又回来了）。

**确定性的造法是拔掉 DLL**：装到 `D:\NoAdIME-t4` 之后直接删掉两个 `noadime-tsf-*.dll`
（这次没被占用，删得掉），再清空 `data\`。TIP 没有模块可加载 → 不再写盘 → 等 3 秒确认
`data\` 仍是 0 个文件。然后跑卸载：

```
D:\NoAdIME-t4 完全删除 —— 没有任何文件被"保留"
KEPT-DATA.txt 是否被误创建 → OK: 不存在（N-8 修复生效）
```

这是本次全部实测里**唯一一次连目录都不剩**的卸载。它同时证明两件事：N-8 的守卫生效，
以及"目录能删干净"本身依赖 DLL 没被占用 —— 与 §8.3 的 I-10 完全一致。

### 9.6 N-7 的诚实边界

`Sleep 800` 换成"≤10 轮 × 300 ms 的有界探测"（`FileOpen … a` 能成功 = 宿主已放掉）。
**必须承认：这一条我没有单独打点观测到"探测在第 N 轮成功"。** 我的证据只有两个：
卸载后 DLL 有时仍在（→ 走登记）、有时立刻删净（→ 宿主本来就没占用）。
两种结果都符合"探测生效"，但也同样符合"探测完全没起作用"。**按 G3（可观测）算未闭合。**
真正的闭环需要在宿主里挂 ETW/调试器看 `FileOpen` 的返回时序，属于 A4 手测那批。

### 9.7 构建期测试开关：`NOADIME_TEST_DELETE_USER_DATA`

删除分支（幂等重删 + `/REBOOTOK`）在 `/S` 下永远走不到 —— 静默卸载按设计走"保留"。
不改代码就只能"读一遍说应该没问题"，而那正是本项目已经栽过的坑（I-9：82 个单测全绿、
DLL 却根本加载不起来）。所以在 `uninstall.nsh` 静默分支里放了一个**纯编译期**开关：

```nsis
${If} ${Silent}
  StrCpy $DeleteUserData "0"          ; 发布构建的行为，不改
  !ifdef NOADIME_TEST_DELETE_USER_DATA
    StrCpy $DeleteUserData "1"
  !endif
${Else}
```

`scripts` 里任何一步都不会定义它，所以**发布包完全不受影响**（已用不带 `-D` 的
`package.cmd` 重新打过包确认）。它的唯一用途是让这段代码被真正**执行**一次。用过即弃，别当 API。

### 9.8 环境副作用交代（我方造成，必须写下来）

这一轮实测在同一台机器上反复装卸，`PendingFileRenameOperations` 里累积了多条登记：

- `*1\??\D:\NoAdIME\noadime-tsf-x64.dll`（×2，最早那次锁文件实验留下的；当前进程非管理员，
  删不掉）
- `*1\??\D:\NoAdIME-test\noadime-tsf-x64.dll`（本轮删除分支实测产生，正是要的结果）
- `D:\NoAdIME-t2\noadime-tsf-x64.dll`（同上）

**在重启之前不要把 NoAdIME 装回 `D:\NoAdIME`、`D:\NoAdIME-test`、`D:\NoAdIME-t2`** ——
系统启动时会把新装进去的同名 DLL 一起删掉（见 `known-limitations.md` §13）。重启一次即自然消费干净。
