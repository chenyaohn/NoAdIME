# 构建说明与体积口径（BUILD-NOTES）

> 本文档是**构建期与交付期**的说明文件，随安装包分发。
> 体积口径按 DECISIONS A2 执行：`< 30 MB` 是目标值，不是硬门槛。

## 1. 环境要求

| 组件 | 最低版本 | 必需性 |
|---|---|---|
| Visual Studio 2022 Build Tools（MSVC v143） | 14.3x | 必需 |
| Windows 10/11 SDK | 10.0.19041+ | 必需 |
| CMake | 3.21 | 必需 |
| Ninja | 1.10 | 必需（首选生成器） |
| Git | 2.x | 取词阶段必需 |
| NSIS | 3.08 | 打包阶段必需 |

架构由 `vcvarsall.bat x86|x64` 决定（裁决 A4）：CMake 只设 `generator=Ninja`、
`binaryDir`、`CMAKE_BUILD_TYPE` 与编译选项，不使用 `-A`（与 Ninja 不兼容）。

## 2. 编译选项

| 项 | 值 | 理由 |
|---|---|---|
| C++ 标准 | C++20 | `std::span` / `std::string_view` |
| 静态 CRT | `MultiThreaded$<$<CONFIG:Debug>:Debug>` | 不依赖 VC++ Redistributable（N-24） |
| 警告 | `/W4 /WX /permissive-` | 零警告政策 |
| 字符集 | `/utf-8` | 源码含 UTF-8 中文注释与词条 |
| 异常 | `/EHsc`（SEH 用于 COM 边界） | `NA_COM_GUARD_*` |
| 缓解 | `/GS /guard:cf /DYNAMICBASE /NXCOMPAT`，x64 另加 `/HIGHENTROPYVA` | 常规加固 + 实测修正 |
| 发布优化 | `/O2 /Oi /Gy /GL` + `/LTCG` | 体积与速度 |

> **实测修正（2026-11-27）**：`/HIGHENTROPYVA` 只对 64 位目标有效，链接 x86 时
> 会直接 `LNK1246: "/HIGHENTROPYVA" 与 "x86" 目标计算机不兼容`。现已按架构条件启用。

## 3. 构建流程（`build.cmd x64` 的 8 步）

| 步 | 动作 | 失败处理 |
|---|---|---|
| [0] | 环境断言：`cmake --version`、`ninja --version`、`cl`、`makensis /VERSION`、`git --version` | 打印安装指引 + **错误退出**（禁止静默降级） |
| [1] | 装配编译环境：`vcvarsall.bat`（默认）或回退 `scripts\build-env.cmd` | 两者都不可用 → 错误退出 |
| [2] | `cmake --preset x64 -DCMAKE_MAKE_PROGRAM=<ninja>` | 错误退出 |
| [3] | `cmake --build build\x64` | 错误退出 |
| [4] | `scripts\build-dict.cmd x64`（`--no-trim`） | 词源缺失 → 错误退出（缺词源不将就，A2） |
| [5] | `scripts\ci\check-imports.cmd x64` | 发现禁网/DB/脚本引擎导入 → 错误退出 |
| [6] | `scripts\ci\run-tests.cmd x64` | 测试失败 → 错误退出 |
| [7] | `scripts\package.cmd`（仅未指定 `nopackage` 且两架构产物齐备时） | 错误退出 |

> `-DCMAKE_MAKE_PROGRAM` 必须显式传入：WinGet 安装的 Ninja 不在 PATH 上，
> 而 preset 里没有钉死该变量，否则 `cmake --preset` 会报
> `CMake was unable to find a build program corresponding to "Ninja"`。

## 4. 词库构建与体积口径（A2）

- **字段边界契约（实测修正）**：Rime 词典的字段分隔符是 **TAB**，不是空白；
  拼音列内部的空格是**音节边界**，必须留在字段内。
  一行里只要出现 `\t`，本行的分隔符就只有 `\t`；把 `' '` 与 `'\t'` 混用作分隔符会把
  `哈哈哈哈\ta a\t27365` 切成 `[哈哈哈哈, a, a]`，权重被顶掉后报错。
  `others.dict.yaml` 是逐行可选的：多数行两列，少数行（如 348 行 `关卡\tguan ka\t1000`）
  带第三列权重，因此权重列**按本行字段数判定**，不按表头 `columns:` 猜。
- **只有词、没有拼音的行**：上游「叠字 / 号码」段落（`两个火`、`两个一` …）只有词、
  没有编码，无法被输入法索引。这类行**计数后跳过并在构建日志打印 `wordonly=`**，
  不报错（判成错误会让整个 `others.dict.yaml` 构建失败），也不静默丢弃。
  用户导入的 `.txt` 里同类行仍按用户格式错误报出（`expected at least 2 fields`）。
- **三源全编入**：`base` + `8105` + `others`，命令固定带 `--no-trim`；
- 体积只作 W 级诊断输出，**不判失败**；
- 若 `main.dict` 超 `kDictTargetBytes`（20 MB 数据量目标；安装包 30 MB 为整体目标），
  构建会在 `build\dict\BUILD-NOTES.txt` 写入 `exemption:` 段，交付说明中同步记录；
- **零裁剪的可证伪判据**：`data\dict\sources.txt` 每源锁定 commit + `entry_baseline`，
  构建打印 `parsed=` 与 `baseline=`，验收时逐源比对
  `实际编入数 − entry_baseline ≥ 0`；
- `entry_baseline` 为 `0` 表示"尚未登记基线"，构建会打印 warning 提示回填
  （不影响构建成功，但此时判据恒真、等于没判）。
- **词源完整性按哈希判定，不按"文件是否存在"**：`scripts\fetch-dict.cmd` 里硬编码了
  三源在锁定 commit 上的 SHA-256 与期望字节数
  （`16,609,062` / `115,728` / `17,454`）。"已就位"的定义是**哈希+字节数都对**，
  不是文件存在——被中断的半截下载同样会留下一个文件，若只看存在性，它会被当成完整
  词源喂进构建，`parsed` 变小而 `baseline` 是占位 0 时完全看不出来。
  不匹配就删掉重下（`curl -C -` 续传），最多 5 轮；仍不匹配则 `exit /b 1` 并打印
  期望/实际哈希，**且删掉坏文件**，不允许带着不匹配的词源继续构建。
- **三个例外音节**：`tei`（忒 tēi）、`cei`（「杯子 cei 了」）、`fiao`（覅 fiào）
  是口语音 / 方言音，不是普通话主读音，但上游词库确实收录了对应词条
  （`teichangle` / `ceile` / `fiao`）。缺了它们这些词永远无法被索引，
  `dictc diag` 会报 `unsegmentable`；收录后 `unsegmentable` 为 0（打印为 `none`）。
  新增音节必须**同时**加到 `data\scheme\syllables.txt` 与
  `data\scheme\syllable-split.txt`，否则 `SchemeCompiler` 直接报
  `syllable-split.txt: incomplete, missing splits for some syllables`。

## 5. 当前体积记录

> 实测时间 2026-11-27，Release / 静态 CRT / `/O2 /GL` + `/LTCG`。
> `main.dict` 与 `scheme.bin` 由 `scripts\fetch-dict.cmd` 拉取上游词源后实测，
> 三源 = `base` + `8105` + `others`（锁定 commit `927e1cf1…`），全部为**真实实测值**。

| 产物 | 实际体积 | 是否超目标 |
|---|---|---|
| `noadime-tsf-x64.dll` | 121,344 B（118.5 KiB） | 否 |
| `noadime-tsf-x86.dll` | 101,888 B（99.5 KiB） | 否 |
| `noadime-reg-x64.exe` | 221,184 B（216.0 KiB） | 否 |
| `noadime-reg-x86.exe` | 179,712 B（175.5 KiB） | 否 |
| `noadime-dict-x64.exe` | 430,592 B（420.5 KiB） | 否 |
| `noadime-dict-x86.exe` | 348,160 B（340.0 KiB） | 否 |
| `noadime-tests-x64.exe` | 529,920 B（517.5 KiB） | 否（不分发） |
| `noadime-tests-x86.exe` | 408,576 B（399.0 KiB） | 否（不分发） |
| `dict\main.dict` | **30,148,162 B（28.75 MiB）** | **是**（超 20 MB 数据量目标，按 A2 豁免，见下） |
| `dict\scheme.bin` | 14,772 B（14.4 KiB，由 `SchemeCompiler` 编译 `data/scheme` 实测） | 否 |
| 安装包合计 | 待测（需 NSIS） | — |

`main.dict` 规模：**550,643 条词条 / 552,570 条 posting / 457,144 个键**。

**⚠ A2 的判据是 `parsed − entry_baseline ≥ 0`，不要用 `entries` 去减 baseline。**
三源 `parsed` 合计 552,813，`entries` 550,643，差 **2,170**——这是正常的结构性差额，
不是"上游删词"，两项分解（算术恒等，可自查）：

| 原因 | 差额 | 说明 |
|---|---|---|
| 跨源完全相同的 (词, 拼音) 行合并 | −243 | 全部来自 `others` 与 `base` 重复行 |
| 多音字共用一个词记录 | −1,927 | 一个词多读音 → 1 条 entry、多条 posting |

校验恒等式：`550,643 + 1,927 = 552,570`（entries + 多音字 = postings），
`552,570 + 243 = 552,813`（postings + 跨源重复 = 三源 parsed 合计）。
构建日志的汇总行现在同时打印 `entries=` 与 `postings=`，就是为了不让下一个人
拿 `entries` 算出 −2,170 然后误判。

程序本体（x64：DLL 118.5 + REG 216.0 + DICT 420.5 KiB）
合计约 **755 KiB**，体积压力全部来自词库，按 A2 **不裁任何词条**。

> **豁免条款（A2）**：`main.dict` 30,148,162 B 超过 20 MB 的**数据量目标值**，
> 但 30 MB 是安装包的**整体目标值**，两者都不是硬门槛。本项目未裁剪任何词条
> （构建命令含 `--no-trim`，逐源 `parsed` 与 `baseline` 相等），体积超限作为
> 已知偏差记录，不构成验收失败。

## 6. 实测性能（真实词库，开发期工具）

> 工具：`tools/bench`（**开发期工具，不随安装包分发**），入口 `scripts\bench.cmd`。
> 走与 TSF DLL 相同的生产路径（`EngineHost::EnsureLoaded` + `QueryService::Query`），
> 不做"专供测量"的捷径。测量方法见 `tools/bench/README.md`。
>
> 为复用同一份生产代码，`EngineHost` 上有一个仅供工具使用的路径注入缝
> `SetPathsForTools`：**只在首次 `EnsureLoaded()` 之前有效，之后调用返回 `false` 且无副作用**
> （单元测试 `engine_paths_injection_only_before_load` 钉住）；**不导出**，生产路径从不调用。
> 热重载请走 `ReloadAll`，不要用它。

### 6.1 先说清这几条数**不是**什么

| 指标 | 本工具是否覆盖 | 说明 |
|---|---|---|
| N-05 按键到候选显示 P95 < 30 ms | **否** | 本工具只测 `QueryService::Query` 核心耗时，是 N-05 的**下界分量**。N-05 还含 `OnTestKeyDown` 回调、候选窗 `Present`、宿主侧消息往返，需按 `scripts\ci\perf-report.md` §2.1 用 ETW/WPA 实测。 |
| N-06 冷启动 < 100 ms | **否** | 本工具测的 `EnsureLoaded` 只是其中一段（mmap + 头校验 + scheme 读取），不含 DLL 注册、COM 激活、首次 `Present`。 |
| N-07 常驻内存 < 50 MB | **否（只给分量）** | 本工具给的是"本进程加载词库后"的 working set / commit，宿主进程自身基线（记事本约 8–10 MiB）需另计。 |
| P0-42-b 编入条目数 | 是（间接） | 打印 `snapshot entries`，可与 `parsed=` 对账。 |

**结论：本节数据用于判断"查询核心有没有性能风险"，不能替代 P0-42 的验收实测。**
把这两件事混为一谈，就是拿分量冒充整条判据。

### 6.2 实测值（2026-11-27，x64 Release 静态库 `/O2 /MT`）

| 项 | 实测 |
|---|---|
| 词库自证 | `entries 550,643` / `syllables 415`（确认真实 30,148,162 B 词库，非单测小 dict） |
| `EnsureLoaded` | **0.4 ms**（热文件缓存）/ **7.7 ms**（冷启动首次跑） |
| 冷查询首次 | 38–53 µs（`Query("a")`，7 条候选） |
| 4000 次查询（20 码 × 200 轮） | min 2.6 / **p50 18.5–23.5** / **p95 71.8–77.6** / p99 75–100 / max 88–251 µs |
| 内存：词库加载增量 | workingSet **+0.10 MiB**，commit **+0.08 MiB** |
| 内存：20 词 × 200 轮后 | workingSet **14.7–15.5 MiB**，commit **2.24–2.27 MiB** |
| 内存：穷举 1..3 字母码后（上界） | workingSet **38.8 MiB**，commit **2.42 MiB** |

20 码里刻意留了 `a` / `shi` / `zhong` 这类倒排链最长的短码当最坏档；只挑长码会把 P95 系统性低估。

### 6.3 内存这两个数必须并列写，不能只报一个

- **`commit`（2.42 MiB）才是常驻成本。**
- **`workingSet` 只是"已被触碰的 mmap 页"的上界观测值**，且这些页是 file-backed，系统随时可回收。

词库是 **mmap 惰性映射**：没被查到的页根本不进 working set。所以 working set 会随"踩过多少键"变化——
只跑 20 个词得 14.7 MiB，穷举 1..3 字母码得 38.8 MiB。**拿 14.7 当常驻水位是错的**（低估近 24 MiB）；
反过来拿 38.8 当常驻成本也错（那 38.8 里绝大部分可被回收）。

上界粗算：进程基线约 9.5 MiB + 词库全映射 30 MiB ≈ 39.5 MiB，与实测 38.8 MiB 吻合，
即**最坏贴着 40 MiB，不会破 50**——但余量约 11 MiB，不算宽裕。

### 6.4 测量条件的边界

单线程、热文件缓存、空载机器、无杀软扫描。**这是最好情况，不是最坏情况。**
N-05 真正要防的是冷启 / 高负载 / 实时扫描目录那一类场景，本工具**不覆盖**，
所以"p95 = 0.078 ms ⇒ N-05 PASS"是错误推断。

## 7. 数字选词越界时的键去向（PRD P0-31「不吞键」）

末页候选不足 9 条时按下超界数字键（如 41 条候选、第 5 页只有 5 条，按了 `6`），
**键最终去了哪里**必须写清楚，否则"放行不吞键"可能只是"没提交候选、键还是被吃掉"。

结论：**键落到宿主，宿主按普通字符处理**（记事本里按 `6` 就打出 `6`）。两条路径：

| 路径 | 触发条件 | `*pfEaten` 取值 | 结果 |
|---|---|---|---|
| 主路径（判定层拒） | `KeyHandler::Decide` 用 `PageSlotToIndex` 判定越界 → 返回 `KeyAction::Pass` | `OnTestKeyDown` 进入时置 FALSE，`Pass` 分支直接 `return S_OK` 不再改 | 框架**不把按键路由给输入法**，宿主自己处理 |
| 防守路径（执行层拒） | 状态在 TestKeyDown 与 KeyDown 之间变化，`CommitDigit` 取到 `-1` | `OnKeyDown` 进入置 FALSE，末尾 `*pfEaten = ExecuteAction(...)`，本函数返回 false → FALSE | 键同样落到宿主 |

两者都不吞键，区别只在"哪一层拒"。**"不吞键"必须在判定层就成立**：
只改 `CommitDigit` 而判定层仍判 `CommitDigit`，键会先被 `*pfEaten = TRUE` 吞掉，
执行层再返回 false 也补不回来。
判定与执行共用同一个纯函数 `PageSlotToIndex`（`src/tsf/PageMath.h`），两处结论不可能分叉。

## 8. 已知构建环境注意事项

1. **PATH 未刷新**：WinGet 安装的 CMake/Ninja 可能不在当前 shell 的 PATH 中。
   `build.cmd` 会回退到 `%LOCALAPPDATA%\Microsoft\WinGet\Packages\` 下查找，无需手工添加；
   找到后通过 `-DCMAKE_MAKE_PROGRAM` 传给 CMake。
2. **MSVC 未安装**：`cl.exe` 不可用时构建无法进行；源码与单测仍可静态检查，
   但**不得**把未编译验证的代码标记为已验证。
3. **`.def` 与导出**：`noadime-tsf.def` 显式导出 4 个 COM 入口，
   `DllMain` 保持零工作量（不建线程、不读文件、不调 COM）。
4. **GDI+ 初始化时机**：在首次绘制时惰性 `GdiplusStartup`，**不在 `DllMain`**，
   且进程退出不调用 `GdiplusShutdown`（避免与宿主退出顺序竞争）。
5. **不链接 `msctf.lib`（实测）**：Windows SDK 10.0.26100.0 的 `um` 目录**不提供**
   `msctf.lib`（只有 `MsCtfMonitor.lib`），链接它会 `LNK1181`。本项目只通过 COM 使用
   TSF（`CoCreateInstance` 取 `ITfThreadMgr` / `CLSID_TF_CategoryMgr`），从不调用
   `TF_CreateThreadMgr` 之类导出函数，因此本来也不需要导入库。
6. **`vcvarsall.bat` 依赖 `reg.exe`（实测）**：在受限沙箱 / 精简 CI 容器中该调用可能被
   安全策略拦截，导致环境准备中途失败。`build.cmd` 会先在**子进程**里试一次
   `vcvarsall`（不污染当前环境），失败才回退 `scripts\build-env.cmd`；
   后者按磁盘目录布局推导 `PATH/INCLUDE/LIB/VCToolsInstallDir/WindowsSdkDir/
   WindowsSDKVersion/UCRTVersion`，完全不读注册表。可用环境变量
   `NA_USE_EXPLICIT_ENV=1|0` 强制指定。**不要**为绕过策略而去改安全设置。
7. **批处理必须是纯 ASCII（实测）**：`cmd.exe` 用 OEM 代码页解码 `.cmd`，非 ASCII 字节
   可能被误解码成 `&`/`|` 等命令分隔符，表现为 `'xxx' 不是内部或外部命令` 甚至把
   `REM` 行当命令执行。**本项目所有 `.cmd` / `.bat` 只允许 ASCII**（中文说明放 `.md`），
   并在 `.gitattributes` 中强制 `eol=crlf`。不要在批处理里加 `chcp 65001` 再写中文——
   切换代码页会让 cmd 的行偏移错乱，比原问题更难查。
8. **括号必须转义（实测）**：父块 `(...)` 内的 `echo` 文本若含未转义的 `)`，
   会提前闭合语句块并报 `命令语法不正确。`。这类消息里请写 `^(` `^)`。
9. **单测幂等（实测）**：本沙箱里**刚链接出来的可执行文件**对自己调用 `DeleteFileW`
   会拿到 `ERROR_ACCESS_DENIED (5)`，而同一路径用 `cmd del /f` 或 shell `rm` 却成功——
   这是环境行为，不是产品缺陷。它会让"先删既有临时文件、再新建"的用例**只能过一遍**
   （第二次因为删不掉而读到上一轮残留）。因此 `tests\test_userfreq.cpp` 的临时文件名
   带 **PID + 进程内自增序号**，不做"先删既有"，清理失败只打 warning 不判失败。
   三条配置（x64 Debug / x64 Release / x86 Release）连续跑多遍必须都绿。
10. **不要给 `build\dict\*.bin` 建硬链接（实测）**：把 `build\dict\scheme.bin` 与
   `main.dict` 硬链接到别处后，下一次 `build-dict.cmd` 会报
   `error: scheme compile failed: cannot write scheme.bin` 并让整条流水线失败
   （`WriteFileAll` 写不动链接数 >1 的文件）。曾为了让性能探针"exe 同级目录即有 dict"
   这么干过，代价是构建挂掉。**要测别处的词库，用 `scripts\bench.cmd --dict <path>` 传路径**，
   不要动 `build\` 里的产物链接关系。
   **改进方案已定**（`WriteFileAll` 失败时打印 `GetLastError()` 与
   `nNumberOfLinks`，约 15 行，只改错误路径）；**当前不实施**：不影响任何判据，
   且改动要付一次三配置重新验证的成本，待下一轮一并做。这条是"决定不做"，
   不是"没想到"。

## 9. 豁免条款模板

若安装包体积超过 30 MB，在交付说明中使用以下措辞：

> 本版本安装包实际体积为 **<实测值> MB**，超过 30 MB 的目标值。
> 依据 `docs/DECISIONS.md` 裁决 A2，本项目**未裁剪任何词条**（三源全编入，
> 构建命令含 `--no-trim`，`build\dict\BUILD-NOTES.txt` 记录了逐源 `parsed` 与
> `baseline` 数值）。体积超限不构成验收失败，作为已知偏差记录。

**当前不适用**：实测安装包 7.52 MiB（见 §10），离 30 MB 有 4 倍余量，不需要
写豁免，也不需要动 `main.dict` 一个字节。

## 10. 安装包（NSIS / LZMA）

构建入口：

```
scripts\package.cmd      ->  dist\NoAdIME-1.1.3-setup.exe
```

`makensis` **不在 PATH**，脚本按 `%MAKENSIS%` → `%ProgramFiles(x86)%\NSIS\makensis.exe`
→ `%ProgramFiles%\NSIS\makensis.exe` → PATH 依次探测，全落空时把试过的路径逐条打印出来。

### 10.1 三个体积数（2026-11-27 20:55 构建实测）

| 项 | 值 |
| --- | --- |
| 安装包（LZMA solid，字典 64 MB） | **约 7.5 MiB**（实测在 7.51–7.54 之间随文档字数抖动；精确值与 md5 见 `docs/release-record.md`） |
| 未压缩 payload（15 个文件） | **31,735,356 B = 30.26 MiB** |
| 压缩比 | **约 24.8%（约 4.0:1，省约 75%）** |

> **⚠️ 这里故意不写死 md5 —— 因为 `BUILD-NOTES.md` 自己就是 payload 的 15 个文件之一。**
> 用户能在安装目录里读到本文档，所以**每改一次本文档，重打包后的体积和 md5 都会变**。
> 早前版本把 `7,903,001 B / md5 56a749e8…` 写死在这里，下一次改文档就自我失效了。
> **纪律：会自我失效的常量不要写进被自己影响的那个产物里。**
> 最终定稿数字记在 `docs/release-record.md`（`docs\` 不进 payload，写它不会反过来改变包体）。

> **一个容易误读的现象：这一版的包体比上一版小约 10 KB，但 payload 反而大了 4 KB。**
> payload 变大是因为本文档写长了 4 KB；包体变小是 **LZMA solid 的压缩噪声**
> （字典内匹配分布变了），不是任何优化成果。
> **体积在这个量级上的涨落没有信息量，既不能当好消息也不能当故障信号。**
> 唯一一次"体积变小 = 故障"的实例是导出表为空那次（见下），区别在于那次是
> **断崖式**缩小（DLL 从 356,864 → 121,344 B），不是千分之几的抖动。

> **这组数字比 §10.1 的早期版本大，原因是修掉了一个致命缺陷，不是变臃肿。**
> 早期记的是 7,756,790 B / 29.84 MiB，那两个数是用**导出表为空的 DLL** 压出来的：
> `noadime-tsf-x64.dll` 只有 121,344 B、x86 只有 101,888 B —— 因为链接器看不到任何
> 外部可达符号，把大半个程序当死代码剔掉了。修好 `.def`（见 §10.5 第 12 条）之后
> 两个 DLL 变成 356,864 / 288,256 B，安装包也随之上到 7.5 MiB 级。
> **"体积变小"在这里是故障信号，不是优化成果。**

安装包里除 payload 外还有 NSIS 解包 stub 与 `uninstall.exe`，所以 payload 本身的
压缩率略优于上表的约 24.9%。

> **注意 payload 已过 30 MiB（30.26 MiB）。** A2 的 `< 30 MB` 门禁对象是**安装包**，
> 不是解包后的字节数（见本文开头第 4 行）。安装包约 7.5 MiB 仍有约 4 倍余量，
> 不触发 §9 的超标措辞。**不要拿 30.26 去对 30 MB 门禁** —— 那会把一个通过项误判为超标。


### 10.2 装到哪

全部落在 `$INSTDIR`（默认 `D:\NoAdIME`）之下，**没有一处写到安装目录之外的文件**：

| 安装后的路径 | 来源 | 说明 |
| --- | --- | --- |
| `noadime-tsf-x64.dll` | payload 根 | 64 位 TSF 文本服务 |
| `noadime-tsf-x86.dll` | payload 根 | 32 位 TSF 文本服务（WOW64 宿主） |
| `noadime-reg-x64.exe` | payload 根 | 64 位注册助手 |
| `noadime-reg-x86.exe` | payload 根 | 32 位注册助手 |
| `noadime-dict-x64.exe` | payload 根 | 词库工具 |
| `dict\main.dict` | payload `dict\` | 内置词库，30,148,162 B |
| `dict\scheme.bin` | payload `dict\` | 方案表，14,772 B |
| `dict\BUILD-NOTES.txt` | payload `dict\` | 逐源 `parsed`/`baseline`（A2 证据） |
| `noadime.ico` / `LICENSE` / `LICENSES.md` / `README.md` / `BUILD-NOTES.md` | payload 根 | 图标与 GPL-3.0-only 合规文件 |
| `import-dict.cmd` | payload 根 | 拖放导入入口 |
| `custom_phrases.sample.txt` | payload 根 | 短语样例 |
| `data\custom_phrases.txt` | 安装时由样例复制 | **用户数据**，卸载时可选择保留 |
| `data\userfreq.bin` / `dict\user.dict` | 首次使用后由程序创建 | **用户数据**，卸载时可选择保留 |
| `config\build.ver` | 安装时写入 | 版本标记，同时用于"这是不是 NoAdIME 目录"的判定 |
| `uninstall.exe` | `WriteUninstaller` | 独立可执行，不依赖 payload 中任何文件 |

注册表（安装包是 32 位进程，`HKLM\Software` 写入会落到 WOW6432Node 视图）：

- `HKLM\SOFTWARE\Classes\CLSID\{B5F7A3E1-…}` 与 `HKLM\SOFTWARE\Classes\WOW6432Node\CLSID\{…}`
  —— COM 类注册（`InprocServer32` 指向对应位宽的 DLL），**这是"必须写注册表"的部分**
- `HKLM\SOFTWARE\Microsoft\CTF\TIP\{B5F7A3E1-…}` 与 `…\WOW6432Node\…\CTF\TIP\{…}`
  —— TSF 文本服务注册，输入法列表项由此而来
- `HKLM\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\NoAdIME`
  —— "应用和功能"条目（`DisplayName` / `DisplayVersion` / `Publisher` / `InstallDir` /
  `DisplayIcon` / `UninstallString` / `NoModify=1` / `NoRepair=1`）

### 10.3 卸载语义（A5）

- **一次**确认框，列明四项用户数据：`data\userfreq.bin`、`dict\user.dict`、
  `data\custom_phrases.txt`、`data\settings.ini`；
- 选 **No** → 三项**全留**，并在 `data\KEPT-DATA.txt` 里写明留下了什么；
- 选 **Yes** → 三项**全删**；
- **没有部分删除路径**：`dict\` 不再整棵 `RMDir /r`（那会顺手删掉 `user.dict`），
  三项只在同一个分支里一起处理；
- 收尾**只删空目录**（`RMDir`，不是 `RMDir /r`），安装目录里只要还有用户数据就
  一定留得下来；
- **静默卸载**（`uninstall.exe /S`）走保守分支：三项全留。这一条写成了显式的
  `${If} ${Silent}` 分支，不靠"MessageBox 在静默下不弹、于是自然落到下一句"——
  下一句恰好是 `StrCpy $DeleteUserData "1"`，靠巧合就会变成无声删除用户数据。

### 10.4 这一节**不覆盖**什么

- 不覆盖"装完之后真的能在记事本里打出 `nihao` / `zhongguo` / 双拼码"。那需要
  切换输入法并实际敲键，属于 P0 主流程验收，不是打包能证明的。
- 不覆盖"注销/重启后语言列表无残条"（A3），那要一次登录会话切换。
- 不覆盖"从旧版本升级时用户数据不丢"——`[C1]` 的 `.keep-data` / `.keep-dict`
  路径没有在真实旧版本上演练过。
- 不覆盖多台机器的 UAC 形态差异（见 §10.5 第 1 条）。

### 10.5 打包这条路上踩过的坑（都已在脚本里挡住）

1. **`UserInfo::GetAccountType` 在 UAC 过滤令牌下仍返回 `Admin`** —— 预检放行，
   一直走到 `[R]` 才由注册助手报 `administrator rights required`，用户看到的
   退出码是 21 而不是 22。改用 `shell32::IsUserAnAdmin()`（判当前令牌是否提权）。
2. **`PrecheckInstall` 的失败没人收口** —— 它通过 `$0` 报告结果，而后面每个
   `CommitPayload` / `RegisterTips` / `VerifyInstall` 开头都会 `StrCpy $0 "0"`，
   于是预检失败被下一次赋值抹掉，安装照常往下走。`SecMain` 里补了 `$0` 检查。
3. **`${DriveSpace} "$INSTDIR"` 在全新安装时必然"空间不足"** —— `$INSTDIR` 还不
   存在，`GetDiskFreeSpaceEx` 失败把结果留空，LogicLib 的 `<` 是整数比较，`""`
   当 0 用，`"" < 100` 恒真。改成问安装目录所在盘的**根**，并对空结果放行。
4. **`CopyFiles` 的第二个参数是目录，不是目标文件名** —— 写成
   `"$INSTDIR\data\custom_phrases.txt"` 会让 `SHFileOperation` 拿文件名当目录，
   静默失败，`data\` 建出来了、文件永远不存在。先复制进目录再 `Rename`。
5. **`CopyFiles` 的通配符不递归子目录** —— `"$STAGING\*.*"` 只搬 `.staging` 本层
   文件，`dict\` 子树留在原地被随后的 `RMDir /r .staging` 删掉，装出来是一个
   **没有词库的输入法**。改成显式两层搬，并在 `[V]` 自检里逐文件验存在性。
6. **NSIS 的错误标志是"粘"的** —— 不在每步前 `ClearErrors`，前面某个无害失败
   （比如 `Delete` 一个不存在的文件）会让后面的 `${If} ${Errors}` 误判并触发回滚。
7. **安装脚本不能叫 `pages.nsh`** —— `MUI2.nsh` 内部 `!include "Pages.nsh"`，
   Windows 大小写不敏感，会命中同名文件，结果是 MUI 的页面宏全部未定义，
   报 `macro named "MUI_PAGE_WELCOME" not found`。改名 `ui-pages.nsh`。
8. **卸载节里的 `Call` 只能调 `un.` 前缀的函数**，否则
   `Call must be used with function names starting with "un."`。
9. **`installer\payload.list` 必须是 CRLF** —— LF-only 时 `for /f` 会**静默**
   少读若干行：既不报"缺文件"也不报"复制失败"，安装包照出不误，只是少装东西。
   实测丢过 6 / 15 个文件（含两个注册助手和词库工具）。`package.cmd` 现在拿
   `EXPECTED` 与 `COPIED` 对账，对不上直接 `exit /b 1`。
10. **NSIS 脚本含非 ASCII 必须带 UTF-8 BOM**，否则
    `Bad text encoding: noadime.nsi:3`。
11. **`%ProgramFiles(x86)%` 含圆括号**，在 `if ( … )` 块里展开会提前闭合块，
    cmd 报 `\\NSIS\\makensis.exe was unexpected at this time`。先赋给变量、
    再用 `goto`，路径附近不要出现括号块。
12. **`.def` 文件的注释符是 `;`，不是 `//`；而且必须是纯 ASCII。**
    `src/tsf/noadime-tsf.def` 原来以 9 行 `//` 注释开头（其中含中文）。MSVC 的
    `.def` 解析器只认 `;`，遇到不认识的内容**静默丢弃整个文件** ——
    不报警告、不报错，构建 exit code 0，产出的 DLL **导出表为空**
    （`dumpbin /EXPORTS` → `0 number of functions`）。后果不是"少个功能"，
    而是 **COM 完全起不来**：`CoCreateInstance` 返回 `0x800401F9 CO_E_ERRORINDLL`，
    安装器却报成功、注册表六处全对。三个构建（Debug / Release）全是 0，没人发现，
    因为**89 个单测全部链接静态库、从不跨越 DLL 边界** —— 这是本项目唯一一个
    "单测通过率 100% 仍然漏掉"的产品级致命缺陷。
    修法：`;` 注释 + 纯 ASCII。修后 x64/x86 各 4 个导出，DLL 体积从
    121,344 → **356,864 B**（死代码剔除解除的直接证据）。
    **纪律**：改 `.def` 之后必须 `dumpbin /EXPORTS` 确认 `DllGetClassObject` 在列，
    看见 `0 number of functions` 就当构建失败处理，别信 exit code。
13. **NSIS `MessageBox` 最多只接受一对 `return_check`（两个参数）。**
    官方语法 `MessageBox mode text [/SD return] [return_check label [return_check2 label2]]`。
    写 `MB_YESNOCANCEL` + 三个返回值（`IDYES a IDNO b IDCANCEL c`）是 10 个参数，
    直接编译失败：`MessageBox expects 2-8 parameters, got 10`。
    **正确做法不是砍掉分支，而是把"默认落点"写成下一条指令**：只显式接 `IDYES`，
    紧随其后那条指令写成"保留"，`IDNO` / `IDCANCEL` / 任何未知返回值都会落到它上面。
    这样 `×` 和 `Esc` 也自动得到保守结果（`uninstall.nsh:53-61`）。
    **顺带一条**：`MB_YESNO` 在 `×` / `Esc` 下返回 `IDCANCEL`，如果两个按钮都显式
    写死了目标、后面紧跟的又是"删除"，那"想取消的人"会被删数据 ——
    这个坑本项目真踩过（I-2）。
14. **`/S` 静默模式下 `MessageBox` 一个都不弹，"删除用户数据"分支在发布包里根本执行不到。**
    卸载器的删除分支是靠确认框的返回值进来的，而 `/S` 下弹窗被跳过、走的是默认分支。
    结果：想验证"删数据"这条路径，用正式包怎么跑都只能走到"保留"那一支。
    **修法**：加构建期开关 `!ifdef NOADIME_TEST_DELETE_USER_DATA`，
    `/S` 时强制把 `$DeleteUserData` 设成 `"1"`（`uninstall.nsh` 第 2 段）。
    测试包用 `makensis -DNOADIME_TEST_DELETE_USER_DATA` 单独产出，**发布包不带这个 `-D`**。
    **纪律**：任何"只在交互路径可达"的分支，都要有一个构建期开关能在无人值守下跑到，
    否则这个分支等于没测过。反过来，出厂的包必须确认这个开关**没被打开**。
15. **Git Bash 会吃掉 `makensis` 的 `/V2` 和安装器的 `/D=`。** MSYS 的路径转换把
    `/V2` 当成绝对路径传下去，`makensis` 报 `Can't open script "…/PortableGit/V2"`；
    `/D=D:\X` 被吞掉后 `$INSTDIR` 会**静默退回默认值**（本项目因此在 `D:\NoAdIME`
    上撞出过一次退出码 24，见 `qa-installer-review.md` §9）。
    正确姿势：`makensis` 用 `-V2`（短横线）+ `MSYS2_ARG_CONV_EXCL="*"`；
    装安装器走 PowerShell `Start-Process -ArgumentList '/S','/D=D:\NoAdIME-test'`。
    **判据**：跑完之后**必须**确认文件真的落在你指定的目录，别看退出码。
16. **在 Bash 里拼含 PowerShell 的 heredoc 会被安全策略拒绝。** `cat >> file << 'EOF'`
    里只要出现 PowerShell 内容就会整条被拦（`Invoking PowerShell from Bash`）。
    写文档用编辑工具，别用 shell 重定向；要在文档里放 PowerShell 片段，用 `~~~` 围栏。

## 10.6 卸载侧已实测的坑（2026-11-27 真机）

1. **被映射的 PE 映像删不掉，而 NSIS 的 `Delete` 失败时不会中止。**
   真机上 `explorer.exe` 会加载 `noadime-tsf-x64.dll`（这是 TIP 真被激活的证据），
   映射持有不带 `FILE_SHARE_DELETE` 的句柄 → `Delete` 失败 → 错误码进 `$0` 无人检查
   → 卸载器返回 0、目录看着空了、只剩一个 DLL。
   修法：`Delete /REBOOTOK`（`/REBOOTOK` 写在路径**前面**），现删不掉就登记进
   `PendingFileRenameOperations`，由系统在下次启动时删。同时在删文件**之前**广播
   `WM_SETTINGCHANGE` + `Sleep 800`，给 MSCTF 机会先把 TIP 从宿主进程卸下来
   —— 有机会连重启都不用。修后另加 `$RebootPending` 检测，把"仍需重启"写进卸载
   完成弹窗，不再向用户谎报"已删干净"。
   **机制验证方式（可复现）**：独占打开 DLL 持有句柄 → 跑卸载 → 断言文件仍在
   且 `PendingFileRenameOperations` 里出现 `*1\??\<安装目录>\noadime-tsf-x64.dll`
   （`*1` = 纯删除，无改名目标）。已验证。
2. **待删登记会在"卸载后没重启就重装到同一目录"时误删新装的 DLL。**
   登记是按**路径**生效的：如果在同一次开机内卸掉又装回 `D:\NoAdIME`，下次启动系统
   会照单把它刚看到的那个新 DLL 删掉，输入法随即起不来（又是 `0x800401F9`）。
   触发条件很窄（卸→装→重启全程不重启），当前**不修**，记在
   `docs/known-limitations.md`。真要修，得在 `PrecheckInstall` 里扫
   `PendingFileRenameOperations` 剔掉以 `$INSTDIR` 开头的条目 —— 但 NSIS 读写
   这个 MULTI_SZ（成对语义）容易写坏别人的条目，风险大于收益。
3. **说明类文件不许写死清单。** 保留分支的 `data\KEPT-DATA.txt` 原来无条件列三行
   用户数据，实测那轮只有 1 个文件真的存在 —— 于是这份专门告诉用户"留下了什么"
   的文件，向用户承诺了三个不存在的路径。现在逐项 `${FileExists}` 判定，存在才写。
   **一个说假话的说明文件比没有说明文件更糟。**
4. **卸载过程中 TIP 还活着，会把你刚删掉的文件写回来。** 这是本批最该在发布前
   决定的一条。三段现场证据（`qa-installer-review.md` §9.2）：
   ① 全新安装 2 秒后 `userfreq.bin` 已存在（64 B）、`noadime.log` 594 B —— 什么都没输入也已落盘；
   ② 手工删掉 `data\custom_phrases.txt`（1652 B）再卸载，它**又出现了**，大小 **183 B**
      —— 183 B 是程序自己生成的默认内容，1652 B 是安装包带的。**文件大小就是"谁写的"指纹**；
   ③ 删完立刻查有时在、有时不在，取决于那一刻宿主有没有空闲线程 —— 典型的竞态。
   修法：删除动作改成**幂等重删循环**（最多 5 轮 × 400 ms，每轮重删三项并用
   `${FileExists}` 复查，全部消失才 `Goto` 出去），最后再补三个 `Delete /REBOOTOK` 兜底。
   **纪律**：凡是"删一个可能被别的进程持有的文件"，都不能只删一次就宣布成功；
   要么循环重删，要么登记 `/REBOOTOK`，最好两个都做。

## 10.7 被删/被写的判定：别拿 `Get-Content` 当证据

用 `Get-Content` 读一个文件，只能证明"读到了内容"，证明不了"文件在某一刻存在与否"，
更证明不了字节是否被改过 —— 它对编码、BOM、行尾都很宽容，会把差异抹平。
本项目要求：**判存在用 `Test-Path`，判内容用 `od -c` / 十六进制逐字节核对，
判"是谁写的"用文件大小 + 修改时间做指纹。**
`KEPT-DATA.txt` 那轮就是靠 `od -c` 才确认四个条目一字不差（325 B）。


## 11. 判据口径的两条硬规矩

1. **判据的名字不是判据的定义。** 报"某判据 PASS"之前必须引一次它的原文定义
   （文件名 + 小节），引不出来就不许报 PASS。`perf-report.md` 里 N-05 是端到端、
   N-07 是**宿主进程**内存 —— 按名字猜，很容易拿自己进程的 38.8 MiB 去对 50 MB。
2. **任何测量工具落地，必须同时写"本工具不覆盖什么"，并点名它对应的判据编号。**
   见 §6.1 与 §10.4。


## 11. 安装器 1.1.3 修复状态

1.1.3 修复了 1.1.2 收尾阶段把“删除不存在的可选 Cleanup 值”误判为致命错误的问题，并让全新安装失败时清理本次创建的注册项与短语样例、覆盖安装失败时恢复旧卸载登记。
NSIS 已在本机以警告即错误模式编译，仍须按 `docs/manual-acceptance.md` 完成 Explorer/TSF 文件锁和重启清理的端到端验收；详见 `docs/installer-cleanup-fix-1.1.3.md`。
