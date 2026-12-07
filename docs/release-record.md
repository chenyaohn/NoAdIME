# 发布记录 — NoAdIME 1.1.0

本文件记录**每一次成功构建的实物指纹**。它是唯一权威数字来源。
`BUILD-NOTES.md` 里只写量级（约 7.5 MiB），因为那个文件本身被打进安装包，
写死精确值会自我失效（见 `BUILD-NOTES.md` §10.1）。

---

## R-7 · 2026-12-06 14:26:02（GitHub Release 1.1.0）

| 项 | 值 |
| --- | --- |
| 产物 | `dist\NoAdIME-1.1.0-setup.exe` |
| 字节数 | **7,962,184 B**（7.59 MiB） |
| MD5 | `45005eb14f3d63ce3ddb2a0adca1f4a1` |
| SHA256 | `1d439a9c6e5c1a5f1a0ec81aff1b77846a7c42c14a573d84cb6868db11af9de5` |
| 构建时间 | 2026-12-06 14:26:02 +08:00 |
| 未压缩 payload | **32,007,570 B = 30.52 MiB**（16 个文件） |
| 压缩比 | **24.88%** |
| 代码签名 | **已签名**：自签名证书 `E456A0417C86C8FDD5B8E4DD469BCC7160574CF3`，含 DigiCert 时间戳 |
| NSIS | 3.13 · `C:\Program Files (x86)\NSIS\makensis.exe` |

### 发布内容

| 项 | 说明 |
| --- | --- |
| 设置程序 | 可调整候选字号、全拼/双拼、模糊音、错拼、中文标点、Shift 切换和默认中英态 |
| 设置持久化 | `data\settings.ini` 原子保存，非法值自动收敛，全拼和双拼至少保留一种 |
| 输入修复 | 组合编码光标定位、Shift 抬起、无候选空格回退到原始编码 |
| 候选窗 | 精确与纠错候选保持相同尺寸，精确候选优先 |
| 图标 | 提供多尺寸 Windows 图标和可选配色概念稿 |
| 发布签名 | 安装器与发布二进制使用 Windows 个人证书库中的不可导出私钥签名 |

### 验证状态

| 项 | 状态 | 证据 |
| --- | --- | --- |
| 单测 x64 / x86 | **90/90 PASS** | 两个架构退出码均为 0 |
| 安装包构建 | **通过** | `scripts\package.cmd` 退出码 0 |
| Authenticode | **已签名 / 已时间戳** | 签名者指纹与发布证书一致 |
| 自签名信任链 | **不受全局信任** | Windows 会提示未知发布者；发布页附带公开 `.cer` |
| 真实宿主输入位置 | **待手测** | 需在记事本、Office、浏览器和 DNF 中分别验证 |

---

## R-6 · 2026-12-06 13:21:12（前一构建，已被 R-7 取代）

| 项 | 值 |
| --- | --- |
| 产物 | `dist\NoAdIME-1.1.0-setup.exe` |
| 字节数 | **7,954,167 B**（7.59 MiB） |
| MD5 | `1c649aee55684970707749a8cdfb0980` |
| SHA256 | `0108f94b72faf8993b4c550953434264476070336be4115830f3b1d0deb3ca44` |
| 构建时间 | 2026-12-06 13:21:12 +08:00 |
| 未压缩 payload | **31,959,474 B = 30.48 MiB**（16 个文件） |
| 压缩比 | **24.89%** |
| 代码签名 | **未签名**（无证书配置） |
| NSIS | 3.13 · `C:\Program Files (x86)\NSIS\makensis.exe` |

### 这一版修复与新增

| 项 | 说明 |
| --- | --- |
| 编码中光标位置 | `StartOrUpdate` 每次更新编码后，将文档选区折叠到 composition range 末尾，修复部分宿主中闪烁光标停留在编码前端的问题 |
| Shift 抬起链路 | 待决 Shift 的 `OnTestKeyUp` 返回 TRUE，确保宿主投递 `OnKeyUp`；按住产生的重复 KeyDown 不再重置计时 |
| 无候选空格回退 | 编码非空但候选数为 0 时，空格不再交给宿主输入空格，而是提交原始拼音编码 |
| 静默纠错呈现 | 候选窗不显示“纠”文字角标，也不预留角标宽度；精确优先排序和高亮保持不变 |
| 版本号 | 1.0.2 → 1.1.0 |

### 验证状态

| 项 | 状态 | 证据 |
| --- | --- | --- |
| x64 / x86 Release | **通过** | `/W4 /WX` 全量构建零警告 |
| 单测 x64 / x86 | **90/90 PASS** | 两架构退出码均为 0；无候选空格回退决策已覆盖 |
| 导入表门禁 | **通过** | x64/x86 均无网络、数据库或脚本引擎依赖 |
| NSIS 编译 | **通过** | NSIS 3.13 完整出包，退出码 0 |
| 真实宿主输入位置 | **待手测** | 需安装 R-6 后在记事本/Office/浏览器验证编码中光标位于末尾 |
| DNF Shift 切换 | **待手测** | 需安装 R-6 后在 DNF 聊天框验证；若仍失败则 DNF 未走 TSF KeyUp 链路 |
| 无候选空格回退 | **待手测** | 需在多个宿主验证原始拼音原样上屏且不额外输入空格 |

---

## R-5 · 2026-12-05 13:25:06（上一版）

| 项 | 值 |
| --- | --- |
| 产物 | `dist\NoAdIME-1.0.2-setup.exe` |
| 字节数 | **7,957,946 B**（7.59 MiB） |
| MD5 | `3ea7acbe8c3c182469ea6ef849336629` |
| SHA256 | `a53b413bcd5a3bc1941e4b158116ba22e4d4a89dc4fa45c5c9c33106e96c4128` |
| 构建时间 | 2026-12-05 13:25:06 +08:00 |
| 未压缩 payload | **31,956,819 B = 30.48 MiB**（16 个文件） |
| 压缩比 | **24.90%** |
| 代码签名 | **未签名**（无证书配置） |
| NSIS | 3.13 · `C:\Program Files (x86)\NSIS\makensis.exe` |

### 这一版修复与新增

| 项 | 说明 |
| --- | --- |
| 输入位置修复 | 候选上屏与无 composition 直接插入后，将文档选区折叠到插入 range 末尾；后续普通输入追加到文本之后 |
| 卸载选项页 | 新增独立单选页，默认“保留用户数据和安装文件夹”；删除选项递归移除整个安装目录 |
| 覆盖安装 | 保留分支留下 `data`、`dict\user.dict`、`config\build.ver`，并保留安装路径登记；下次安装可原位覆盖并沿用旧数据 |
| 云水青图标 | `assets\noadime.ico` 更新为 16–256 px 多尺寸图标 |
| 静默纠错呈现 | 移除候选窗中的“纠”文字角标及其预留宽度；精确优先排序与高亮保持不变 |

### 验证状态

| 项 | 状态 | 证据 |
| --- | --- | --- |
| x64 / x86 Release | **通过** | `/W4 /WX` 全量构建零警告 |
| 单测 x64 / x86 | **90/90 PASS** | 两架构退出码均为 0；新增纠错候选与普通候选同尺寸用例 |
| 导入表门禁 | **通过** | x64/x86 均无网络、数据库或脚本引擎依赖 |
| NSIS 编译 | **通过** | NSIS 3.13 完整出包，退出码 0 |
| payload 指纹 | **通过** | x64 DLL、x86 DLL、设置程序与 ICO 均与构建产物 SHA256 一致 |
| 真实宿主输入位置 | **待手测** | 需安装 R-5 后在记事本/Office/浏览器分别验“上屏后继续输入在词后” |
| 卸载保留/删除/重装 | **待手测** | 需在测试机分别执行保留 → 覆盖安装，以及全部删除 → 目录消失 |

---

## R-4 · 2026-11-29 19:07:24（上一版）

| 项 | 值 |
| --- | --- |
| 产物 | `dist\NoAdIME-1.0.2-setup.exe` |
| 字节数 | **7,915,944 B**（7.55 MiB） |
| MD5 | `344d27687d03e83c1723f8f71dd94fda` |
| SHA256 | `be541e52c9e82a324b69c5d6847892037c342e99710b697779b3a5d6ea4057ba` |
| 构建时间 | 2026-11-29 19:07:24 +08:00 |
| 未压缩 payload | **31,928,104 B = 30.45 MiB**（16 个文件） |
| 压缩比 | **24.79%** |
| 代码签名 | **未签名**（无证书配置） |
| NSIS | 3.13 · `C:\Program Files (x86)\NSIS\makensis.exe` |

### 这一版修复与新增

| 项 | 说明 |
| --- | --- |
| **I-18：能切换但候选条无文字** | 候选窗用负 `UnitPixel` 字号创建 GDI+ 字体，实际测量宽度接近 0，窗口只剩背景条。现改为正字号，并增加首选字体失败回退 `Segoe UI`；新增真实候选窗测量用例 |
| **F-01：设置程序** | 新增 `noadime-settings.exe` 与开始菜单快捷方式。可设置字号、全拼/双拼启用、模糊音、错拼、中文标点、Shift 切换和默认中英态 |
| 设置持久化 | `data\settings.ini` 使用原子替换保存；TSF 重新获得线程焦点时热加载。全拼/双拼至少保留一种 |
| 用户数据保护 | `settings.ini` 纳入卸载确认，与其他用户数据同去同留 |
| 公共文件创建 | 修正 `AtomicReplace` 首次创建目标文件时错误使用 `REPLACE_EXISTING` 的边界 |

### 验证状态

| 项 | 状态 | 证据 |
| --- | --- | --- |
| x64 / x86 Release | **零警告** | `/W4 /WX` 全量构建通过 |
| 单测 x64 / x86 | **89/89 PASS** | 两架构均为退出码 0；x86 另做一次干净重建 |
| 候选文字测量 | 通过 | 真实 `CandidateWindow` 显示测试：可见，宽度 > 50 px，高度 ≥ 20 px |
| 设置窗口 | 通过 | x64/x86 `noadime-settings.exe` 均能创建 `NoAdIME 设置` 窗口、响应并正常关闭 |
| 设置读写 | 通过 | 往返、非法值收敛、两方案禁止同时关闭、查询门控测试通过 |
| 导入表门禁 | 通过 | TSF/注册/词典/设置程序均无网络、数据库或脚本引擎依赖 |
| payload | 通过 | manifest 16 项、复制 16 项；设置 EXE 与两个 TSF DLL 指纹一致 |
| 真实宿主“输入拼音出候选” | **待安装后手测** | 需安装 R-4 并重启/注销；候选窗测量缺陷已由直接 UI 测试闭环 |

---

## R-3 · 2026-11-29 18:38:08（历史，已被 R-4 取代）

| 项 | 值 |
| --- | --- |
| 产物 | `dist\NoAdIME-1.0.1-setup.exe` |
| 字节数 | **7,891,614 B**（7.53 MiB） |
| MD5 | `15981febc698eb42a8b69b2ad1d87bff` |
| SHA256 | `dfe25d38b1cef5a338927c579e7e90ba037eb4d8fb7466acd49b0e646cfe4331` |
| 构建时间 | 2026-11-29 18:38:08 +08:00 |
| 未压缩 payload | **31,746,118 B = 30.28 MiB**（15 个文件） |
| 压缩比 | **24.86%** |
| 代码签名 | **未签名**（无证书配置） |
| NSIS | 3.13 · `C:\Program Files (x86)\NSIS\makensis.exe` |

### 这一版修复

| 缺陷 | 修复 |
| --- | --- |
| **I-14：安装成功但无法切换** | 原注册助手只写 HKLM 并广播刷新。HKLM/TIP/DLL/词库全在，`IsEnabledLanguageProfile` 也可为真，但当前用户 `InputMethodTips` 没有 NoAdIME。现由原生位宽助手调用 `ITfCategoryMgr::RegisterCategory`、`ITfInputProcessorProfileMgr::RegisterProfile`、`ITfInputProcessorProfiles::EnableLanguageProfile(TRUE)`，并维护 `HKCU\Control Panel\International\User Profile\zh-Hans-CN` 的实际输入法集合 |
| **I-15：组合文本更新失败** | `StartComposition` 原来传入 `nullptr` sink，现改为 `TextService` 的 `ITfCompositionSink`；优先通过 `ITfContextOwnerCompositionServices` 建立组合，旧宿主回退到 `ITfContextComposition` |
| I-16：失败后残留死 range | `SetText` / 提交替换失败时立即 `EndComposition`、释放 composition/range，避免上层 `Reset()` 后仍保留已失效对象 |
| I-17：诊断码错误 | TSF 组合失败从 `Oom(33)` 改为 `CompositionFailed(34)`，并记录 insertion range / composition / SetText 的具体 HRESULT 阶段 |
| V-1：自检假通过 | `verify` 现在同时检查双视图 CLSID、TIP、DLL、词库、Profile enabled 和当前用户 `InputMethodTips`；`verify` 改为非管理员可执行的只读诊断 |

### 验证状态

| 项 | 状态 | 证据 |
| --- | --- | --- |
| x64 / x86 Release | **零警告** | `/W4 /WX` 全量重建通过 |
| 单测 x64 / x86 | **82/82 PASS** | 两个架构退出码均为 0 |
| 安装包 payload | 通过 | manifest 15 项、复制 15 项，DLL 指纹与构建产物一致 |
| 用户级注册判定 | 通过 | 在真实用户 `InputMethodTips` 临时加入本 TIP 后 `verify ok`；移除后 `verify` 恢复退出码 21，测试后已恢复原列表 |
| 真实宿主“打字出中文” | **待安装后的最终手测** | 当前安装目录仍映射旧 DLL；需安装本包并注销/重启后在记事本复验 AC-02/03/04 |

> 安装本版会替换 TSF DLL。若当前安装目录中的 DLL 仍被 `explorer.exe` 等宿主映射，
> 安装器会要求先重启，这是预期保护，不是新的注册失败。

---

## R-2 · 2026-11-28 00:47:33（历史，已被 R-3 取代）

| 项 | 值 |
| --- | --- |
| 产物 | `dist\NoAdIME-1.0.0-setup.exe` |
| 字节数 | **7,899,244 B** |
| 显示大小 | **7.53 MiB** |
| MD5 | `a30cacae4a09fe0fc206107eb95accb5` |
| SHA256 | `D7A5F74ADACBB4D458B997AFF6FBA69D3F2CD8C758A325F8AE065CAB72B0B7E8` |
| 构建时间 | 2026-11-28 00:47:33 +08:00 |
| 未压缩 payload | **31,735,406 B = 30.27 MiB**（15 个文件） |
| 压缩比 | **24.89%** |
| 测试开关 | **未启用**（`scripts\package.cmd:145` 为 `"%MAKENSIS%" /V2 "noadime.nsi"`，无 `-D`） |
| 代码签名 | **未签名**（无证书配置，同 R-1） |
| NSIS | 3.13 · `C:\Program Files (x86)\NSIS\makensis.exe`（`package.cmd` 的 PF86 探测命中） |

### 这一版包含什么（相对 R-1 的唯一变更）

| 内容 | 说明 |
| --- | --- |
| **I-12 修复（致命）** | 按键 sink 原先挂到 `ITfThreadMgr` 的 `ITfSource::AdviseSink(IID_ITfKeyEventSink)` 上，系统返回 `CONNECT_E_CANNOTCONNECT(0x80040202)` → `ActivateEx` 整体失败：语言列表里能选中 NoAdIME，按键却完全不进 TIP，每次激活只留一行 `[E][textservice] sink registration failed hr=-2147220990`。已改为 `ITfKeystrokeMgr::AdviseKeyEventSink(clientId, this, TRUE)` / `UnadviseKeyEventSink(clientId)`，与 `ARCHITECTURE.md` §2.2 的既有设计一致 |
| I-13 修复 | 激活失败路径补 `UnregisterSinks()`：原实现若按键 sink 已成功、后续 sink 失败，会在宿主里留下指向已销毁对象的回调 |
| 实测判据 | 同一个 `ITfSource::AdviseSink(IID_ITfKeyEventSink)` 调用换成一个教科书式最小 sink 仍返回 `0x80040202`，`IID_ITfThreadFocusSink` 则返回 `S_OK` —— 证明缺陷在接口选择，不在 `TextService` 的 QI/引用计数 |

### 验证状态（截至本记录）

| 项 | 状态 | 证据 |
| --- | --- | --- |
| x64 / x86 重建 | **零警告** | `cmake --build --preset x64` / `x86`，工程开 `NA_WARNINGS_AS_ERRORS=ON` |
| 单测 x64 Release | **82/82 PASS** | `build\x64\Release\noadime-tests-x64.exe` → `RESULT: PASS` |
| payload 完整性闸门 | 通过 | manifest 列 15 项、复制 15 项 |
| payload 指纹 | 与新产物一致 | `build\payload\noadime-tsf-{x64,x86}.dll` 的 SHA256 == `build\{x64,x86}\Release` 同名文件 |
| 端到端"打字出中文" | **待人工复验** | 自动化宿主探测拿不到 Windows 的 TIP 激活流程，需在注销/重启后于记事本实测 |

> 已知遗留（本版未处理）：`install-commit.nsh` [C2] 用普通 `Delete` 处理已存在的
> `noadime-tsf-*.dll`，若宿主进程仍装载着旧 DLL（explorer 常驻），[C3] 的
> `CopyFiles` 会失败并走到 `SetErrorLevel 23` 回滚。**覆盖安装前需先注销/重启**
> （或至少关掉用输入法的程序）。全新目录安装不受影响。

---

## R-1 · 2026-11-27 20:56:41（历史，已被 R-2 取代）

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


## 1.1.3 构建候选（尚非已验证发布记录）

2026-12-06：修复 1.1.2 收尾阶段可选注册值删除被误判为致命错误的问题，
并补齐全新安装/覆盖安装的回滚注册表恢复。

| 项 | 值 |
| --- | --- |
| 产物 | `dist\NoAdIME-1.1.3-setup.exe` |
| 字节数 | **7,956,992 B**（7.59 MiB） |
| MD5 | `e4b0bf94f1fd550a4768d47191a249ff` |
| SHA256 | `6100040b54e96c34a797643a24d3ba7925026d71b128363453a664983120a0d7` |
| 构建时间 | 2026-12-06 19:20:02 +08:00 |
| 单测 | x64 / x86 各 **90/90 PASS** |
| 代码签名 | 自签名证书 `E456A0417C86C8FDD5B8E4DD469BCC7160574CF3`，含 DigiCert 时间戳 |

**状态：构建候选。x64/x86 各 90/90 测试通过；待 Windows 10/11 实机完成安装、卸载、SYSTEM 上电清理与重启验收。**
在 `docs/manual-acceptance.md` 的 U11–U23 完成前，不得把本条视为已验证 Release。
