# 发布记录 — NoAdIME 1.0.0

本文件记录**每一次成功构建的实物指纹**。它是唯一权威数字来源。
`BUILD-NOTES.md` 里只写量级（约 7.5 MiB），因为那个文件本身被打进安装包，
写死精确值会自我失效（见 `BUILD-NOTES.md` §10.1）。

---

## R-1 · 2026-11-27 20:56:41（当前定稿）

| 项 | 值 |
| --- | --- |
| 产物 | `dist\NoAdIME-1.0.0-setup.exe` |
| 字节数 | **7,902,936 B** |
| 显示大小 | **7.54 MiB** |
| MD5 | `d45cd16419f23d746985d182c438aee1` |
| 构建时间 | 2026-11-27 20:56:41 +08:00 |
| 未压缩 payload | **31,735,406 B = 30.26 MiB**（15 个文件） |
| 压缩比 | **24.90%** |
| 测试开关 | **未启用**（`scripts\package.cmd:144` 为 `"%MAKENSIS%" /V2 "noadime.nsi"`，无 `-D`） |
| 代码签名 | **未签名**（`sign.cmd` 无证书配置 → SmartScreen 会警告，属预期，见 `known-limitations.md`） |

### 这一版包含什么

| 内容 | 说明 |
| --- | --- |
| I-9 修复 | `.def` 注释符 `//` → `;`，DLL 导出表恢复（各 4 个导出）。**这是"输入法根本加载不起来"的致命缺陷** |
| I-10 修复 | 卸载侧四个模块 `Delete /REBOOTOK` + 广播前移 + `$RebootPending` 检测 |
| I-11 修复 | `KEPT-DATA.txt` 逐项 `${FileExists}`，不再写死三行 |
| N-1 修复 | 删除分支改幂等重删循环（≤5 轮 × 400 ms）+ 三个 `Delete /REBOOTOK` |
| N-2 记录 | `uninstall.exe /S` 退出码 ≠ 卸载结论（转发 stub 立刻返回 0） |
| N-4 修复 | 第 6 步残留探测从 2 个模块扩到 4 个（含两个 reg 助手） |
| N-5 修复 | `userfreq.bin.corrupt-*` 随删除分支清、`.tmp-*` 无条件清 |
| N-6 修复 | 读 `IfRebootFlag` 区分"已登记，重启自动删"与"重启后再看" |
| N-8 修复 | 零用户数据时不生成空的 `KEPT-DATA.txt`，并清掉旧文件 |
| N-7 未闭合 | `Sleep 800` → 有界探测（≤10 × 300 ms），但**未单独打点观测到第 N 轮成功**，按 G3 仍算未闭合 |

### 验证状态（截至本记录）

> 下表中前三项 E2E（删除/保留/零数据）是在 **20:46 的包**上跑的（源码相同、仅文档不同）；
> 定稿包本身的端到端复验见下面的 **R-1-verify**。

| 项 | 状态 | 证据 |
| --- | --- | --- |
| 单测 x64 Debug | **82/82 PASS** | 本机实跑 `build/x64/Debug/noadime-tests-x64.exe` |
| 单测 x64 Release | **82/82 PASS** | `build/x64/Release/noadime-tests-x64.exe` |
| 单测 x86 Release | **82/82 PASS** | `build/x86/Release/noadime-tests-x86.exe` |
| DLL 导出表 | 各 4 个，`DllGetClassObject` 在列 | `dumpbin /EXPORTS` |
| COM 实例化 | 通过 | `COM OK: System.__ComObject` |
| 删除分支 E2E | 通过 | `D:\NoAdIME-test`，三项 + corrupt + tmp 全消失 |
| 保留分支 E2E | 通过 | `D:\NoAdIME-t2`，`KEPT-DATA.txt` 325 B 四行，`od -c` 逐字节核对 |
| 零数据 E2E | 通过 | `D:\NoAdIME-t4`，目录被完整删除，无 `KEPT-DATA.txt` |
| A4 第三方同方案手测 | **通过（2026-11-27）** | `docs/evidence/A4-compare.txt`：三组编码（`m;tm`/`xioj`/`jisrji`）在微软拼音·搜狗双拼下的首候选均为期望词，与本项目解码一致。用户本机手工执行、无自动化介入、**未附截屏** |
| N-05 / N-06 / N-07 端到端 | **未验（仍为验收缺口）** | 需真实宿主 + ETW/WPA；目前只有下界分量 |
| 代码签名 | 未做 | 无证书 |

> **一句话**：功能缺陷（I-9…I-11、N-1…N-8）已全部处置，其中 N-7 诚实标注未闭合。
> **A4 手测已于 2026-11-27 通过**，该项阻断解除。
>
> **仍未闭合的是 `REQUIREMENTS.md` §6.3「性能验收」的三条量化指标**
> （键到候选 P95 < 30 ms / 冷启动 < 100 ms / 常驻内存 < 50 MB）。
> 注意该小节的定性：标题是**「性能验收」**、条目是**量化阈值**，属于验收项；
> 整个 5.3 表里只有「安装体积」那条写的是"目标 < 30 MB"。
> 因此这三条是**验收缺口**，不是"建议值" —— 不能因为 A4 过了就宣称阻断清零。
>
> 但这两件事必须分开说：
> **功能上现在就能装起来日常使用；不能说的是"已通过全部验收"。**

---

## R-1-verify · 2026-11-27 20:57–21:00 · 对**定稿产物本身**的端到端复验

> 前面那些 E2E 是在 20:46 的包上跑的。定稿包 20:56:41 重新打过，
> **必须重新证明它能用**，否则只是"构建成功"。以下是这份**发布产物本身**的实测。

| 步骤 | 操作 | 结果 |
|---|---|---|
| 1 | `Start-Process dist\NoAdIME-1.0.0-setup.exe -ArgumentList '/S','/D=D:\NoAdIME-t5' -Wait` | ExitCode **0**，文件全部落到指定目录（证明 `/D` 生效） |
| 2 | 静置 3 秒看 `data\` | `userfreq.bin` 64 B、`noadime.log` 693 B **自动出现** → TIP 确实被激活并在写盘（N-1 证据①复现） |
| 3 | 查六处注册表（用**源码里的真 CLSID** `{B5F7A3E1-6C2D-4E8F-9A1B-2C3D4E5F6A7B}`） | **6/6 PRESENT**；`InprocServer32` 在 64 位视图指 `noadime-tsf-x64.dll`、WOW6432Node 视图指 `noadime-tsf-x86.dll` |
| 4 | `[Activator]::CreateInstance([Type]::GetTypeFromCLSID(...))` | **`COM OK: System.__ComObject`** → 导出表完整，I-9 不复现 |
| 5 | `uninstall.exe /S` | stub ExitCode **0** |
| 6 | 卸载后查注册表（同一真 CLSID，5 处） | **5/5 absent** |
| 7 | 查 `PendingFileRenameOperations` | 新增 `*1\??\D:\NoAdIME-t5\noadime-tsf-x64.dll`，形态正确 |
| 8 | 查 `D:\NoAdIME-t5` 文件 | 剩 `noadime-tsf-x64.dll`（被映射）+ `data\` 三项 —— **这是发布包 `/S` 下的正确结果**：DLL 待重启删、数据走"保留"分支（`known-limitations.md` §15） |

### R-1-verify-2 · 「卸载后未重启就重装」的退出码验证（N-3）

QA 复核报告里记录：旧包在"卸载后不重启、直接重装到同一目录"时返回 **ExitCode 21**，
文案只说"安装失败"，而用户唯一能做的动作是"先重启" —— 这个信息一个字都没传达出去。
判定是 `PrecheckInstall` 缺模块占用探测。修复见 `installer/install-commit.nsh:61-86`
（`FileOpen … a` 探针 + `SetErrorLevel 24`）。

**2026-11-27 21:1x 在定稿包上实测**（`D:\NoAdIME-t5` 正处在该状态：DLL 被映射 + 有待删登记）：

| 观测 | 结果 |
|---|---|
| 重装 `ExitCode` | **24**（不再是 21） |
| `PendingFileRenameOperations` 条数 | **158 → 158，零新增** |
| 安装目录文件 | **一个字节都没动**（无半装状态、无新增文件） |

> **这三项同时成立才是"探测有效"的完整证据。** 只看退出码 24 不够 ——
> 一个糟糕的实现也可能"先删了一半再报 24"。**零副作用**才是关键的那一半：
> 预检在 `CommitPayload` 之前 `Return`，删除动作根本没机会发生。

> **顺带印证了 `C.4b` 里那条方法论**：这个键当时有 **158 条**条目，而本项目只占 5 条。
> 如果不去做差集，无论"看有没有我们的路径"还是"看总数变没变"都会得出错误结论。

### 复验暴露的两个我方错误（已修正文档）
1. **我用了一个编造的 CLSID。** 第一次查注册表用的是
   `{B7F5C1A2-9D3E-4F8A-8C21-5E6A7B3D9F10}` —— 这是凭印象写的，源码里根本不存在，
   于是 6 处全部显示 `absent`，差一点得出"注册表干净"的假结论。
   真值在 `src/tools/reghelper/RegPaths.h:23` 与 `installer/noadime.nsi:23`：`{B5F7A3E1-…}`。
   **教训**：判据里的每个常量都必须回源码取，不能凭记忆。这正是"判据的名字不是判据的定义"。
2. **我用了一个不存在的完成信号。** 原 `manual-acceptance.md` §C.0 写"轮询到
   `~nsu*.tmp` 目录消失"，实测该目录**永远留着**（`~nsu1.tmp\Un.exe` 67,999 B，
   233 轮轮询 + 5 秒复等仍在），导致一次完全正常的卸载被判 `TIMEOUT`。
   已改为"`Un` 进程退出 + 安装目录文件集合连续两次不变"。见 `known-limitations.md` §18。

---

## 构建可复现性
```bash
cd /d/code/NoAdIME
cmd //c "scripts\package.cmd"
```

**注意**：`BUILD-NOTES.md`、`README.md`、`LICENSE`、`LICENSES.md` 都是 payload 的一部分，
所以**文档内容会改变包体大小与 md5**。实测同样代码、文档改动几 KB，包体在
7.51–7.54 MiB 之间抖动（LZMA solid 的匹配分布变了）。因此：

- **不要追一个固定 md5** —— 追不上，每改一次文档就变一次；
- 需要核对同一份产物时，比对 `md5` 与 `mtime` **两者都一致**才算同一份；
- 本文件（`docs/release-record.md`）不在 payload 内，写它不会反过来改变包体。
