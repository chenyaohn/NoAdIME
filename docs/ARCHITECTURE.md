# NoAdIME 系统架构设计

| 项 | 内容 |
|---|---|
| 文档类型 | 系统架构设计 + 实现任务分解 |
| 文档版本 | v1.8（新增 **D24** 受限设置面板；v1.7 已含 D23 的 Profile 安装闭环与 composition 修复；编号 D1~D24 / A1~A6 / U1~U6 / R1~R10） |
| 需求基线 | `REQUIREMENTS.md` v1.6（最终权威） |
| 产品输入 | `docs/PRD.md` v1.4（含受限设置面板修订） |
| 决策台账 | **`docs/DECISIONS.md`**（D1~D24 架构决策 + A1~A6 裁决 + U1~U6 措辞/判据解释，含日期与影响范围；与 PRD 冲突时以台账为准） |
| 许可证 | GPL-3.0-only |
| 目标平台 | Windows 10 22H2 / Windows 11，x86 + x64 |
| 技术栈 | C++20 + Win32 + TSF（COM），静态 CRT，CMake + Ninja + MSVC |
| 源码根 | `D:/code/NoAdIME` |

**本文档的效力**：只做设计与分解，不改需求、不改 PRD。凡与 `REQUIREMENTS.md` 冲突处，以需求基线为准并记录在第 17 节。

---

## 1. 总体架构

### 1.1 架构形态

NoAdIME 是"一个 COM 进程内服务器 + 一组离线工具"的组合，不存在常驻服务进程、不存在后台守护进程、不存在 IPC 服务。

```
                    ┌─────────────────────────────────────────┐
   宿主应用进程      │  noadime-tsf-{x86,x64}.dll              │
  (记事本/Chrome/    │   ├─ TSF 层   TextService / KeyHandler   │
   VS Code/Office)   │   ├─ 会话层   CompositionSession          │──┐
                     │   ├─ UI 层    CandidateWindow(GDI+/分层)  │  │ 只读 mmap
                     │   └─ 引擎层   QueryService               │  │
                     └─────────────────────────────────────────┘  │
                                                                   ▼
                     ┌─────────────────────────────────────────┐
   离线工具进程       │  noadime-dict.exe  (import / build / diag)│──▶ dict/main.dict
                     │   ├─ parsers  PlainText / RimeYaml        │    dict/user.dict
                     │   ├─ DictValidator / DictCompiler         │    dict/scheme.bin
                     │   └─ 原子替换 + 命名事件通知               │    data/userfreq.bin
                     └─────────────────────────────────────────┘    data/custom_phrases.txt
                     ┌─────────────────────────────────────────┐
   安装/卸载         │  noadime-setup(NSIS) → noadime-reg-x86/x64 │──▶ HKLM 注册表（唯一例外区域）
                     └─────────────────────────────────────────┘
```

### 1.2 模块划分与职责边界

| 模块 | 目录 | 形态 | 职责 | 明确不做 |
|---|---|---|---|---|
| M1 公共基础 | `src/common` | 静态库 | 类型/常量/错误码/日志/路径判定/文件 mmap/COM 守卫宏 | 不含任何业务逻辑 |
| M2 词典引擎 | `src/core` | 静态库 | 二进制词典读取、拼音方案、查询与纠错、用户词频、短语、热重载 | 不碰 TSF、不碰窗口、不打日志到控制台 |
| M3 文本服务 | `src/tsf` | DLL ×2 | COM/TIP 实现、按键决策、composition 管理、把候选交给 UI | 不实现候选窗绘制、不做词典解析 |
| M4 候选窗 | `src/ui` | 静态库（并入 M3） | 分层窗口、布局、DPI/多屏定位、高对比度 | 不读编码、不持有业务状态，纯渲染 |
| M5 词典工具 | `src/tools/dictc` | EXE | 解析/校验/预览/编译/原子替换/热加载通知 | 无 GUI、无网络 |
| M6 注册助手 | `src/tools/reghelper` | EXE ×2 | 写/删 COM·TIP 注册表项，调用 TSF Category/Profile API 并维护当前用户输入法集合 | 不复制文件、不写业务用户数据 |
| M7 安装器 | `installer` | NSIS 脚本 | 路径校验、分阶段落盘、事务回滚、卸载二次确认 | 不实现注册逻辑（委托 M6） |
| M8 数据构建 | `scripts` + M5 | 脚本 | 拉取上游词库、编译 `main.dict`、体积报告（目标值 + 豁免，不做裁剪） | 不 vendor 大文本词库进仓库 |
| M9 设置程序 | `src/tools/settings` | EXE | 编辑 D24 白名单设置并原子保存 `settings.ini` | 不编辑键位表、不联网、不管理词库 |

依赖方向严格单向：`M3 → M4 → M2 → M1`，`M5 → M2 → M1`，`M6 → M1`。M2 与 M4 互不依赖（UI 只接收 `CandidateList` 值对象）。

### 1.3 关键架构决策（D1~D24）

| 编号 | 决策 | 理由 | 代价 / 风险 |
|---|---|---|---|
| D1 | 不以常驻进程/SHOP 承载引擎，引擎静态链接进 TSF DLL | 零 IPC、零额外进程、内存最省；冷启 < 100 ms 可控 | 每个宿主进程各持一份引擎与 mmap（只读共享物理页，代价可接受） |
| D2 | 词典为**不可变快照 + 引用计数原子换手** | 热重载零停机、查询无锁、导入失败天然回滚 | 换手瞬间新旧两份 mmap 视图短暂共存（几十毫秒级） |
| D3 | 双拼**不在词库中建第二套索引**，而是构建期派生"键位→音节"表，运行时解码为全拼后走同一查询路径 | 满足 F-03/F-04「共用词库、构建期派生」，权重天然一致（P0-03），体积零增长 | 需对 F-04 做一次措辞解释（见 17.2-U1） |
| D4 | 拼音索引键 = **无分隔符的全拼字母串**（如 `nihaoshijie`），哈希 O(1) | 分段歧义（xian=xi+an / xian）自动消解，一次哈希出全部候选 | 末音节部分输入需枚举补全（≤ 26 次哈希，已量化） |
| D5 | 用户词频独立文件、按 code_hash 分块排序、存词条文本 | 支持"稀有词被用户高频选中后跃居首屏"（P0-23），且升级词库不丢 | 文件稍大（≤ 4 MB），写入需延迟合并 |
| D6 | 候选窗 = 分层窗口 + GDI+ 绘到 ARGB DIB + `UpdateLayeredWindow` | 圆角/阴影/每像素 alpha 一步到位；无 D2D 设备丢失与 DPI 失配风险 | 每次刷新整幅重绘（窗口 < 700×48 px，代价可忽略）；无 ClearType（见 8.3） |
| D7 | 安装注册走**直接写双视图注册表 + 原生位宽 TSF Profile API**，不用 `regsvr32`、不跨位数调用 TSF API | 注册表负责 COM/双视图，原生助手负责系统 Profile 与当前用户语言集合，事务仍集中在 M6 | 需同时校验 HKLM、TSF Profile 与 `InputMethodTips`（见 17.1-R2） |
| D8 | 安装器用 **NSIS**（zlib/libpng）而非 Inno Setup | Inno Setup 自带许可非 GPL 兼容，分发安装包时与 GPL-3.0-only 有解释成本；NSIS 为 zlib/libpng，兼容且可脚本化 | NSIS 页面/回滚逻辑需手写（工作量已计入 T05） |
| D9 | 第三方依赖为零；仅用 OS 自带 `gdiplus/tsf/ole32/shlwapi/shell32/version/uuid` | N-23/N-24/N-26 硬约束 | 无 |
| D10 | 一切异常"静默降级 + 错误码日志"，仅安装/卸载/删词频允许交互 | PRD 6 节统一原则 | 需在 COM 边界做 SEH 兜底（见 3.2） |
| **D11** | **全拼与双拼默认同时生效**：同一编码串同时按两种方式解释，两路候选进 Tier 0 按权重合并；D24 允许设置分别启用/停用一路，但至少保留一种 | 默认双路保证开箱即用；受限开关满足用户选择，不改变按键判定的纯函数性质 | 双路解释可能带来少量另一解释候选；多一次哈希（约 +5 µs） |

---

## 2. TSF 实现方案

### 2.1 需要实现的 COM / TSF 接口（最终取舍）

| 接口 | 是否实现 | 用途 | 取舍理由 |
|---|---|---|---|
| `IClassFactory` | 必须 | 由 `DllGetClassObject` 返回 TIP 实例 | COM 进程内服务器最低要求 |
| `ITfTextInputProcessorEx` | 必须 | `ActivateEx` / `Deactivate`，`ActivateEx` 带 `dwFlags` | 派生 `ITfTextInputProcessor`；Ex 版才能拿到 `TF_TMF_...` 标志 |
| `ITfThreadMgrEventSink` | 必须 | `OnSetFocus` / `OnPushContext` / `OnPopContext` / 文档生命周期 | 焦点切换时必须结束 composition 并隐藏候选窗 |
| `ITfThreadFocusSink` | 必须 | `OnSetThreadFocus` / `OnKillThreadFocus` | 线程失焦后必须隐藏候选窗、丢弃按键时序 |
| `ITfKeyEventSink` | 必须 | `OnTestKeyDown/Up`、`OnKeyDown/Up`、`OnSetFocus`、`OnPreservedKey` | 唯一按键入口；不装全局键盘钩子（N-31 安全与宿主隔离） |
| `ITfCompositionSink` | 必须 | `OnCompositionTerminated` | 宿主或其他 TIP 结束我们的 composition 时必须无异常退出（防崩溃） |
| `ITfDisplayAttributeProvider` | 必须 | 为编码串提供下划线/点线显示属性 | 编码串由宿主绘出，需要视觉区分；同时注册 `GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER` 类别 |
| `ITfDisplayAttributeInfo` | 必须 | 属性 GUID / 描述 / 颜色 | 与上同 |
| `ITfCompartmentEventSink` | 必须 | 监听中英状态 compartment 变化，与语言栏/系统切换保持一致 | 状态单一真相源，避免"语言栏显示中文而实际英文" |
| `ITfEditSession` | 必须（内部类） | 所有 `ITfContext` 写入必须在校验通过的编辑会话内 | TSF 强制要求 |
| `ITfTextLayoutSink` | **不实现** | — | 组合期间光标只随我们自己的编辑移动，每次按键刷新一次 `GetTextExt` 已足够（已核算开销 < 0.1 ms） |
| `ITfUIElementMgr` / `ITfCandidateListUIElement` | **不实现** | — | 候选窗为自绘窗口；故**不注册** `GUID_TFCAT_TIPCAP_UIELEMENTENABLED` 类别。UWP/Comless 场景列入已知限制（E-09 类） |
| `ITfFunction` / `ITfFnSearchCandidateProvider` | **不实现** | — | 无搜索集成需求（非目标） |
| `ITfActiveLanguageProfileNotifySink` | **不实现** | — | 系统级语言切换不在项目范围（需求 4.2 说明） |
| `ITfTransitoryExtensionSink` | **不实现** | — | 无候选扩展需求 |
| `DllRegisterServer` / `DllUnregisterServer` | 提供（仅开发用） | 本地调试时手动注册 | 安装器不使用（D7），仅供开发者本机联调 |

线程模型：`ThreadingModel = "Apartment"`。TIP 实例与创建它的线程绑定，所有 TSF 回调在该线程同步到达；跨线程状态仅存在于 M2 引擎（见 3.1）。

### 2.2 激活 / 停用流程

```
系统/宿主在 UI 线程 CoCreateInstance(CLSID_TIP) → DllGetClassObject → ClassFactory
  → ITfTextInputProcessor::Activate(threadMgr, clientId)
      ├─ AddRef 保存 threadMgr / clientId
      ├─ AdviseSink(IID_ITfThreadMgrEventSink)         → m_dwThreadMgrCookie
      ├─ threadMgr->QueryInterface(ITfKeystrokeMgr)
      │     └─ AdviseKeyEventSink(clientId, this, TRUE) → m_dwKeySinkCookie
      ├─ threadMgr->QueryInterface(ITfThreadFocusSink) → AdviseSink
      ├─ 取得中英状态 compartment（见 2.3），写默认值 VT_I4=1（中文态），AdviseSink
      └─ EngineHost::EnsureLoaded()   ← 惰性：不在此处解析词库，仅登记路径 + 起异步加载
  → ITfTextInputProcessorEx::ActivateEx(threadMgr, clientId, dwFlags)（Win8+ 优先走此入口）
  → Deactivate()
      ├─ 结束未完成 composition（EndComposition 或丢弃）
      ├─ CandidateWindow::Hide()
      ├─ Unadvise 全部 sink（KeyEvent/ThreadMgr/ThreadFocus/Compartment）
      ├─ EngineHost::OnTipDeactivated()  ← 引用计数归零时 flush 用户词频
      └─ 释放 threadMgr
```

`ActivateEx` 与 `Activate` 关系：`ITfTextInputProcessorEx::ActivateEx` 内部调用 `ITfTextInputProcessor::Activate`（同一份逻辑，Ex 版多记 `m_dwActivateFlags`）。两者都必须安全（部分宿主只调旧入口）。

### 2.3 中英状态存储（Q-4）

- 状态存放在 **TIP 实例成员** `m_bChineseMode`（= 一个线程的输入会话粒度），`Activate` 时置 `true`。
- 同时镜像到 TSF compartment：`ITfCompartmentMgr::GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE)`（线程管理器上取），值为 `VT_I4`：`1`=中文态，`0`=英文态。写 compartment 后语言栏图标状态与之一致；`ITfCompartmentEventSink::OnChange` 收到外部变更（如语言栏点击）时同步回 `m_bChineseMode`。
- `OnSetFocus`（切换文档/窗口，同线程）**不改**状态（F-07 要求会话内保持一致）。
- `Deactivate` 后状态不保留 → 切换应用回到中文态（Q-4 默认决策）。

### 2.4 按键处理（`ITfKeyEventSink`）

`OnTestKeyDown` 必须极快（每次按键都调）且**不得与 `OnKeyDown` 结论矛盾**。约定：`OnTestKeyDown` 返回 `TRUE` 表示"我要看这个键"；随后 `OnKeyDown` 返回 `TRUE` 表示吞掉，返回 `FALSE` 表示放行给宿主。

| 键 | 条件 | TestKeyDown | KeyDown 返回 | 行为 |
|---|---|---|---|---|
| `a`–`z` | 中文态 | TRUE | TRUE | 累积到编码串（超 `kMaxCodeLen=32` 丢弃超限字符，E-11） |
| `;` | 中文态 + 双拼 + 编码长度为奇数 + **`(末位键,';')` 构成合法音节** | TRUE | TRUE | 进入编码串，作为当前音节的 `ing` 韵母键（`m;`→`ming`、`n;`→`ning`、`j;`→`jing`） |
| `;` | 中文态 + 不进编码 + 编码非空 + **有候选可提交**（偶数长度 / 奇数但拼不出合法音节，如 `v;`） | TRUE | TRUE | **先提交高亮候选**（编码随之清空）→ 上屏全角 `；`；候选窗隐藏 |
| `;` | 中文态 + 不进编码 + 编码非空 + **无候选可提交**（如编码 `v` 一个字都没有） | TRUE | TRUE | **先清空编码**（`SetText(L"",0)` + `EndComposition` + `Hide()`）→ 再上屏全角 `；`；禁止"`；` 已上屏 + 编码仍留在 composition"的混合态 |
| `;` | 中文态 + 编码为空 | TRUE | TRUE | 直接上屏全角 `；`，不建 composition |
| `;` | 英文态 | FALSE | — | 半角 `;` 直通宿主 |
| `a`–`z` + Shift | 中文态 | FALSE | — | 放行；若编码非空先提交首候选，避免编码残留 |
| `a`–`z` | 英文态 | FALSE | — | 直通宿主，不产生 composition（P0-05） |
| `1`–`9` | 有候选 | TRUE | TRUE | 选中对应序号并上屏 |
| `0` / `1`–`9` | 无对应序号 | FALSE | — | 放行，不吞键（P0-31） |
| `Space` | 编码非空 + 有候选 | TRUE | TRUE | 上屏高亮候选（默认第 1 位） |
| `Space` | 编码非空 + 无候选 | TRUE | TRUE | 把原始编码作为正文上屏，不输入空格 |
| `Enter` | 编码非空 | TRUE | TRUE | 上屏高亮候选 |
| `Esc` | 编码非空 | TRUE | TRUE | 取消：删编码、EndComposition、隐藏窗、不上屏 |
| `Backspace` | 编码非空 | TRUE | TRUE | 删末位并刷新候选；删空后隐藏候选窗（E-12） |
| `Backspace` | 编码为空 | FALSE | — | 放行给宿主（P0-31） |
| `PageUp/PageDown`、`↑/↓` | 有候选 | TRUE | TRUE | 翻页；首页 PageUp / 末页 PageDown 不越界 |
| `←/→` | 有候选 | TRUE | TRUE | 移动高亮候选 |
| 标点符号 | 中文态 | TRUE | TRUE | 有编码先提交首候选，再上屏全角映射结果（Q-1） |
| 标点符号 | 英文态 | FALSE | — | 半角直通 |
| `Shift` | 全程 | TRUE | FALSE | 只观察：按下记 `m_shiftDownTick`；`OnTestKeyUp` 对待决 Shift 返回 TRUE 以确保收到抬起；若未与任何其他键同按且持续 < 1000 ms → 切换中英；切换不上屏（P0-04） |
| 其他（功能键、组合键） | — | FALSE | — | 放行 |

补充规则：
1. **Shift 判定"无其他键参与"**：Shift 按下期间收到任何其他 `OnKeyDown` → 置 `m_shiftDirty=true`，抬起时即使满足时长也不切换。用 `GetAsyncKeyState` 扫一遍常按修饰键作为双保险（防宿主吞掉某些键的 sink 回调）。
2. **修饰键保护**：`Ctrl`/`Alt`/`Win` 处于按下状态时，除 Shift 外的所有键一律放行（不进入候选流程），避免破坏宿主快捷键。
3. 中文态下 `Enter` 在"编码空"时放行（不吞回车）。
4. 标点全角映射表为编译期常量，集合固定为 Q-1 所列常用集；设置面板只允许整体开关全角化，不允许编辑映射。
5. **分号规则（裁决 A6，2026-11-27；PRD v1.2 §5.2 与本条字面一致，本节为唯一实现口径）**：
   `;` 是搜狗双拼 `ing` 的韵母键（见 4.6），但**只有一个入口进编码**：**编码长度为奇数 且 `(末位键,';')` 构成合法音节**。穷尽分支如下（与上表逐行对应）：

   > **计数约定（两文档统一，勿各自数）**：中文态 4 支 + 英文态 1 支 = **五个分支**，编号与 PRD v1.2 §5.2 表行一一对应。
   > **术语「其余情形」**（PRD §5.2 定义，本节同义）：**偶数长度 或 奇数但拼不成合法音节**——表里因此不必为这两者各写一行。

   | # | 情形 | 判定 | 行为 |
   |---|---|---|---|
   | 1 | 中文态 + 编码长度为奇数 + `(末位键,';')` 合法 | 进编码 | 作为当前音节 `ing` 韵母键（`m;`→`ming`、`n;`→`ning`、`j;`→`jing`…） |
   | 2 | 中文态 + 其余 + 编码非空 + 有候选 | 标点 | 提交高亮候选（编码随之清空）→ 上屏 `；` |
   | 3 | 中文态 + 其余 + 编码非空 + **无候选可提交** | 标点 | **先清空编码**（`EndComposition` + `Hide`）→ 上屏 `；` |
   | 4 | 中文态 + 编码为空 | 标点 | 直接上屏 `；`，不建 composition |
   | 5 | 英文态 | 直通 | 半角 `;` 交给宿主 |

   要点（每条都是可判定缺陷判据）：
   - **不吞键**：`;` 最终要么成为编码末字符，要么变成屏上一个 `；`；不存在"按了没反应"的第三种结果（P0-31 第 1 项）。
   - **不污染编码**：分支 2/3 必须把"提交或清空编码"与"上屏 `；`"放在**同一次同步编辑会话**内完成（2.5 第 3 条），会话结束后编码串必为空。**分支 3 是复查阶段（PM）补的第 4 种状态**——只上屏不清理，会留下"空候选窗 + 已上屏 `；`"的混合态，比吞键更隐蔽。
   - **判定必须 O(1)**：`(末位键,';')` 的合法性直接查 `SchemeTables::ShuangpinFinalOk(key)`（`scheme.bin` 的 `ShuangpinTable` 中该键是否在 `FinalIdx` 维存在非零项），**禁止**在 `OnTestKeyDown` 里拼接 `末位键 + ';'` 字符串再交给解码器校验——该函数每次按键都调，不得发生堆分配（3.4 性能预算）。
   - 代码中**不出现 `ing=;` 之类键位字面量**（4.6），判定所需信息全部来自 `scheme.bin`。
   - **分支 1 的候选语义（裁决 D12，2026-11-27，QA 提出）**：`;` 进编码后，编码串含 `;`，**双拼路**解出 `…ing`，**全拼路整路作废**（`;` 不是 `a-z`，见 16.5）。因此 `min`（3 个候选）+ `;` → `min;` = `mi`+`ning` = `mining` → **0 候选**。这是**双拼语义的真实结果，不是缺陷**：
     - 用户按的 `;` **不丢**——它以原样显示在 composition 里（§2.5 第 1 条：composition 显示原始键串）；
     - **一次 Backspace 即回到 `min`**，候选立刻恢复（E-12 空白态是可逆的）；
     - 与真实搜狗双拼一致（`;` 就是 `ing` 键）。
     **禁止**为了让"候选不消失"而在查询侧把 `;` 剥离成全拼字母（那会让 `min;` 继续显示 `min` 的候选，用户按空格提交「民」时 `;` 会被 `CommitVia` 一并清空——**静默吞键，且无法 Backspace 撤销**，因为文档已被改写）。详见 16.5 与 D12。
   - **歧义优先级原则（适用于所有"一个键既是编码又是标点"的情形）**：按键层无法判定用户意图时，**选"不改变文档、可 Backspace 撤销"的那一支**。因为误判成本不对称——误判为编码 = 屏上文本不变、1 次 Backspace 可复原；误判为标点 = 文本被改写（编码非空时还会先提交一个候选），只能靠宿主 Undo。据此，分支 1 **优先于**分支 2/3，且**不引入**"整串能否解码"这类需要查词库的条件（那会让 `Decide` 从纯函数退化为有 I/O，并让同一按键的结论随后续输入翻转）。
6. 编码串字符集：`a-z` + `'` + `;`；其中 `;` **仅在第 5 条分支 1 成立时**才可能出现在编码里（奇数字长 + 合法音节），其余情形一律不进入编码。

### 2.5 Composition 管理

`CompositionSession` 生命周期：`Idle → Composing → (Commit | Cancel) → Idle`。

1. 首个字符到达：`ITfContext::RequestEditSession(TF_ES_SYNC|TF_ES_READWRITE, ...)` → 在 `ITfEditSession::DoEditSession` 内：
   - 取 `ITfInsertAtSelection` → `InsertTextAtSelection(ec, TF_IAS_QUERYONLY, NULL, 0)` 得到插入点 `ITfRange`；
   - `ITfContextOwnerCompositionServices::StartComposition(ec, range, this, &m_composition)`；
     旧宿主未暴露扩展接口时回退到 `ITfContextComposition`。sink 必须是 TextService 的
     `ITfCompositionSink`，不能传 `NULL`。
   - `ITfRange::SetText(ec, 0, code, len)` 写入**原始按键串**（双拼不解码，用户看到的是自己敲的键）；
   - `ITfRange::SetGUID(ec, TF_GUID_DISPLAY_ATTRIBUTE, GUID_NA_DISPLAYATTRIBUTE)` 加下划线属性；
   - `ITfContextView::GetTextExt(ec, range, &rc, &clipped)` 取光标矩形（用于候选窗定位）。
2. 每次按键后：`SetText` 更新编码串 → 将文档选区折叠到 composition range 末尾 → 重新 `GetTextExt` → 刷新候选窗。选区必须随编码一起推进，不能依赖宿主自行处理。
3. 上屏：在**同一个同步编辑会话**内 `range->SetText(ec, 0, word, wordLen)`，再把文档选区克隆并折叠到该 range 的 `TF_ANCHOR_END`，随后 `m_composition->EndComposition(ec)`；最后 `ReleaseComposition`。这样"删编码 + 上屏词 + 光标落到词尾"在同一事务内完成，宿主 Undo 栈只留一步，普通输入不会落到刚上屏文本之前。
4. 取消：`range->SetText(ec, 0, L"", 0)` + `EndComposition`。
5. **编码不重复显示**：候选窗只画序号 + 词 + 翻页提示；模糊音/错拼候选不增加文字角标，绝不画编码（PRD 5.1）。
6. `OnCompositionTerminated`：无论何因（宿主、其他 TIP、文档关闭），一律 `Hide()` + 清空编码 + 置 `Idle`，不抛异常。
7. 编辑会话失败（`TF_E_...`、只读上下文）：回退为"无候选、不上屏"，记一条错误日志，不改宿主内容（N-10）。

### 2.6 双架构与注册方案

| 产物 | 说明 |
|---|---|
| `noadime-tsf-x86.dll` | 32 位，供 WOW64 宿主 |
| `noadime-tsf-x64.dll` | 64 位，供 64 位宿主 |
| `noadime-reg-x86.exe` / `noadime-reg-x64.exe` | 同一份源码两套构建；各自只处理**本位宽视图** |

**CLSID 策略：两套 DLL 共用同一个 `CLSID_NoadimeTip`**（不同视图下 `InprocServer32` 指向不同 DLL），**LanguageProfile GUID 也共用同一个**，从而在系统语言列表里只出现一个 NoAdIME 条目。

第一部分是 COM/TIP 注册表（D7；`{TIP}`=CLSID，`{PROF}`=Profile GUID，
`{LANG}=0x00000804`=zh-CN）：

| 注册表路径 | 值 | 视图 |
|---|---|---|
| `HKLM\SOFTWARE\Classes\CLSID\{TIP}\(默认)` | `"NoAdIME Text Service"` | 本进程视图 |
| `HKLM\SOFTWARE\Classes\CLSID\{TIP}\InprocServer32\(默认)` | DLL 绝对路径 | 本进程视图 |
| `…\InprocServer32\ThreadingModel` | `"Apartment"` | 本进程视图 |
| `HKLM\SOFTWARE\Microsoft\CTF\TIP\{TIP}\Category\Item\{GUID_TFCAT_TIP_KEYBOARD}\Enable` | `DWORD 1` | **两个视图都写** |
| `HKLM\SOFTWARE\Microsoft\CTF\TIP\{TIP}\Category\Item\{GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER}\Enable` | `DWORD 1` | **两个视图都写** |
| `HKLM\SOFTWARE\Microsoft\CTF\TIP\{TIP}\LanguageProfile\{LANG}\{PROF}\Description` | `"NoAdIME"`（REG_SZ） | 两个视图 |
| `…\LanguageProfile\{LANG}\{PROF}\IconFile` / `IconIndex` | `"<安装目录>\noadime.ico"` / `0` | 两个视图 |
| `…\LanguageProfile\{LANG}\{PROF}\Enable` | `DWORD 1` | 两个视图 |
| `HKLM\SOFTWARE\Microsoft\CTF\TIP\{TIP}\Enable` | `DWORD 1` | 两个视图 |

实现要点：
- 注册助手**按自身位宽决定视图**：x86 进程默认写 32 位视图（`Classes` 被 WOW64 重定向），x64 进程写 64 位视图；再对 `CTF\TIP` 子树用 `KEY_WOW64_32KEY|KEY_WOW64_64KEY` 显式写另一侧，保证两侧都完整。
- **幂等**：逐项写入前"先比较后写"，重复注册视为成功（`S_FALSE` 语义），避免反复安装累积差异。
- 失败即 `RegDeleteTreeW` 回滚自己刚建的子树，返回错误码（见 16.3）。
- 第二部分只由原生位宽助手执行（64 位系统为 x64，32 位系统为 x86）：
  1. `ITfCategoryMgr::RegisterCategory` 登记 keyboard / display attribute 类别；
  2. `ITfInputProcessorProfileMgr::RegisterProfile` 定义 zh-CN 语言 Profile；
  3. `ITfInputProcessorProfiles::EnableLanguageProfile(TRUE)` 启用当前用户；
  4. 在 `HKCU\Control Panel\International\User Profile\zh-Hans-CN` 写入
     `0804:{TIP}{PROF}=DWORD 1`，使其进入 Win10/11 实际使用的 `InputMethodTips`。
- **不能只写 HKLM 后广播**：`IsEnabledLanguageProfile` 可能已经返回成功，而语言条仍没有条目。
- 完成后 `SHChangeNotify(SHCNE_ASSOCCHANGED)` + `SendMessageTimeout(HWND_BROADCAST, WM_SETTINGCHANGE, ...)` 让语言栏刷新。
- **不写** `SortOrder`、`Preload`、`Assemblies`（UWP/AppContainer 才需要）；用户级只维护本 TIP 的 `InputMethodTips` 值。
- 验证：`noadime-reg verify` 同时检查双视图 CLSID、TIP、DLL、词库、Profile enabled 与当前用户 `InputMethodTips`；P0-43/P0-44 的干净机验收 + 32/64 双宿主加载（P0-36）。

### 2.7 编码串与显示属性

`GUID_NA_DISPLAYATTRIBUTE = {2E1B7A60-9C4B-4C0E-9E3B-1B5A6C0F7D11}`（项目自定义，须与注册项一致）。

| 属性项 | 值 |
|---|---|
| `tfguidAtom` | 由 `ITfCategoryMgr::GetGuidAtom` 运行时获取 |
| 文本颜色 | 未指定（用宿主默认文本色） |
| 下划线样式 | `TF_ATTR_UNDERLINE` 单实线 |
| 其他 | 不设背景色、不设粗体，保证在任意宿主主题下可读 |

---

## 3. 线程与稳定性

### 3.1 线程模型与锁策略

| 状态 | 归属 | 并发保护 |
|---|---|---|
| `m_bChineseMode`、编码串、候选列表、当前页/高亮、composition 指针 | TIP 实例（**单线程独占**） | 无需加锁；仅在该 TIP 的激活线程访问 |
| 词典快照 `shared_ptr<const DictSnapshot>` | 进程级 `EngineHost` 单例 | `std::mutex m_swap` 仅保护指针拷贝；查询方持 `shared_ptr` 后**完全无锁** |
| 短语表 `shared_ptr<const PhraseTable>` | 同上 | 同上（写时复制） |
| 用户词频 | `UserFreqStore`（进程级） | 内部 `std::mutex`（写路径）；读路径走"分块排序 + 二分"，读时持 `shared_lock` |
| 文件监听线程 | 每进程一条 | 只产生"通知"，实际重载在监听线程内完成（不占 UI 线程） |
| 日志 | 进程级 | `std::mutex` 串行化写盘；单行 `WriteFile` |

规则：
1. **不做"大锁"**。UI 线程上的热路径（查询）不获取任何可能被慢操作持有的锁。
2. `EngineHost::Snapshot()` 返回 `shared_ptr` 副本：一次 `mutex` 加锁 + 一次原子递增，典型 20 ns 级。
3. 换手：新建快照 → `lock_guard` → `m_dict = newSnap` → 解锁 → 老快照由最后一个 `shared_ptr` 析构时关闭 mmap（此时已无读者）。
4. 监听线程**不得**调用任何 TSF/UI API；只做 `shared_ptr` 换手 + `SetEvent` 通知 UI 线程（UI 线程在下次按键时自然看到新快照，无需主动刷新）。
5. 用户词频 flush 由计时器/空闲触发（`OnTipDeactivated` 或距上次写 > 3 s 的下一次 bump），单次整文件重写 ≤ 4 MB，在**独立的一次性线程**上做（`std::thread` + detach 语义用 `join` 版线程池替代：仅一个后台 worker，队列化请求）。

### 3.2 COM 边界异常兜底

```
#define NA_COM_GUARD_BEGIN  __try {
#define NA_COM_GUARD_END(defaultResult) \
    } __except (NaUnhandledExceptionFilter(GetExceptionInformation())) { \
        return (defaultResult); }
```

- 所有导出的 COM 方法（`QueryInterface`/`AddRef`/`Release` 之外）**必须**包在守卫内，且声明为 `noexcept`。
- `QueryInterface`/`AddRef`/`Release` 更危险（宿主在任何时刻调用），三项同样用守卫，异常时返回 `E_OUTOFMEMORY` / 让计数不变。
- 守卫内**不做** C++ 对象析构依赖：SEH `__except` 不展开 C++ 栈，故守卫内**不得**持有需要析构的 RAII 资源跨越潜在异常点。实践规则：守卫只包"薄层"，实际逻辑放到 `noexcept` 内部函数（内部函数内仍可用 RAII，异常在此层被 `try/catch(...)` 转成错误码后再返回壳层）。
- 两层结构：
  ```
  HRESULT OnKeyDownStub(...) noexcept   // 只做 SEH 外壳
      → HRESULT OnKeyDownImpl(...) noexcept(false) 内部允许 C++ 异常，最外层 catch(...) 转 HRESULT
  ```
  实际选用：**内层 `try/catch(...)` + 外层 `__try/__except`**（双层兜底，覆盖 SEH 型崩溃如 AV）。
- `NaUnhandledExceptionFilter`：`GetExceptionCode()` 白名单（只兜 `EXCEPTION_ACCESS_VIOLATION`、`EXCEPTION_INT_DIVIDE_BY_ZERO`、`EXCEPTION_STACK_OVERFLOW` 之外的可继续码），记一条日志（模块 + 行号 + 异常码，**不含任何用户输入**），然后返回 `EXCEPTION_EXECUTE_HANDLER`。
- `DllMain` 内只做"零工作量"初始化（保存 `HINSTANCE`、`DisableThreadLibraryCalls`），禁止加载文件、起线程、调 COM。
- **崩溃隔离**（P0-38）：DLL 崩溃不拖垮宿主的唯一可靠手段是"自己不出崩溃"。因此：（a）所有外部输入（词库文件、短语文件、注册表值、宿主回调参数）都做边界校验；（b）mmap 访问前校验 `off+len <= mapped_size`；（c）不用 `std::terminate` 路径（全部 `noexcept`），（d）`std::set_new_handler` 不装（保持默认返回 null，`nothrow` 分配失败走 E-13 空候选降级）。不做子进程沙箱（N-07 的语义是"不崩溃"，不是"隔离崩溃"）。

### 3.3 异步词库加载与热重载

- 冷启：`Activate` 只记录路径；**真正 mmap 在第一次按键的前置检查里**，做的是 `CreateFileW` + `CreateFileMappingW` + `MapViewOfFile` + 校验 128 字节头 —— 常数级（实测预计 < 2 ms），因此可以同步做，无需额外线程，也就能保证"首键即出候选"（冷启 < 100 ms）。
- 整文件 CRC32 校验放到后台 worker，失败仅记日志（E-04 降级：坏块区域按"无候选"处理，不阻塞输入）。
- 重载（导入/短语变更）：监听线程完成解析与换手；UI 线程无感知。
- 导入大词库时的内存峰值在**工具进程**（`noadime-dict.exe`）里，不在宿主进程里 —— 天然满足 P0-39（导入期间宿主零卡顿）。

### 3.4 内存预算（常驻 < 50 MB）

| 项 | 预算 |
|---|---|
| DLL 映像（x64）+ 系统 DLL | 3.5 MB |
| GDI+ / 字体 / 分层窗口表面（约 700×48×4 B ≈ 0.13 MB × 2 缓冲） | 1.5 MB |
| `scheme.bin` 全量常驻（音节/模糊/双拼/前缀同索引） | 0.2 MB |
| `main.dict` mmap 常驻热区（仅被访问的页） | 6–12 MB |
| `user.dict` mmap（若存在） | 1–4 MB |
| `userfreq.bin`（≤ 10 万条，约 4 MB 虚拟，RSS 取热区） | 1.5 MB |
| 短语表（≤ 5000 条） | 1 MB |
| 每 TIP 实例状态 + 候选池（45 × 词）+ 栈 | 0.3 MB/线程 |
| CRT 堆 + 碎片余量 | 8 MB |
| 合计（单宿主进程） | **约 25–33 MB** |

超出预警线（> 40 MB）时的降级顺序：① 缩小词典 mmap 视图（不做，只读按页即可）；② 短语表分文件按需；③ 日志缓冲区从 64 KB 降到 8 KB。

---

## 4. 词典引擎

### 4.1 构建管线

```
上游（不进仓库，按固定 commit 拉取）
  thirds/rime-ice/base.dict.yaml
  thirds/rime-ice/8105.dict.yaml
  thirds/rime-ice/others.dict.yaml
        │  scripts/fetch-dict.cmd（固定 commit + 每源 SHA256 与字节数强校验，D16）
        ▼
  noadime-dict build --sources data/dict/sources.txt \
                     --out build/dict/main.dict \
                     --target-bytes 20971520 --no-trim
        ├─ RimeYamlParser（同一套 parser 接口，与导入共用）
        ├─ 拼音合法性校验（分段必须完全消费字母，允许 `'` 与空格分隔）
        ├─ 三源合并 + 按（词 + 拼音）去重，同键取最高权重
        ├─ 同词多拼音：同一 word_id 进入多个 posting
        ├─ posting 内按权重降序
        ├─ scheme.bin 由 data/scheme/*.txt 编译（音节表/模糊映射/双拼表/前缀索引）
        └─ 体积**报告**（非硬门禁）：产物 > --target-bytes → 输出 W 级诊断 +
           写入 BUILD-NOTES.txt 的体积豁免说明；**永不自动裁剪词条**（--no-trim 强制）
```

`sources.txt` 记录三个源文件，每源**必须**包含（A2 补充要求，2026-11-27 PM 提出）：

| 字段 | 说明 |
|---|---|
| `url` | 上游仓库地址 |
| `commit` | **锁定的 commit SHA 或 tag**（禁止指向移动分支，如 `main`） |
| `path` | 仓库内文件路径 |
| `entry_baseline` | **该源在上游的条目数基线快照**（人工从上游文件统计并记录，随 sources.txt 一起提交） |
| `weight_scale` | 权重归一系数（见 16.5） |
| `license` | 许可证标识 |

`build` 在 `BUILD-NOTES.txt` 中写入：每源的实际编入条目数 / `entry_baseline` / 差值 / 归一系数 / 体积 / 构建时间 / commit SHA。
**零裁剪的证明方式（D18，分子口径写死）**：把本次 **`parsed`（parse 级条目数）** 与 `entry_baseline` 比对（而不是与「上一次构建」比对，也**不是**与 `entries` 比对）——只有基线锁定了，「没裁词」才是可证伪的。

> **为什么必须用 `parsed`**：`entry_baseline` 本身是**上游 parse 级快照**，同口径才可相减。`entries`（写进 `main.dict` 的条目数）比 baseline 天然少两块——① 跨源**完全相同行**的合并去重；② **一词多音共用一条词记录**（1 个 entry / 多个 posting）。实测 `entries` 550,643 vs baseline 552,813 = **−2,170**（−243 重复行 + −1,927 多音共记录），字面像「上游删词」，实为量纲错配。
>
> `BUILD-NOTES.txt` **四个数都要打**：`parsed` / `entries` / 唯一词数 / 唯一 (词,拼音) 数（实测 550,643 / 552,570，与 `diag` 逐位吻合），但**只有 `parsed` 参与 A2 判定**。

### 4.2 紧凑二进制格式 `main.dict` / `user.dict`

小端；所有节 4 字节对齐；偏移均为文件绝对偏移。

**Header（128 字节）**

| 偏移 | 类型 | 字段 | 说明 |
|---|---|---|---|
| 0 | u8[8] | `magic` | `"NOADDICT"` |
| 8 | u16 | `ver_major` | 1 |
| 10 | u16 | `ver_minor` | 0 |
| 12 | u32 | `header_size` | 128 |
| 16 | u32 | `flags` | bit0 词条池已去重；bit1 词条池启用共享后缀压缩；bit2 含多音词条 |
| 20 | u32 | `reserved0` | 0 |
| 24 | u64 | `file_size` | 全文件字节数 |
| 32 | u32 | `entry_count` | 词条（word）数 |
| 36 | u32 | `posting_count` | 词条-拼音对总数 ≥ entry_count |
| 40 | u32 | `key_count` | 不同拼音键数 |
| 44 | u32 | `slot_count` | 哈希槽数，2 的幂 |
| 48 | u32 | `word_pool_off` | 词条池（UTF-8，无终止符） |
| 52 | u32 | `word_pool_bytes` | |
| 56 | u32 | `word_len_off` | `u8[entry_count]` 每词字节长度（≤255） |
| 60 | u32 | `word_off_off` | `u32[entry_count]` 每词在池内偏移 |
| 64 | u32 | `weight_off` | `u32[entry_count]` 基础权重 |
| 68 | u32 | `posting_off` | posting 区起点 |
| 72 | u32 | `posting_bytes` | |
| 76 | u32 | `slot_off` | `u32[slot_count]` 哈希槽 |
| 80 | u32 | `key_pool_off` | 拼音键池（ASCII 小写字母，`\0` 结尾） |
| 84 | u32 | `key_pool_bytes` | |
| 88 | u32 | `build_time_unix` | 构建时间 |
| 92 | u32 | `source_flags` | 位掩码：bit0 base / bit1 8105 / bit2 others / bit3 用户导入 |
| 96 | u8[16] | `source_note` | 如 `"ice:base+8105+others"`，UTF-8 |
| 112 | u32 | `header_crc32` | 覆盖 0..111 |
| 116 | u32 | `reserved1` | 0 |
| 120 | u32 | `reserved2` | 0 |
| 124 | u32 | `reserved3` | 0 |

**Posting 块（紧随其后 `word_count` 个 u32）**

| 偏移 | 类型 | 字段 |
|---|---|---|
| +0 | u32 | `key_off`：拼音键在 key_pool 的偏移（`\0` 结尾） |
| +4 | u32 | `word_count` |
| +8 | u32 | `word_ids_off`：相对 `posting_off` 的偏移 |
| +12 | u32 | `flags`：bit0 已按权重降序；bit1 含多音 |

`slot[i]` = posting 块相对 `posting_off` 的偏移，`0` 表示空槽（因此 posting 区首个块从 16 开始，`0` 保留为"空"）。

**文件尾**：`u32 payload_crc32`，覆盖 `[128, file_size-4)`。

**单条成本（估算，用于体积预估与压缩收益评估）**

| 组成 | 字节/词条 |
|---|---|
| 词条池 UTF-8（均 2.5 汉字 ×3 B） | ≈ 7.5 |
| `word_len` | 1 |
| `word_off` | 4 |
| `weight` | 4 |
| posting 里的 `word_id` | 4 ×（拼音数，通常 1） |
| posting 头摊分（key_count≈0.6·entry） | ≈ 4.8 |
| 拼音键池摊分（均 8 字母 + 1） | ≈ 5.4 |
| 哈希槽摊分（0.78 × 4 B） | ≈ 3.1 |
| **合计** | **≈ 30–34 B/词条** |

→ 20 MB 为**体积目标值**，约可容纳 **60 万条**；rime-ice 三源预计 20–40 万条，产物 6–13 MB。
**体积不是硬门槛（裁决 A2，2026-11-27）**：三源全编入优先，构建工具永不裁剪词条；若实测产物或安装总体积超过 30 MB，只做"记录 + 豁免说明"，不裁 `others`。

### 4.3 查询路径（D11 + D24：默认双路解释，可受限停用一路）

```
输入编码（ASCII 小写，可能含 ' 与合法的 ;）
  ├─【路 A 全拼解释】Segmenter：最大匹配 + 备选分段（最多 4 种，供模糊扩展用）
  │      → 键 = 完整字母串本身（1 个，含末音节枚举补全）
  └─【路 B 双拼解释】ShuangpinDecoder：两键一组查 32×32 表 → 音节 → 拼成全拼字母串
        → 键 = 解码后的字母串（1 个，含末键补全枚举）
  → 两路键合并去重，各自标注 origin（FullPinyin / Shuangpin）
  → 对每个 Tier0 键：DictSnapshot::LookupExact(letters)
        main.dict 哈希探一次 + user.dict 哈希探一次（user.dict 不存在则跳过）
        两路共 2–3 次哈希；某一路解码失败则该路贡献 0 个键（不报错）
  → 每个 posting 取前 kScanPerKey=256 条 word_id
  → VariantGen 生成纠错变体（对**两路合并后的键集**统一生成，保证 P0-22 的一致性）
        Tier1 : 模糊音变体（≤16 个键）
        Tier2 : 错拼变体（≤24 个键，仅当 Tier0+1 结果 < 45 时生成）
  → 用户词频：UserFreqStore::LookupByCode(code_hash) → 该编码下用户选过的词（含文本+权重）
            直接并入 Tier0（可救出 base 排名 1500 之外的稀有词，满足 P0-23）
  → 短语：PhraseStore::Lookup(code) → 并入 Tier0
  → 合并去重（按词条 UTF-8 哈希）、分层稳定排序、截断 45 条
```

**排序键**：`(tier, -effWeight, origin, textHash)`。
- `tier` 是主键（精确恒在纠错之前，P0-21）；
- `effWeight` 是**真实信号**（用户/词库权重），必须优先于"解释来源"，否则双拼用户的高频词会被全拼解释的低权重词挤掉；
- `origin` **只在权重完全相等时**作为次序键（全拼解释优先），避免同一权重下出现不确定顺序（稳定可复现，便于测试）。

**为什么默认双路解释（D11）**：F-01 与 F-02 都应开箱可用。`nihao` 走全拼；`nihk` 走双拼；`mama` 两路重合去重。D24 允许用户关闭其中一路以消除不想要的候选，但配置文件会把“两路都关闭”收敛为全拼开启。

> **勘误（D14，2026-11-27，QA 实测发现）**：本节早期把 `xian` 举为"两路解出同一字母串"的例子，**错误**——`ShuangpinDecoder::Decode("xian") == NotShuangpin`。正确的"两路重合"样本只有 `ni`、`mama` 这类**2 键码**（每对键都构成合法音节且解出的字母串与原文相同）。`xian` 现作为**反例**保留：它说明"看起来像重叠"的编码可能只有一条路。

**误命中控制（对应 R10）**：
1. 双拼解释要求编码**长度为偶数**（或末尾只剩 1 键做补全枚举）且**每一对键都在表中构成合法音节**，否则整路作废——绝大多数全拼串因此天然不产生双拼候选。
2. **D4 把"错误解释"的成本压到接近零**：索引键是**整串字母**，不是分词音节。错误双拼解产出的字母串（如 `tang` → `ta`+`neng` = `taneng`）在词库里几乎不可能正好是一个整词条目 → 哈希落空 → posting 为空 → 该路**不产生任何候选**，候选列表天然干净。`tang/mang/lang/gang/bang/pang/dang/fang/yang/wang/zang/cang/sang/rang` 这一族"偶数长 + 以 `ng` 结尾"的音节全部属于这种情况。真正重合的只有"两路解出同一字母串"的 **2 键码**（`ni`、`mama`），那本就该合并、去重即完。**`xian` 不属此列**（见上勘误：零声母需 `O` 前缀，`(a,n)` 非法）。
3. 两路候选按 `effWeight` 合并，而非按"解释来源"分层，避免引入"哪路优先"的策略复杂度；`origin` 仅在权重相等时作次序键。
4. **不启用**"origin 前置优先级"兜底：它会让双拼用户的高频词被低权重全拼候选压住，收益为负。改用**可判定验收项**替代（AC-03/AC-04 附加判据）：抽 20 个高频全拼词（**必须含 `tang/mang/lang/yang/wang`**），**首屏前 3 位不得出现来自另一路解释的候选**，用例落 `tests/test_query.cpp`。

复杂度：正常一次按键 = 2–3 次哈希（两路 × {main, user.dict}）+ 1 次二分（用户词频）+ 若干次变体哈希。O(1)~O(log n)，词库放大 10 倍不影响按键路径（P0-42）。

### 4.4 内存映射与按需加载

- `MappedFile`：`CreateFileW(FILE_SHARE_READ|FILE_SHARE_DELETE)`（**必须允许 delete share**，否则导入无法原子替换运行中被映射的文件）→ `CreateFileMappingW(PAGE_READONLY)` → `MapViewOfFile(FILE_MAP_READ)`。
- 不做一次性 `memcpy`，全程指针直读；文件页由 OS 按需调入 → 常驻内存不随词库线性增长（P0-11）。
- 每次访问统一走 `Span<T>` 边界检查（`off + len <= bytes`），越界即视为损坏 → 该查询返回空（E-04）。
- 32 位进程地址空间：`main.dict` ≤ 20 MB + `user.dict` ≤ 20 MB，远低于 2 GB 限制，无需分段映射。

### 4.5 用户词频（Q-3：10 万条硬上限 + LRU，不全量载入）

独立文件 `data/userfreq.bin`，与词库完全解耦（F-30 升级不覆盖）。

```
Header(64B): magic "NOAUFREQ" | ver | entry_count | dir_count | dir_off | rec_off | text_off | text_bytes | crc32
Dir:      u32 dir_count; 每项 16B { u64 code_hash; u32 rec_off; u32 rec_count }  ← 按 code_hash 升序
Records:  每项 20B { u64 word_hash; u32 weight; u32 last_used; u32 text_off }   ← 块内按 weight 降序
TextPool: 词条 UTF-8 连续存放（长度由 word_hash 验证 + 1 字节长度前缀）
```

- `code_hash = FNV1a64(全拼字母串)`；`word_hash = FNV1a64(词条 UTF-8)`。
- 查询：对 `Dir` 二分 `code_hash` → 得到该编码下所有"用户选过的词"（含文本与权重）→ O(log d + k)。
- 提升（bump）：`weight += 1`（饱和度 `2^31-1`），`last_used = 单调递增计数`。命中已有记录则原地更新；未命中则追加。
- 落盘：延迟合并写（距上次写 > 3 s，或 `Deactivate` 时），在后台 worker 上**整文件重写为有序**（≤ 100k 条 → ≤ 4 MB，写临时文件 + `MoveFileEx(REPLACE_EXISTING)`）。
- 淘汰：`entry_count` 达 100 000 时，插入前按 `last_used` 取最小的 5% 批量淘汰（对 100k 记录一次全扫描 ≈ 数毫秒，仅在极少数插入时发生）。
- 损坏（E-05）：magic/ver/crc 任一不符 → 备份为 `userfreq.bin.corrupt-<时间戳>`，以空表继续（排序退化为默认权重），记日志。
- 与内置词库的一致性问题：词典升级后若某用户词已不在词库中，该记录仍保留（用户词频文件独立），查询时按"直接作为候选注入"处理，仍可上屏。

### 4.6 搜狗双拼键位表（权威来源与录入规范）

**裁决 A1（2026-11-27）**：键位以**搜狗官方公开页面**为准，不使用 rime-ice 的 `double_pinyin_sogou` 数据（后者仅可作交叉核对，不得复制）。

| 项 | 内容 |
|---|---|
| 来源 1 | `https://shouji.sogou.com/bangzhu.php?pid=5&cid=99` |
| 来源 2 | `https://pinyin.sogou.com/help.php?list=4&q=2` |
| 访问日期 | 2026-11-27 |
| 落库位置 | `data/scheme/shuangpin-sogou.txt`（源）→ 构建期编译为 `scheme.bin::ShuangpinTable`（32×32 `u16` 表） |
| 代码约束 | 代码中**不出现任何键位字面量**；表只从 `scheme.bin` 读 |

**声母键**

| 声母 | 键 | 声母 | 键 | 声母 | 键 |
|---|---|---|---|---|---|
| `ch` | `I` | `sh` | `U` | `zh` | `V` |
| 其余单字母声母（`b p m f d t n l g k h j q x r z c s y w`） | 同名键 | — | — | — | — |

**韵母键**

| 韵母 | 键 | 韵母 | 键 | 韵母 | 键 | 韵母 | 键 |
|---|---|---|---|---|---|---|---|
| `a` | `A` | `ai` | `L` | `an` | `J` | `ang` | `H` |
| `ao` | `K` | `e` | `E` | `ei` | `Z` | `en` | `F` |
| `eng` | `G` | `er` | `R` | `i` | `I` | `ia` | `W` |
| `ian` | `M` | `iang` | `D` | `iao` | `C` | `ie` | `X` |
| `in` | `N` | `ing` | `;` | `iong` | `S` | `iu` | `Q` |
| `o` | `O` | `ong` | `S` | `ou` | `B` | `u` | `U` |
| `ua` | `W` | `uai` | `Y` | `uan` | `R` | `uang` | `D` |
| `ue` | `T` | `ui` | `V` | `un` | `P` | `uo` | `O` |
| `v` | `Y` | `ve` | `T` | — | — | — | — |

**零声母（无声母音节）双键规则**

| 音节 | 双拼 | 音节 | 双拼 | 音节 | 双拼 |
|---|---|---|---|---|---|
| `a` | `OA` | `ai` | `OL` | `an` | `OJ` |
| `ang` | `OH` | `ao` | `OK` | `e` | `OE` |
| `ei` | `OZ` | `en` | `OF` | `eng` | `OG` |
| `er` | `OR` | `o` | `OO` | `ou` | `OB` |

**对设计的影响与实现要求**

1. `ShuangpinTable` 是 32×32（`a`–`z` + `;`，共 27×27 有效，表按 32 对齐）的 `u16 syllId` 矩阵：`(键1, 键2) → 音节`。上面三张表在**构建期**被展开成矩阵，展开结果对"非法的键组合"填 0。
2. 键位包含 **`;`（分号）** 作为 `ing` 的韵母键 → 按键规则见 **2.4 第 5 条（A6）**：**仅当「编码长度为奇数 且 `(末位键,';')` 能构成合法音节」时**拦截并计入编码串；其余情况（偶数长度 / 奇数但拼不出合法音节 / 编码为空）在中文标点开启时上屏全角 `；`。判定用 `SchemeTables::ShuangpinFinalOk(key)` O(1) 查本表，**不得在按键路径上拼串走解码器**。D24 的双拼启用是全局查询设置，不引入逐键“当前双拼态”分支。
3. `ong` 与 `iong` 同为 `S`，`ui` 与 `v`… 等同键情况由"键1 区分声母"自然消解，矩阵天然可表达多对一。
4. 门禁：`tests/test_shuangpin.cpp` 维护 **40 组词→双拼编码对照**（`tests/data/shuangpin-pairs.txt`）。文件与用例必须满足 PM 给定的复核判据：
   - 文件头含两个来源 URL + 访问日期 `2026-11-27`；
   - 覆盖度：单声母+单韵母 ≥5 组、`zh/ch/sh` 各 ≥3 组、`ing`（`;`）≥3 组、零声母 **12 例齐全**、≥3 音节词 ≥5 组；
   - 每行可被 test 直接解析（字段分隔与注释风格与 7.1 一致）；
   - 每组**标注推导过程**（声母键 + 韵母键拼接），便于 QA 复跑时自查而不盲信；
   - 不接受与 rime-ice `double_pinyin_sogou` 完全一致的批量痕迹；与官方表冲突时以上表为准并记差异条目。
   **由 PM 逐条复核并签字**（T02-S3 的 DoD 显式步骤，见 15 节）。
5. 交叉核对（可选、不入库）：rime-ice 的 `double_pinyin_sogou` 配置仅用于比对差异；若发现与上表冲突，**以上表为准**并记录差异条目。

### 4.7 词源文件格式契约（TAB 与空格的语义边界）

> **本节的存在理由（D13，2026-11-27）**：`SplitEntryLine` 曾按"任意空白"切字段，而 Rime 词典的**字段边界是 TAB**、拼音列内部的空格是**音节边界**。两者混为一谈 → rime-ice 三源所有多音节词条解析失败 → `main.dict` 无法产出（构建阻塞）。格式契约必须写在文档里，**不能只活在解析器代码里**。

**唯一规则（全项目一致，含 `custom_phrases.txt` 与 7.1 短语文件）**

- **字段分隔符 = TAB（`\t`）**；
- **空格 = 内容语义**（拼音列里的音节边界、词内的字间分隔），**永远不作为字段分隔符**；
- 因此"用空格对齐的词库"**不再被容忍**：必须**显式报错**，不得猜测或自动纠正。

| 格式 | 识别（`CanHandle`） | 词条区范围 | 行语法 |
|---|---|---|---|
| `RimeYamlParser` | 扩展名 `.yaml`/`.yml` + 头部嗅探首个非空非注释行为 `---` | 头部元信息以 `...` 为界；`...` **之后**为词条区（`...` 之前一律跳过，**不做 YAML 解析**） | `词<TAB>拼音[<TAB>权重]` |
| `PlainTextParser` | 扩展名 `.txt` | 全文件 | `词<TAB>拼音[<TAB>权重]` |

**逐项规则（可判定；违反即整批拒绝并报 `行:列`，E-01/E-02）**

| # | 项 | 规则 |
|---|---|---|
| 1 | 字段分隔 | **单个 TAB**。行内 TAB 数 = 1（**2 列合法**：`词<TAB>拼音`）或 2（3 列：`词<TAB>拼音<TAB>权重`）；≥3 个 TAB（≥4 列）→ 拒。<br>**注意**：2 列是**合法格式**（`others.dict.yaml` 以 2 列为主），不得「为了统一」而对 2 列报错——要拒的是「裸空格当分隔」（第 2 条），不是列数（见 `DECISIONS.md` 附录 5.1） |
| 2 | 空格哨兵 | 行内含空格但**不含任何 TAB** → 拒。错误文案固定：`疑似以空格分隔字段：本格式要求 TAB 分隔字段、拼音内空格表示音节边界` |
| 3 | 拼音列 | 归一顺序：去声调数字（`0-5` 后缀）→ `'` 视为音节边界 → **空格视为音节边界** → 折叠成无分隔字母串 → 交音节表**完全分段**校验（必须被完整消费）。**拼音列不得含 `;`**（键位不进词库）、不得含大写、不得含全角字符 |
| 4 | 词列 | UTF-8，去首尾空白后非空，≤ 255 字节；**不得含 TAB**（否则列数错位）；**允许词内空格**（如「比 特」） |
| 5 | 权重列 | 可选；**缺省 = `0`**（"未指定"，由 `sources.txt` 的 `weight_scale` 归一；`BUILD-NOTES.txt` 记录"无权重条目数"）。存在时须为纯十进制 `0 … 4,000,000,000` |
| 6 | 注释 | **行首**（允许前导空白）`#` 为注释；**行内 `#` 是字面内容**，不剥离（Rime 词条里可能出现） |
| 7 | 空行 | 跳过，不计入条目数 |
| 8 | 换行/BOM | CRLF 与 LF 均可；UTF-8 BOM 仅在文件首字节时容忍 |
| 9 | `entry_baseline` 口径 | = 词条区中**通过第 1~7 条的行数**（"格式合法的条目数"）。`sources.txt` 的基线与本次统计**必须同口径**，否则"零裁剪"（A2）不可证伪 |

**正例 / 反例（反例三条必须进 `tests/data/bad/`）**

```
# 正例（Rime 词条区；拼音内空格 = 音节边界）
你好	ni hao	100
西安	xi an

# 反例 1：裸空格当字段分隔 → 拒（第 2 条，不得猜）
你好 ni hao 100

# 反例 2：4 列 → 拒（第 1 条）
你好	ni hao	100	extra

# 反例 3：拼音列含键位符 → 拒（第 3 条）
你好	ni h;o	100
```

**实现一致性要求**：`SplitEntryLine` 只允许以 `find('\t')` 切分，**禁止**用 `isspace` / `strtok` / 正则 `\s+` 切字段；`tests/test_import.cpp` 至少覆盖三例——裸空格行被拒、TAB 行被接受、拼音内空格被折叠为音节边界。**同类问题不许再出现第三次**：任何"字段分隔符"的新解析器都必须先在本节登记。

---

## 5. 智能纠错

### 5.1 分层与硬排序

候选严格按 `(tier, -effWeight, origin, textHash)` 排序，**tier 是主键** → 精确候选恒在纠错候选之前（P0-21，硬排序，词频不能跨越）。

| Tier | 来源 | 视觉标记 |
|---|---|---|
| 0 | 精确键（**全拼解释 + 双拼解释两路**，见 4.3/D11）+ 用户词 + 短语 | 无 |
| 1 | 模糊音变体 | 无，依靠精确优先排序和高亮 |
| 2 | 错拼变体（颠倒/漏/多） | 无，依靠精确优先排序和高亮 |

- `origin ∈ {Phrase, FullPinyin, Shuangpin}`：**只作 `effWeight` 完全相等时的次序键**（Phrase > FullPinyin > Shuangpin），保证排序稳定可复现、便于单测断言，不构成"解释优先级"策略。
- 用户词与短语的 `effWeight` 通常显著高于基础词条，自然排前；不为它们单独设层。

### 5.2 固定 7 组模糊音（P0-19，映射固定、整体可开关）

| 组 | 规则 | 作用层 |
|---|---|---|
| G1 | `zh ↔ z` | 声母 |
| G2 | `ch ↔ c` | 声母 |
| G3 | `sh ↔ s` | 声母 |
| G4 | `n ↔ l` | 声母 |
| G5 | `in ↔ ing` | 韵母 |
| G6 | `en ↔ eng` | 韵母 |
| G7 | `an ↔ ang` | 韵母 |

实现方式**不是**运行时字符串替换，而是**构建期生成映射表** `scheme.bin::FuzzyMap`：
- 构建期把音节表（**415** 个合法音节，含 3 个口/方言例外，见 D17）拆成（声母, 韵母）二元组（拆解表 `data/scheme/syllable-split.txt`，长音节优先：`zhuang = zh + uang`）。
- 对每个音节，按 7 组规则各生成一个替换音节（若替换后仍是合法音节），得 `syll_id → 备选 syll_id[≤3]`。
- 由此 `an/ang` 规则自动覆盖 `ian/iang`、`uan/uang`（这是用户的真实预期：`xian ↔ xiang`），而无需额外规则。

运行时：先对输入做分段，逐个音节取备选组合（笛卡尔积，**上限 16 个键**），拼回字母串后走同一 `LookupExact`。所有变体只在 Tier 1。

### 5.3 常见错拼容错（P0-20）

作用于"字母串"层（分段无关），仅在 Tier 0+1 结果不足 45 条时生成，且**只对最后 1–2 个音节区域**操作（现实中错拼集中在尾部）：

| 类型 | 生成规则 | 上限 |
|---|---|---|
| 相邻颠倒 | 对末 8 个字符内的相邻对交换 | 7 |
| 漏字母 | 删除末 6 个字符中任一字母（结果长度 ≥ 2） | 6 |
| 多字母 | 在末位插入一个字母；插入字母集按"能构成合法音节首字母"过滤（用 `syllable_prefix` 索引反查），避免 26 倍爆炸 | 12 |

三重误纠控制：（a）总变体硬上限 24；（b）变体长度差 ≤ 1；（c）生成的键必须先通过"音节可完全分段"校验，否则丢弃（避免把 `nihao` 纠成 `nihoa` 这种死键）。

### 5.4 双拼纠错一致性（P0-22）

双拼按键（含 `;` 键，键位见 4.6）→ `ShuangpinDecoder` 解码为全拼字母串 → 之后**与全拼输入完全同一条代码路径**，因此同一词的双拼/全拼纠错结果集合必然一致（同一个 key 生成器）。唯一的差异是"末音节部分输入"的补全枚举（双拼枚举第二键的 27 种合法键，全拼枚举音节后缀），两者产出的键集合定义相同。

### 5.5 性能

| 场景 | 键数 | 估算耗时 |
|---|---|---|
| 完整输入命中 | 1–2 | < 5 µs |
| 末音节部分输入 | ≤ 26 补全 + 2 | ≈ 30 µs |
| 补全 + 模糊 | ≤ 26 × 16（实际键去重后通常 < 60） | ≈ 120 µs |
| 补全 + 模糊 + 错拼 | ≤ +24 | ≈ 180 µs |
| 每次 posting 扫描 + 用户词频 + 排序 | 256 × 常数 | ≈ 250 µs |
| **按键到候选窗显示合计（含 UI 绘制 ≈ 1.5 ms）** | | **P95 预计 3–6 ms** |

远低于 30 ms 预算；剩余预算留给宿主 `GetTextExt` 与窗口呈现。

---

## 6. 词库导入

### 6.1 统一解析器接口（F-21 / P2-01）

```cpp
namespace noadime::dict {

struct RawEntry {                 // 解析产物，尚未校验
    std::string word;             // UTF-8，已去首尾空白
    std::string pinyin;           // 已去声调数字、已折叠空格为 ''
    uint32_t    weight;
    uint32_t    source_line;      // 1-based，用于错误定位
};

struct ParseOutcome {
    std::vector<RawEntry> entries;
    std::vector<ParseError> errors;   // {line, column, code, detail}
    bool truncated_by_limit = false;  // 超过 200 万条
};

class IDictParser {
public:
    virtual ~IDictParser() = default;
    virtual const char* Name() const noexcept = 0;
    virtual bool CanHandle(const std::wstring& path,
                           std::string_view head) const noexcept = 0;  // 扩展名 + 头部嗅探
    virtual ParseOutcome Parse(const ParseContext& ctx) const = 0;      // ctx 提供流式读取与取消点
};

class ParserRegistry {
public:
    static ParserRegistry& Instance() noexcept;
    void Register(std::unique_ptr<IDictParser> p);          // P2-01 文档化的注册点
    const IDictParser* Pick(const std::wstring& path, std::string_view head) const noexcept;
    // 内置实现：PlainTextParser(".txt")、RimeYamlParser(".yaml"/".yml")
    // .scel 显式拒绝：返回 ErrorCode::UnsupportedFormat 并提示「暂不支持」
};

}
```

扩展点说明文档落 `docs/dict-format.md`（P2-01 交付物）；**不新增任何格式实现**。

### 6.2 校验（F-17，三层 + 定位）

| 层 | 规则 | 失败处理 |
|---|---|---|
| 编码 | 合法 UTF-8（容忍 BOM；非法序列/非法码点/超长词 > 255 字节 → 拒） | 整批拒绝，报首个 `行:列` |
| 格式 | **字段分隔符只有 TAB**（见 **4.7 词源文件格式契约**）：三列 `词<TAB>拼音[<TAB>权重]`；拼音列内的**空格是音节边界**、`'` 是音节边界，二者都不切字段；行首 `#` 为注释，空行跳过；Rime YAML 仅取 `...` 之后的 `词<TAB>拼音[<TAB>权重]` 区。**行内含空格但不含 TAB → 拒**（不猜） | 同上，报 `行:列` + 固定文案 |
| 拼音 | 仅 `a-z` + `'` + 空格分隔 + 可选声调数字 `0-5` 后缀（解析时剥离）；必须能被音节表**完全分段** | 报"未识别音节 + 行号"（P1-02 同源诊断） |
| 权重 | 纯十进制非负整数，`0 ≤ w ≤ 4,000,000,000` | 越界/非数 → 拒 |

任何一条非法 → **整批拒绝，不部分写入**（E-01/E-02）；退出码非 0。

### 6.3 事务流水线（F-19/F-20，P0-17）

```
tools\import-dict.cmd "X:\team.dict.yaml"
  → noadime-dict.exe import "…" [--yes]
 [1] 预检：文件存在/可读；扩展名分派；.scel → 退出码 3；文件大小 > 100 MB → 退出码 5
 [2] 解析：流式读取，条目数 > 2,000,000 → 截断标记 → 退出码 6（整批拒绝，不分块导入，Q-6）
 [3] 校验：三层校验；失败 → 打印 首个错误 + 分类型计数；退出码 7/8/9
 [4] 去重合并：
       载入 main.dict 的 (词, 拼音) 键集：遍历 posting 区（key_pool 里的键 + 该 posting 的 word_ids）
       反推出全部 (letters, word) 对，求 FNV64 入开放寻址表（约 0.6·entry × 16 B）
       载入现有 user.dict 的键集（同上）
       本批去重：同 (词, 拼音) 取最高权重；词不同拼音保留为多条
       统计：新增 / 更新（同键权重更高）/ 跳过（已存在且权重不更高）/ 拒绝
 [5] 预览：打印四类计数 + 首条错误位置 → 等待 stdin 确认（--yes 跳过；
       非交互环境且无 --yes → 退出码 4）
 [6] 编译：写入 <dataRoot>\dict\.tmp-<pid>-<rand>\user.dict，写完后
       以只读方式打开并做自检（magic/version/crc/抽样 32 次查询回读）→ 失败退出码 10
 [7] 原子替换：MoveFileExW(tmp, <dataRoot>\dict\user.dict, MOVEFILE_REPLACE_EXISTING)
       同卷保证原子；失败 → 退出码 11，tmp 清理，旧文件不变
 [8] 通知：SetEvent(Global\NoAdIME.Reload) → 运行中的各宿主进程监听线程立即重载
 [9] 清理：删除空 tmp 目录；退出码 0
```

失败回滚边界：`[1]~[6]` 全程只写临时目录，正式文件与用户词频**零改动**（P0-17）；`[7]` 是唯一可能改变正式文件的点，且为单次原子操作。在第 6 步强杀进程 → 残留 `.tmp-*` 目录，下一次 import 启动时清理（E-03）。

### 6.4 `tools/import-dict.cmd`（拖放入口，Q-2）

```bat
@echo off
setlocal
set "DICT_EXE=%~dp0noadime-dict.exe"
if "%~1"=="" ( echo 用法：把词库文件拖到本脚本上 & pause & exit /b 1 )
"%DICT_EXE%" import "%~1"
echo.
echo 退出码：%ERRORLEVEL%
pause
```

---

## 7. 自定义短语

### 7.1 文件格式

`<dataRoot>\data\custom_phrases.txt`（UTF-8，可带 BOM）

```
# 每行：短语<TAB>编码<TAB>权重
# 编码为全拼字母（a-z），可用 ' 分隔音节；双拼输入会自动解码后匹配
公司邮箱	noadimeyouxiang	90000
免责声明	gongshengming	80000
你好	nihao	70000
```

规则（U4 采纳 + 2026-11-27 PM 复核补充 3 条）：

1. `#`/`//` 起头为注释；空行忽略。
2. **分隔符严格为 TAB**（连续多个 TAB 视为一个分隔符）。**短语文本内不得含 TAB**——含 TAB 会被解析成 4 列而报"列数不符"，整文件拒绝（已明写，避免用户用空格/TAB 对齐后不知为何失败）。
3. 三列缺失 / 权重非数或越界 / 编码非法（非 `a-z'`）→ **整文件拒绝**（保留上一份可用配置，不做行级部分生效；理由见 U4）。
4. **同一编码多行（不同短语）合法**：`yx` 下挂「邮箱 / 也许 / 优先…」是正常需求，按权重降序排列后同时出候选。
5. **同一 `(短语, 编码)` 组合重复出现：last-wins**（后出现者覆盖前者，取后者权重），**不判错误**。

### 7.2 热重载（F-33，≤ 2 s）

```
FileWatcher（每宿主进程 1 条线程，ReadDirectoryChangesW 监听 <dataRoot>\data 与 <dataRoot>\dict）
  ├─ 命中 custom_phrases.txt → 防抖 300 ms → 重新解析
  │     ├─ 成功 → 构造新 PhraseTable → EngineHost 原子换手 → 日志 I 级"phrases reloaded, n=…"
  │     └─ 失败 → 丢弃新表，保留旧表 → 日志 E 级"phrases error 文件:行:原因"（P1-04）
  ├─ 命中 user.dict / main.dict → 防抖 300 ms → 重新 mmap + 换手（导入后生效，P0-17）
  └─ 命名事件 Global\NoAdIME.Reload 被 Set → 立即执行上述重载（不等文件系统通知）
```

- 防抖 300 ms + 解析耗时（≤ 5000 行 → < 5 ms）→ 端到端延迟远小于 2 s。
- 换手是 `shared_ptr` 指针替换，查询侧零锁；新增/修改/删除三类变更天然生效（整表替换）。
- 若非交互宿主的权限读不到文件 → 保留旧表，仅日志（E-06）。

### 7.3 与查询的融合

短语命中走 `Tier 0`：`PhraseTable` 内部为 `code(letters) → vector<{text, weight}>`（`unordered_map`，构建时按权重降序）。查询时把命中的短语直接并入 Tier 0 参与权重排序——通常短语权重给得很高，自然排在最前。

---

## 8. 候选窗

### 8.1 技术选型（D6）

| 方案 | 取舍 |
|---|---|
| GDI + `SetWindowRgn` | 硬圆角、无阴影、无每像素 alpha，视觉与"圆角浮层"要求不符 |
| Direct2D + DXGI | 需处理设备丢失、与宿主 DPI 感知模式耦合、多一层复杂度；对 700×48 的静态画面是过度设计 |
| **GDI+ 绘到 32bpp ARGB DIB + `UpdateLayeredWindow`（选定）** | 每像素 alpha、圆角、阴影一次到位；`gdiplus.dll` 为 OS 自带系统组件（非第三方库，不违反 N-23/N-26）；无设备丢失概念；整幅重绘代价可忽略 |

窗口属性：`WS_POPUP`，扩展样式 `WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT(否)`。**永不** `SetForegroundWindow`/`SetFocus`/`SetCapture`，呈现统一用 `SetWindowPos(SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER)`，从而不抢宿主焦点、不进任务栏、不打断输入。

### 8.2 布局规格（版式固定，字号可配置）

| 项 | 值（@96 dpi，其他 DPI 按 U6 精确缩放 `MulDiv` 到整数像素） |
|---|---|
| 每页候选 | 9 |
| 最大页数 | 5（总计最多 45） |
| 排列 | 单行横向，候选间距 14 px，左右内边距 10 px，上下内边距 6 px |
| 单项 | `序号` + 4 px 间隔 + `词`；序号用次级色，词用正文色 |
| 序号 | `1`~`9` |
| 纠错标记 | **无**；不显示“纠”或其他文字角标，不占用候选宽度 |
| 翻页提示 | 行末 `‹ 3/5 ›`；第 1 页不画 `‹`，末页不画 `›`；仅 1 页时整块不画 |
| 编码 | **不画**（由宿主 composition 区显示） |
| 空白态 | 候选数 0 → 直接 `Hide()`（E-12） |
| 圆角 / 阴影 | 圆角 6 px，投影 2 px 偏移 + 8 px 模糊（一次性绘制，静态） |
| 字体 | `Microsoft YaHei UI`，默认 15 px，可在设置中选择 12–24 px；缺失回退 `Segoe UI` |
| 配色 | 背景 `#FFFFFFF2`、边框 `#D0D0D0`、正文 `#202020`、序号 `#808080`、高亮底 `#E8F0FE` |

配色仅在**系统高对比度开启时**替换为系统色（`COLOR_WINDOW`/`COLOR_WINDOWTEXT`/`COLOR_HIGHLIGHT`/`COLOR_HIGHLIGHTTEXT`），无开关（Q-5）。

### 8.3 渲染细节

- `LayeredSurface`：`CreateDIBSection` 32bpp premultiplied ARGB → `Gdiplus::Graphics` 绑定内存 DC → 绘制 → `UpdateLayeredWindow(hwnd, screenDC, &ptDst, &size, memDC, &ptSrc, 0, &blend, ULW_ALPHA)`。
- 文本抗锯齿：`Graphics::SetTextRenderingHint(TextRenderingHintAntiAliasGridFit)`（灰度 AA）。**不用 ClearType**：ClearType 依赖不透明背景做子像素混色，在带 alpha 的分层窗口上会出现彩边，是已知取舍（记入 8.5）。
- 每次数据变化重绘整幅（≤ 700×48 px ≈ 0.13 MB），估算 < 1.5 ms。
- 高亮候选绘制高亮底矩形；`1`~`9` 序号始终显示。

### 8.4 DPI 与多屏定位

**缩放策略（解释 U6，2026-11-27；PRD v1.2 §5.1/§7.2.1 已与本条字面一致）**：按 DPI 比例**精确缩放，缩放结果一律取整为整数设备像素**。

- 布局尺寸：`MulDiv(px, dpi, 96)`，结果**四舍五入到整数像素**（避免半像素导致模糊）。
- 字体：`-MulDiv(15, dpi, 96)`（负值 = 字符高度），由 GDI+ 按整数行高渲染。
- 100% → 15 px；125% → 19 px；**150% → 22 px**（15×1.5=22.5，取整为 22）；200% → 30 px。
- 圆角、内边距、间距同样按 `MulDiv` 缩放，最后统一对齐到设备像素网格。

> **口径已定案（2026-11-27，无需再裁决）**：早前"150% 采用整数倍缩放"与"150% 正文 ≥22 px"字面互斥（整数倍率下 150% 只能取 15 px），已提请主理人确认；PM 复核后于 PRD v1.2 采纳本设计——**保 ≥22 px，按 DPI 比例精确缩放并取整到整数设备像素**（"避免模糊"的真实手段是整数像素对齐，而非限制 1×/2× 倍率），并**删除 PRD 中"整数倍"字面**。两文档现已字面一致，实现按本段执行。
>
> **给 QA 的固定说法（同一段文字也写入 `manual-acceptance.md`）**：判据 ②③ 的区分很关键——灰度 AA 会让笔画边缘"略软"，这是已知取舍（不用 ClearType 换无彩边）；QA 若把"略软"判成失败，会反复打回正确实现。

```
定位优先级：
 ① ITfContextView::GetTextExt(ec, compositionRange) → RECT(屏幕坐标)   ← 主路径
 ② GetGUIThreadInfo(hostThreadId).rcCaret + ClientToScreen             ← 取不到 ① 时
 ③ 活动屏工作区右下角安全区（距边 16 px，窗口完全可见）                  ← 兜底
放置：x = caret.left（再按工作区左右边界夹紧），y = caret.bottom + 2
DPI：GetDpiForWindow(hostHwnd)（Win10 1607+）；每次 Show 重算；按上面 U6 规则精确缩放
夹紧：MonitorFromRect(rc, MONITOR_DEFAULTTONEAREST) + GetMonitorInfo → rcWork，
     超界则水平左移、垂直翻转到光标上方（caret.top - h - 2）
变更：WM_DISPLAYCHANGE / WM_SETTINGCHANGE / WM_DPICHANGED 触发"重算 + 单次重绘"，
     用一次 UpdateLayeredWindow 完成，中间不 ShowWindow → 无闪烁、无残影（P1-03）
```

**P0-34 / P1-03 可判定判据（收敛后，QA 按此执行，不再各判各的）**

| 编号 | 判据 | 测法 |
|---|---|---|
| ① | 候选窗相对光标定位偏差 **≤ 2 px** | 截图取光标矩形与窗体外框，量左上/下沿差值 |
| ② | 文字**无彩色边缘**（灰度 AA 允许边缘略软，**"略软"不算失败，"彩边"算失败**） | 200% 截图放大 4× 观察字形边缘是否出现红/蓝色边 |
| ③ | 150% 下正文等效字号 **≥ 22 px** | 量"序号"文字高度或取渲染日志中 `fontPx` |
| ④ | 100% / 150% / 200% × 单屏 / 多屏 × 跨屏拖拽，均**不越界且完整可见** | 每个组合截图 |
| ⑤ | 在 100%↔200% 之间拖屏 10 次，**无闪烁、无残影**（P1-03） | 录屏逐帧检查，中间不得出现半成品画面 |

### 8.5 已知取舍

- 无 ClearType（分层窗口 alpha 限制），150% DPI 下文字边缘略软但无彩边；若实测不可接受，回退方案：改用 `SetWindowRgn` 圆角 + 完全不透明背景（丧失阴影），此为 8.1 备选。
- 不做候选窗动画（无淡入），避免打断输入节奏与增加帧调度。

---

## 9. 数据与日志

### 9.1 目录判定（Q-7）

```
DllMain 只记录 HINSTANCE。
首次需要路径时（Activate 之后的第一次按键路径）执行一次，结果缓存于进程全局：
  installDir = GetModuleFileNameW(hInstance) 的父目录
  probe = installDir + "\data\.wtest"   → CreateFileW(GENERIC_WRITE) 成功并删除 → 可写
  dataRoot = 可写 ? installDir : %LOCALAPPDATA%\NoAdIME     （不做双路径合并）
  记日志 I 级："data root = <path> (fallback=%d)"
词典固定从 installDir\dict 读 main.dict / scheme.bin（只读，永远在安装目录）
user.dict 与 data\ 一起随 dataRoot 走（导入产物需要可写）
```

失败兜底：`%LOCALAPPDATA%` 也取不到（`SHGetKnownFolderPath` 失败）→ `%TEMP%\NoAdIME`；再失败 → 内存模式（不持久化，仅记日志）。

### 9.2 文件布局

```
<installDir>\
  noadime-tsf-x86.dll      32 位 TSF DLL
  noadime-tsf-x64.dll      64 位 TSF DLL
  noadime-dict.exe         词库工具（import / build / diag）
  noadime-reg-x86.exe      32 位注册助手
  noadime-reg-x64.exe      64 位注册助手
  noadime-settings.exe     设置程序（x86，兼容 32/64 位系统）
  noadime.ico              语言栏图标
  config\build.ver         安装版本号 + 组件清单（供卸载与升级判定）
  dict\
    main.dict              内置词库（只读）
    user.dict              用户导入词库（不存在则不加载）
    scheme.bin             音节/模糊/双拼/前缀索引
    BUILD-NOTES.txt        来源与许可证摘要（F-10）
  data\
    settings.ini           用户设置（UTF-8；卸载与其他用户数据同去同留）
    userfreq.bin           用户词频（可写；不可写则整体回退）
    custom_phrases.txt     自定义短语（首次安装若不存在则生成空模板）
    logs\noadime.log       错误日志，滚动上限 5 MB，保留 1 份 .1
  tools\import-dict.cmd    拖放入口
  LICENSE  LICENSES.md  README.md
  uninstall.exe
```

安装目录外唯一写入：注册表（见 2.6）。系统目录零 DLL（N-31）。

### 9.3 日志

| 项 | 规定 |
|---|---|
| 文件 | `<dataRoot>\data\logs\noadime.log`，滚动到 `.log.1`，单文件 5 MB 上限，总计 ≤ 10 MB（N-22） |
| 级别 | `E` 错误 / `W` 警告 / `I` 信息；发布默认只写 `E`，`I` 仅用于"数据根回退""重载成功""版本启动"等一次性事件（N-21 要求记录回退路径） |
| 行格式 | `[2026-11-27T12:00:00.123Z][E][query:142] code=8 msg=dict header crc mismatch` |
| 禁止项 | **绝不写入用户输入内容/编码串/候选词**（N-30）。为此 `Logger` 只接受 `ErrorCode` + 整型上下文 + 静态字符串；不提供 `printf("%s", 用户数据)` 形态的公共 API；短语/词库错误只写"文件:行:错误码"（P1-04 允许文件名与行号） |
| 并发 | 进程级 `std::mutex`，单行一次 `WriteFile`，`FILE_SHARE_READ` 打开以便用户查看 |
| Debug 构建 | 同时 `OutputDebugStringW` |

### 9.4 零联网核对

- 依赖库清单中无 `ws2_32`/`winhttp`/`wininet`/`dnsapi`/`urlmon`；`tools/ci/check-imports.cmd`（`dumpbin /imports` + `findstr`）在构建后自动核验，命中即构建失败（P0-52 的自动化门禁）。
- 代码评审红线：不使用 `WinINet`、`WinHTTP`、`WinSock`、`BITS`，不调用 `ShellExecute` 打开 URL。

---

## 10. 安装与卸载

### 10.1 技术选型（D8）

**NSIS 3.x（zlib/libpng 许可）**，理由：
1. 许可证为 zlib/libpng，与 GPL-3.0-only 完全兼容，无"安装包内含非自由许可组件"的解释成本（Inno Setup 的自定义许可则存在该解释成本）。
2. 单文件 EXE、无运行时依赖、支持简体中文 MUI2、支持自定义页面与脚本化回滚逻辑（本项目的分阶段安装在脚本层可控）。
3. 原生支持 `SetRegView`、`ExecWait`、`RMDir /r`、`Rename`（目录同卷原子改名）、静默模式与退出码透传。

安装包命名：`NoAdIME-<version>-setup.exe`；卸载器由 NSIS 生成 `uninstall.exe`。

### 10.2 路径校验（N-12/N-13）

拒绝规则（大小写不敏感、展开短名与符号链接后比较 `GetFullPathName` 结果）：
1. 盘符根目录（`D:\`）→ 拒绝（要求子目录）。
2. `%SystemRoot%`、`%SystemDrive%\Windows` 及其子目录。
3. `%ProgramFiles%`、`%ProgramFiles(x86)%`、`%ProgramW6432%` 及其子目录。
4. `%SystemDrive%\ProgramData`、`%SystemDrive%\Users`、`%SystemDrive%\PerfLogs`、`%SystemDrive%\Recovery`、回收站等系统保留路径。
5. 路径含 `..`、非法字符、长度 > 200 字符 → 拒绝。
6. 目标目录已存在且包含非 NoAdIME 文件（无 `config\build.ver`）→ 警告并要求确认"仍要安装到该目录"（避免覆盖用户数据）。

默认值：`D:\NoAdIME`；D 盘不存在则回退 `C:\NoAdIME`。

### 10.3 事务与回滚（N-15，P0-45）

```
[P] 预检：管理员权限（IsUserAnAdmin；否则提示"需要管理员权限"并退出码 22，P0-47）
         路径校验；磁盘剩余 ≥ 100 MB；检测既有安装（config\build.ver）
[S] 解包到 $INSTDIR\.staging\（只写新文件，不触碰既有文件）
[C1] 升级场景：Rename $INSTDIR\data → $INSTDIR\.keep-data
              Rename $INSTDIR\dict → $INSTDIR\.keep-dict
[C2] Rename 既有程序目录/文件 → $INSTDIR\.backup\（同卷；跨卷则 CopyFiles 后删）
[C3] 把 .staging\* 移到 $INSTDIR\ 顶层；若有 .keep-data 则移回 $INSTDIR\data
[R]  ExecWait "$INSTDIR\noadime-reg-x64.exe register --dir $INSTDIR" → 检查退出码
     （原生助手：双视图注册 + TSF Category/Profile + 当前用户 InputMethodTips）
     ExecWait "$INSTDIR\noadime-reg-x86.exe register --dir $INSTDIR" → 检查退出码
     （任一失败：两个都跑 unregister，跳到 [X]）
[V]  自检：两个 DLL 可被 LoadLibrary、词库非空、Profile enabled、当前用户
     InputMethodTips 含本 TIP（用 reg 助手的 verify 子命令）
[F]  成功：删 .staging / .backup / .keep-*，写 config\build.ver，SHChangeNotify
[X]  失败：unregister（x86+x64）→ 删新文件 → 从 .backup 还原旧文件 → 还原 .keep-data
          → 删除 .staging → 显示错误码 + "已回滚"结论（P1-05）→ 退出码 21
```

注入失败测试点（P0-45 验收）：在 `[R]` 的任一注册步注入失败、在 `[C3]` 制造复制失败、在 `[V]` 破坏 DLL —— 三种情况都必须恢复安装前状态。

### 10.4 卸载（N-16/N-17，P0-46）

```
1. 管理员权限检查（同上）
2. 独立卸载选项页（**一次性决定用户数据与安装文件夹 —— 裁决 A5 的加强版**）：
     - 保留（默认）→ 用户数据、安装文件夹和 `config\build.ver` 全部保留；程序与 TIP 注册移除，
       下次安装沿用保留的安装路径并自动恢复旧数据；
     - 全部删除 → 四项用户数据与整个安装文件夹递归删除。递归前校验 `config\build.ver`
       且拒绝盘符根、Windows、Program Files、ProgramData、Users 等受限路径；
     - `dict\main.dict`（内置词库）不属于用户数据，始终随程序移除；
     - **禁止状态**：不得出现"部分删除"（词频删了词库留 / 词库删了词频留 / 短语单独删）。
3. noadime-reg-x64.exe unregister → noadime-reg-x86.exe unregister（清双视图、TSF
   Category/Profile、当前用户 `InputMethodTips`；安装脚本另有同名值兜底删除）
4. 删除程序文件、`dict\main.dict`、`scheme.bin`、`tools\`、`uninstall.exe` 自身
5. 若选择保留：留下 `data\`、`dict\user.dict`、`config\build.ver` 与 `KEPT-DATA.txt`；
   若选择删除：调用安全递归删除并处理被宿主占用、需重启删除的残留
6. 保留分支只删除空目录；删除分支由受校验的整目录递归清理完成
7. 自检报告（P1-06）：逐项核对注册表键与文件清单，输出到控制台与 uninstall.log
8. SHChangeNotify + 广播 WM_SETTINGCHANGE；提示"语言列表项可能需要注销/重启后消失"
9. 打印卸载结论：注册表残留项数 / 文件残留数 / 是否保留用户数据
```

**验收口径（裁决 A3，2026-11-27）**：AC-12 / P0-46 的判定为 —

> **注销或重启后**，Windows 设置的语言/输入法列表中不再出现 NoAdIME，且（a）注册表 `HKLM\SOFTWARE\Classes\CLSID\{TIP}`、`HKLM\SOFTWARE\Microsoft\CTF\TIP\{TIP}`（含 WOW6432Node 视图）残留为 0，（b）选择删除时安装目录完全消失；选择保留时只允许留下 `data\`、`dict\user.dict`、`KEPT-DATA.txt` 与 `config\build.ver`，且不计入残留。

不要求"卸载即刻从列表消失"——语言栏/CTF 缓存属 Windows 行为，本项目不可控（见 17.1-R6）。QA 在 `docs/manual-acceptance.md` 中按此口径执行，并记录"卸载 → 注销 → 复查"三步证据。

**用户数据确认口径（裁决 A5，2026-11-27 主理人裁定 / PM 提报）**：N-17 原文只要求"删除用户词频前二次确认"，未提及导入词库 `user.dict`。本设计把**两者（及自定义短语）合并为同一次确认**：

| 对象 | 语义 | 是否用户数据 | 卸载处置 |
|---|---|---|---|
| `data\userfreq.bin` | **用户词频**（选词偏好，≤10 万条） | 是 | 随确认删除 / 保留 |
| `dict\user.dict` | **导入词库**（用户从内网等渠道导入的扩展词条） | 是 | 随确认删除 / 保留。**不是缓存，禁止当缓存直接删** |
| `data\custom_phrases.txt` | **自定义短语**（用户手写） | 是 | 随确认删除 / 保留 |
| `data\settings.ini` | **输入法设置**（字号、方案、纠错和行为开关） | 是 | 随确认删除 / 保留 |
| `dict\main.dict` | 内置词库（随安装包分发） | 否 | 随程序删除，不参与确认 |

这是 A5 的核心约束：**用户数据共用一次确认、同进同退**。D24 新增的 `settings.ini` 同样纳入。
- 对用户而言这些文件都是"我攒出来的东西"，分开问是骚扰，只问一次却漏一个是欺骗；
- 这是对 N-17 的**严格加强**（确认范围更大），不与需求冲突；
- 取消确认时全部保留，并在 `manual-acceptance.md` 的 AC-12 里逐项检查。

**`config\` 只许放程序数据（2026-11-27 新增约束）**：现在只有 `build.ver`（版本标记，同时用于"这是不是一个 NoAdIME 目录"的判定）。删除分支会递归移除 `config\`；保留分支会保留 `build.ver`，让下一次安装能识别并覆盖同一目录。因此**任何用户设置都不许写进 `config\`** —— 用户数据一律进 `data\` 或 `dict\`，并登记进上表。

### 10.5 管理员权限提示（N-18）

NSIS `RequestExecutionLevel admin`；UAC 被拒 → 弹出可读中文提示"本操作需要管理员权限，已取消"，不静默失败。

---

## 11. 构建与依赖

### 11.1 工具链（裁决 A4：工具链由主理人实际安装，不再按"环境缺失"降级）

| 项 | 规定 |
|---|---|
| 编译器 | MSVC 2022（`v143`，VS 2022 **Build Tools** 即可，无需 IDE），`/std:c++20` |
| 构建 | CMake ≥ 3.21 + **Ninja**（首选生成器：`CMakePresets.json` 的 `x86`/`x64` 两 preset 都用 `Ninja`，架构通过 `build.cmd` 先 `vcvarsall.bat x86\|x64` 决定）；备选生成器 `Visual Studio 17 2022` + `-A Win32`/`-A x64`（用于无 vcvars 环境的排障） |
| 环境探测 | `build.cmd` 启动时打印并断言：`cmake --version`、`ninja --version`、`cl`（含 v143 版本号）、`makensis /VERSION`、`git --version`；任一缺失 → 打印 `ErrorCode::Usage` 与安装指引后退出（**不允许静默降级或跳过**） |
| 警告 | `/W4 /WX /permissive- /utf-8 /Zc:__cplusplus` |
| CRT | **静态**：`CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>`（N-24） |
| 缓解措施 | `/GS /guard:cf /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA`；`/guard:cf` 与静态 CRT 兼容 |
| 优化 | Release：`/O2 /Oi /Gy /GL` + `/LTCG` |
| 链接 | DLL 用 `noadime-tsf.def` 导出 4 个 COM 入口；EXE 为控制台子系统 |
| 安装包 | NSIS 3.10（`makensis`） |
| 签名 | `scripts/sign.cmd`：若 `%NA_SIGN_CERT%` 未设置则打印"跳过签名"并成功返回（P0-56） |

**Ninja + MSVC 双架构落地方式**（避免 `-A` 与 Ninja 不兼容的问题）：

```bat
:: build.cmd x64
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64
cmake --preset x64          :: generator=Ninja, binaryDir=build/x64
cmake --build build/x64
```
`CMakePresets.json` 两个 preset 只设 `generator: "Ninja"`、`binaryDir`、`CMAKE_BUILD_TYPE` 与编译选项；目标架构完全由 `vcvarsall` 决定。`build.cmd` 用子 `cmd /c "call vcvarsall.bat x64 && ..."` 形式，避免污染调用者环境。

### 11.2 第三方依赖清单

**运行时：零。**

| 类别 | 使用 | 说明 |
|---|---|---|
| OS 导入库 | `tsf.lib` `ole32.lib` `oleaut32.lib` `uuid.lib` `shlwapi.lib` `shell32.lib` `user32.lib` `gdi32.lib` `gdiplus.lib` `version.lib` `advapi32.lib` `pathcch.lib` | 全部为 Windows SDK 自带 |
| 头文件 | `<msctf.h> <msctfime.h>(不使用) <gdiplus.h> <windows.h>` | 系统头 |
| 构建工具 | CMake、Ninja、MSVC 2022 Build Tools、NSIS、`git`（仅用于拉取上游词库） | 不进入产物 |
| 测试框架 | **自研**（`tests/TestFramework.h`，约 120 行：`TEST_CASE` / `CHECK_EQ`） | 避免引入 gtest/Catch2；GPL 兼容且零依赖 |
| 词库数据 | rime-ice `base` + `8105` + `others` | 数据非代码；来源与许可逐项列于 `LICENSES.md`（P0-54） |

GPL 兼容性结论：项目自身代码 GPL-3.0-only；运行时仅链接 Windows 系统组件（Windows SDK 许可允许）；构建与打包工具（CMake/NSIS/git/Ninja）均不与产物形成衍生关系，NSIS 为 zlib/libpng、CMake 为 BSD-3、Ninja 为 Apache-2.0、git 为 GPL-2.0——均无冲突。

### 11.3 构建流程

```
build.cmd x64 [release|debug]
  [0] 环境断言：cmake / ninja / cl(v143) / makensis / git 版本打印并校验
  [1] call vcvarsall.bat x64        （子 cmd，隔离环境）
  [2] cmake --preset x64            （Ninja，产物到 build/x64）
  [3] cmake --build build/x64
  [4] noadime-dict build --target-bytes 20971520 --no-trim
         + 打印实际体积；超目标只告警并写 BUILD-NOTES.txt（裁决 A2）
         + 打印每源"实际编入条目数 vs sources.txt 的 entry_baseline 差值"
           （差值 < 0 = 上游删词，必须人工确认，不得静默通过）
  [5] check-imports（dumpbin 核验无网络/DB/脚本 API）
  [6] run-tests（noadime-tests.exe，全绿才继续）
  [7] package（可选：x86 与 x64 都构建后 makensis 出安装包）
```

`CMakePresets.json` 中的 `x86` 与 `x64` 可并行构建（两个独立 build 目录）；`package` 依赖两者产物。**验收基线**：`build.cmd x64` 与 `build.cmd x86` 在装有 VS 2022 Build Tools + CMake + Ninja 的干净机上均一次通过，且 `[0]` 步骤的版本打印进入构建日志。

---

## 12. 代码目录结构与文件清单

> 标注 `[M1]`~`[M8]` 对应 1.2 节模块。

### 12.1 根与构建

| 路径 | 职责 |
|---|---|
| `CMakeLists.txt` | 顶层：选项、静态 CRT、编译警告、`add_subdirectory` |
| `CMakePresets.json` | `x86` / `x64` / `x86-debug` / `x64-debug` 四预设 |
| `build.cmd` | 一键构建（含词库编译、导入表核验、测试） |
| `.gitignore` | 排除 `build/`、`thirds/`、`*.user` |
| `LICENSE` | GPL-3.0-only 全文 |
| `LICENSES.md` | 项目许可 + rime-ice 及全部上游来源与许可（P0-54） |
| `README.md` | 简介、构建方法、安装、已知限制、源码获取方式（P0-55） |

### 12.2 `src/common` [M1]

| 路径 | 职责 |
|---|---|
| `Types.h` | 基础类型别名、`Span<T>`、`StringView`、非空断言宏 |
| `Constants.h` | **全部硬编码常量**：`kMaxCodeLen=32`、`kPageSize=9`、`kMaxPages=5`、`kMaxCandidates=45`、`kScanPerKey=256`、`kDictTargetBytes=20MB`（**目标值，非硬门槛**）、`kImportMaxBytes=100MB`、`kImportMaxEntries=2e6`、`kUserFreqMax=100000`、`kLogMaxBytes=5MB`、UI 尺寸/配色（见 8.2） |
| `ErrorCode.h` | `enum class ErrorCode` + `const wchar_t* ErrorCodeText(ErrorCode)`（第 16.3 节） |
| `Log.h` / `Log.cpp` | 滚动日志、级别、线程安全、无用户内容约束 |
| `Paths.h` / `Paths.cpp` | 安装目录/数据根判定、目录创建、路径拼接、`%LOCALAPPDATA%` 回退 |
| `Settings.h` / `Settings.cpp` | `InputSettings`、`settings.ini` 解析/校验/原子保存 |
| `MappedFile.h` / `MappedFile.cpp` | 只读 mmap RAII（含 `FILE_SHARE_DELETE`）、`Span` 取段、边界校验 |
| `FileUtil.h` / `FileUtil.cpp` | 原子替换（`MoveFileEx` + 重试）、读全文（带上限）、探测可写、CRC32 |
| `Utf.h` / `Utf.cpp` | UTF-8 ↔ UTF-16 转换（Win32 API 封装）、非法序列检测、码点数 |
| `ComPtr.h` | 极简 `ComPtr<T>`（不依赖 WRL/ATL） |
| `ComGuard.h` | `NA_COM_GUARD_BEGIN/END`、`NaUnhandledExceptionFilter` |
| `Time.h` / `Time.cpp` | 单调时钟、unix 毫秒、防抖计时器 |

### 12.3 `src/core` [M2]

| 路径 | 职责 |
|---|---|
| `dict/DictFormat.h` | 文件头/Posting 结构的**唯一真相**（`static_assert` 校验偏移） |
| `dict/DictFile.h` / `DictFile.cpp` | 单文件只读访问：打开校验、`LookupExact`、`Word(id)`、`Weight(id)` |
| `dict/DictSnapshot.h` / `DictSnapshot.cpp` | 多文件（main + user）合并查询、去重、分层截断 |
| `dict/DictCompiler.h` / `DictCompiler.cpp` | 内存词条集合 → 二进制（构建期与导入共用，唯一写入实现） |
| `dict/DictValidator.h` / `DictValidator.cpp` | 编码/格式/拼音/权重四层校验 + 首个错误定位 |
| `pinyin/SchemeTables.h` / `SchemeTables.cpp` | `scheme.bin` 读取：音节表、模糊映射、双拼表、前缀索引 |
| `pinyin/Segmenter.h` / `Segmenter.cpp` | 最大匹配 + 备选分段（≤4）；末音节部分识别 |
| `pinyin/ShuangpinDecoder.h` / `ShuangpinDecoder.cpp` | 双拼按键串 → 全拼字母串（含末键未完成的补全枚举） |
| `pinyin/VariantGen.h` / `VariantGen.cpp` | 模糊音变体（≤16）与错拼变体（≤24）生成 |
| `query/Candidate.h` | `Candidate{ text, weight, tier, isPhrase, wordId }`、`CandidateList` |
| `query/QueryService.h` / `QueryService.cpp` | 查询主流程：解码 → 键生成 → 查找 → 合并 → 排序 → 截断 |
| `user/UserFreqStore.h` / `UserFreqStore.cpp` | 用户词频 mmap 读写、二分查询、bump、LRU 淘汰、延迟落盘 |
| `phrase/PhraseStore.h` / `PhraseStore.cpp` | 短语解析、构建表、错误定位、整表替换 |
| `engine/EngineHost.h` / `EngineHost.cpp` | 进程单例：快照换手、惰性加载、后台 worker、日志 |
| `engine/FileWatcher.h` / `FileWatcher.cpp` | `ReadDirectoryChangesW` 线程 + 命名事件双通道 + 防抖 |

### 12.4 `src/tsf` [M3]

| 路径 | 职责 |
|---|---|
| `noadime-tsf.def` | 导出 `DllGetClassObject` / `DllCanUnloadNow` / `DllRegisterServer` / `DllUnregisterServer` |
| `dllmain.cpp` | `DllMain`（零工作量）、`DllGetClassObject`、`DllCanUnloadNow` |
| `Guids.h` / `Guids.cpp` | `CLSID_NoadimeTip`、`GUID_PROFILE`、`GUID_DISPLAYATTRIBUTE`、compartment GUID |
| `ClassFactory.h` / `ClassFactory.cpp` | `IClassFactory` 实现 + 单例计数 |
| `TextService.h` / `TextService.cpp` | TIP 主体：接口聚合、激活/停用、sink 注册、焦点处理、compartment 同步 |
| `KeyHandler.h` / `KeyHandler.cpp` | **纯函数式按键决策表**（2.4 节）→ 输出 `KeyAction` 枚举，便于单测 |
| `PageMath.h` | **页数学纯函数**（D15，header-only / `constexpr` / 只依赖 `common/Constants.h`）：`PageSlotToIndex(page, slot, count)` → 绝对索引，越界或该槽无候选返回 `-1`（调用方放行、不吞键）。**判定层（`KeyHandler` 数字分支）与执行层（`CommitDigit`）共用同一函数**，两层不可能分叉 |
| `CompositionSession.h` / `CompositionSession.cpp` | `Idle/Composing` 状态机、编码缓冲、候选分页/高亮、提交/取消 |
| `ContextEdit.h` / `ContextEdit.cpp` | `ITfEditSession` 实现：开始 composition / 更新编码 / 上屏 / 取消 / 取光标矩形 |
| `DisplayAttribute.h` / `DisplayAttribute.cpp` | `ITfDisplayAttributeProvider` + `ITfDisplayAttributeInfo` |
| `TsfUtil.h` / `TsfUtil.cpp` | 插入点获取、range 比较、view 取 rect、clientId 缓存 |
| `Registration.h` / `Registration.cpp` | 仅开发用 `DllRegisterServer`（内部转调 `noadime-reg` 同源逻辑） |

### 12.5 `src/ui` [M4]

| 路径 | 职责 |
|---|---|
| `CandidateWindow.h` / `CandidateWindow.cpp` | 窗口创建/显示/隐藏、布局计算、翻页提示、高亮 |
| `LayeredSurface.h` / `LayeredSurface.cpp` | DIB 表面 + GDI+ 绘制 + `UpdateLayeredWindow` |
| `Theme.h` / `Theme.cpp` | 配色与尺寸常量、高对比度检测与系统色替换 |
| `ScreenUtil.h` / `ScreenUtil.cpp` | DPI 计算、单次重绘不闪烁、工作区夹紧、多屏翻转 |

### 12.6 `src/tools/dictc` [M5]

| 路径 | 职责 |
|---|---|
| `main.cpp` | 子命令分派：`import` / `build` / `diag` / `version`；退出码映射 |
| `ImportCommand.h` / `ImportCommand.cpp` | 6.3 节流水线：预检 → 解析 → 校验 → 去重 → 预览 → 编译 → 原子替换 → 通知 |
| `BuildCommand.h` / `BuildCommand.cpp` | 内置词库构建：多源合并、权重归一、`scheme.bin` 编译、体积报告（非门禁）、诊断输出（P1-02） |
| `DiagCommand.h` / `DiagCommand.cpp` | 打印词库统计、抽样校验、未识别音节列表 |
| `Preview.h` / `Preview.cpp` | 四类计数（新增/更新/跳过/拒绝）+ 首条错误 + 二次确认交互（P1-01） |
| `parsers/IParser.h` | `IDictParser` 接口与 `RawEntry` / `ParseOutcome`（6.1） |
| `parsers/ParserRegistry.h` / `.cpp` | 解析器注册与分派（P2-01 扩展点） |
| `parsers/PlainTextParser.h` / `.cpp` | 纯文本解析（`词 拼音 权重`） |
| `parsers/RimeYamlParser.h` / `.cpp` | Rime 词典 YAML 解析（头部元信息 + 词条区） |
| `AtomicReplace.h` / `.cpp` | 临时目录编译 + 自检 + 原子替换 + 残留清理（E-03） |

### 12.7 `src/tools/reghelper` [M6]

| 路径 | 职责 |
|---|---|
| `main.cpp` | `register` / `unregister` / `verify` 子命令；退出码（20~23） |
| `Registrar.h` / `Registrar.cpp` | 2.6 节注册项写入、双视图、幂等、失败回滚 |
| `RegPaths.h` | CLSID/Profile/LANGID 与键路径模板集中定义 |

### 12.7a `src/tools/settings` [M9]

| 路径 | 职责 |
|---|---|
| `main.cpp` | Win32 设置窗口：方案启用、字号、模糊/错拼、标点、Shift 与默认中英态 |
| `settings.ini` | 由设置程序保存到 `<dataRoot>\data`，TSF 重新获得焦点时热加载 |

### 12.8 `installer` [M7]

| 路径 | 职责 |
|---|---|
| `noadime.nsi` | 主脚本：页面、解包、提交、注册、回滚、卸载入口 |
| `pages.nsh` | 许可页、目录选择页 + 路径校验回调、数据删除二次确认页 |
| `install-commit.nsh` | `[S]`~`[F]` 分阶段提交与自检 |
| `rollback.nsh` | `[X]` 回滚序列与错误码文案（P1-05） |
| `uninstall.nsh` | 卸载序列、二次确认、残留自检报告（P1-06） |
| `payload.list` | 打包文件清单（由构建脚本生成，双架构产物 + 许可文件 + tools） |

### 12.9 数据与脚本 [M8]

| 路径 | 职责 |
|---|---|
| `data/scheme/syllables.txt` | **415** 个合法拼音音节（源，供构建期编译；含 `tei`/`cei`/`fiao` 三个例外，见 D17。**新增音节必须与 `syllable-split.txt` 同改**，否则 `SchemeCompiler` 报 `incomplete, missing splits`） |
| `data/scheme/syllable-split.txt` | 音节的（声母, 韵母）拆解表，供模糊规则构建 |
| `data/scheme/fuzzy-rules.txt` | 7 组模糊音规则的**声明式源**（代码中不再有第二份） |
| `data/scheme/shuangpin-sogou.txt` | 搜狗双拼键位定义（声母/韵母/零声母三段，来源 URL 与访问日期见 4.6；裁决 A1） |
| `data/dict/sources.txt` | 上游词库清单：每源 `url` + **锁定 commit/tag** + `path` + **`entry_baseline` 条目基线** + `weight_scale` + `license`（见 4.1，A2 补充） |
| `data/dict/README-dict-source.md` | 上游来源说明与获取方式（F-10） |
| `data/custom_phrases.sample.txt` | 短语样例（安装时若不存在则复制为正式文件） |
| `tools/import-dict.cmd` | 拖放入口（6.4） |
| `scripts/fetch-dict.cmd` | 按固定 commit 拉取 rime-ice 到 `thirds/` 并校验 |
| `scripts/build-dict.cmd` | 调用 `noadime-dict build`，产物到 `build/dict/` |
| `scripts/sign.cmd` | 有证书则签名，无证书跳过（P0-56） |
| `scripts/ci/check-imports.cmd` | `dumpbin /imports` 核验无网络/DB/脚本 API（P0-50/P0-52 门禁） |
| `scripts/ci/perf-report.md` | 性能测量脚本与记录模板（P0-42 验收用） |

### 12.10 测试与文档

| 路径 | 职责 |
|---|---|
| `tests/TestFramework.h` | 微型断言框架（自研，零依赖） |
| `tests/main.cpp` | 测试入口与用例注册 |
| `tests/test_format.cpp` | 二进制格式往返、偏移、CRC、损坏降级 |
| `tests/test_query.cpp` | 全拼查询、分页、去重、截断、模糊/精确分层；**双路解释（D11）互不污染**：20 个高频全拼词（含 `tang/mang/lang/yang/wang` 5 个以 `ng` 结尾者）首屏前 3 位不得出现来自双拼解释的候选（AC-03/AC-04 附加判据，见 4.3/R10） |
| `tests/test_fuzzy.cpp` | 7 组模糊音 ×3 例、三类错拼 ×3 例、误纠控制 |
| `tests/test_shuangpin.cpp` | **40 组** 词→双拼编码对照（P0-02/P0-22 门禁，对照值来源见 4.6） |
| `tests/test_import.cpp` | 10 类非法样例、四类计数、原子替换、事务中断 |
| `tests/test_userfreq.cpp` | bump/持久化/10 万上限/LRU/损坏恢复 |
| `tests/test_phrase.cpp` | 三列解析、行号定位、损坏保留旧表、同编码多行、重复 last-wins、含 TAB 拒绝 |
| `tests/test_keysink.cpp` | **按键决策纯函数**（`KeyHandler::Decide`）：2.4 全表 + **`;` 五分支**（编号与 2.4/PRD §5.2 一致：① 奇数长度且合法音节（`m;`）→`AppendCode`；② 其余情形+有候选→`PunctConvertCommitFirst`；③ 其余情形+无候选→`PunctConvertClearFirst`；④ 编码空→`PunctConvert`；⑤ 英文态→`Pass`）+ Shift 单按/配合 + 数字键不吞 + Backspace 空编码放行 + 修饰键保护 |
| `tests/test_paths.cpp` | 安装目录可写/不可写判定、回退路径 |
| `tests/data/…` | 样例词库、非法样例集、短语样例、对照表 |
| `docs/ARCHITECTURE.md` | 本文件 |
| `docs/dict-format.md` | 二进制格式 + 解析器扩展接口说明（P2-01） |
| `docs/manual-acceptance.md` | 手动验收清单 + 兼容性矩阵步骤（P1-07） |
| `docs/known-limitations.md` | 游戏/UAC 桌面/UWP/语言栏缓存等已知限制（E-09/E-10） |
| `docs/licensing-appendix.md` | 上游来源变更追踪附录（P2-03） |

---

## 13. 关键数据结构与接口

### 13.1 类图

配套文件：`docs/class-diagram.mermaid`（内容与本图一致）。

```mermaid
classDiagram
    direction TB

    class TextService {
        -EngineHost engine
        -CompositionSession session
        -ITfThreadMgr threadMgr
        -DWORD tmCookie
        -DWORD keySinkCookie
        -DWORD focusCookie
        -DWORD compCookie
        -bool chineseMode
        -bool shiftDirty
        -DWORD shiftDownTick
        +Activate(ITfThreadMgr, TfClientId) HRESULT
        +ActivateEx(ITfThreadMgr, TfClientId, DWORD) HRESULT
        +Deactivate() HRESULT
        +OnTestKeyDown(ITfContext, WPARAM, LPARAM, BOOL) HRESULT
        +OnKeyDown(ITfContext, WPARAM, LPARAM, BOOL) HRESULT
        +OnKeyUp(ITfContext, WPARAM, LPARAM, BOOL) HRESULT
        +OnSetFocus(BOOL) HRESULT
        +OnSetThreadFocus() HRESULT
        +OnKillThreadFocus() HRESULT
        +OnCompositionTerminated(TfEditCookie, ITfComposition) HRESULT
        +OnChangeCompartment(REFGUID, ITfCompartment) HRESULT
        +ToggleMode() void
        -RegisterSinks() HRESULT
        -UnregisterSinks() void
    }

    class KeyHandler {
        +Decide(KeyInput, KeyState) KeyAction
        +MapPunct(wchar_t) wchar_t
    }

    class CompositionSession {
        -char code[33]
        -int codeLen
        -CandidateList candidates
        -int page
        -int highlight
        -ITfComposition composition
        +AppendCode(char) bool
        +Backspace() bool
        +GetCode() StringView
        +Refresh(QueryService, CandidateWindow) void
        +Commit(QueryService) void
        +Cancel() void
        +MoveHighlight(int) void
        +Page(int) void
        +Reset() void
    }

    class QueryService {
        +Query(StringView code) CandidateList
        -BuildKeysDual(StringView) KeySet
        -MergeAndRank(CandidateList, CandidateList) void
    }

    class EngineHost {
        -mutex swapMutex
        -DictSnapshotPtr dict
        -PhrasePtr phrases
        -UserFreqStore userFreq
        -SchemeTables scheme
        -FileWatcher watcher
        +Instance() EngineHost
        +EnsureLoaded() bool
        +Snapshot() DictSnapshotPtr
        +Phrases() PhrasePtr
        +Scheme() SchemeTables
        +UserFreq() UserFreqStore
        +ReloadAll(ReloadCause) bool
        +OnTipActivated() void
        +OnTipDeactivated() void
    }

    class DictSnapshot {
        -DictFile main
        -DictFile user
        +LookupExact(StringView) PostingSpan
        +Word(uint32) StringView
        +Weight(uint32) uint32
        +EntryCount() uint32
    }

    class DictFile {
        -MappedFile map
        -DictHeader header
        +Open(path) bool
        +LookupExact(StringView) PostingSpan
        +Word(uint32) StringView
        +Weight(uint32) uint32
        +IsValid() bool
    }

    class UserFreqStore {
        -MappedFile map
        -mutex writeMutex
        +LookupByCode(uint64) UserWordSpan
        +Bump(uint64 codeHash, StringView word) void
        +FlushAsync() void
        +IsDegraded() bool
    }

    class PhraseStore {
        +Load(path) PhraseLoadResult
        +Lookup(StringView code) PhraseSpan
        +Count() uint32
    }

    class SchemeTables {
        +SyllableCount() uint16
        +SyllableByPrefix(char) SyllableSpan
        +FuzzyAlternatives(uint16) SyllableSpan
        +DecodeShuangpin(char, char) uint16
        +ShuangpinFinalOk(char key) bool
        +IsValidSyllable(char, char) bool
    }

    class FileWatcher {
        -thread worker
        -HANDLE dirHandle
        -HANDLE reloadEvent
        +Start(Path, Callback) bool
        +Stop() void
        +Notify() void
    }

    class Segmenter {
        +Segment(StringView) SegResult
        +SplitCompletePrefix(StringView) PrefixPart
    }

    class ShuangpinDecoder {
        +Decode(StringView) DecodeResult
    }

    class VariantGen {
        +FuzzyVariants(SegResult, SchemeTables) KeyList
        +TypoVariants(StringView, SchemeTables) KeyList
    }

    class CandidateWindow {
        -HWND hwnd
        -LayeredSurface surface
        +Show(CandidateList, RECT caret, UINT dpi) void
        +Hide() void
        +IsVisible() bool
        +OnDpiChanged(UINT) void
    }

    class LayeredSurface {
        +Resize(int, int, UINT dpi) bool
        +BeginDraw() Graphics
        +Present(HWND, POINT) bool
    }

    class DictCompiler {
        +AddEntry(RawEntry) void
        +AddScheme(SchemeSource) bool
        +WriteFile(path) ErrorCode
    }

    class DictValidator {
        +Validate(RawEntry) ErrorCode
        +FirstError() ParseError
    }

    class ParserRegistry {
        +Register(IDictParser) void
        +Pick(path, head) IDictParser
    }

    class IDictParser {
        <<interface>>
        +Name() char
        +CanHandle(path, head) bool
        +Parse(ParseContext) ParseOutcome
    }

    class PlainTextParser {
        +Parse(ParseContext) ParseOutcome
    }

    class RimeYamlParser {
        +Parse(ParseContext) ParseOutcome
    }

    class ImportCommand {
        +Run(Options) ErrorCode
        -Dedup(RawEntryList) PreviewStats
        -Preview(PreviewStats) bool
        -AtomicReplace(Path, Path) ErrorCode
    }

    class Registrar {
        +Register(Path, Arch) ErrorCode
        +Unregister(Path, Arch) ErrorCode
        +Verify(Path) ErrorCode
    }

    note for Registrar::Verify
        只校验"装完之后能不能用"的**存在性**必要条件：
          - InprocServer32 指向本目录对应位宽的 DLL
          - CTF TIP 的 Enable = 1
          - 该 DLL 可加载（LoadLibraryEx，数据文件模式）
          - dict\main.dict 存在且大小 > 0
        不做词库**格式**校验（crc / entries / syllables 属于 dictc 与单测的范围）。
        边界理由：让 TSF 注册助手解析 main.dict 会把注册与词典格式耦死，
        格式一升级注册助手就得跟着改。同理，这里也不校验用户数据文件。
    end note

    TextService *-- CompositionSession : owns
    TextService *-- KeyHandler : uses
    TextService o-- EngineHost : singleton ref
    TextService ..> DisplayAttributeInfo : provides
    CompositionSession ..> QueryService : queries
    CompositionSession ..> CandidateWindow : renders
    QueryService ..> EngineHost : snapshot
    QueryService ..> SchemeTables : decode
    QueryService ..> Segmenter : segment
    QueryService ..> VariantGen : variants
    EngineHost *-- DictSnapshot : swap hold
    EngineHost *-- UserFreqStore : owns
    EngineHost *-- FileWatcher : owns
    EngineHost o-- PhraseStore : swap hold
    EngineHost o-- SchemeTables : loads
    DictSnapshot *-- DictFile : main+user
    DictFile ..> MappedFile : maps
    CandidateWindow *-- LayeredSurface : draws
    ImportCommand ..> ParserRegistry : dispatch
    ParserRegistry o-- IDictParser : holds
    IDictParser <|.. PlainTextParser : implements
    IDictParser <|.. RimeYamlParser : implements
    ImportCommand ..> DictCompiler : compiles
    ImportCommand ..> DictValidator : validates
    ImportCommand ..> UserFreqStore : never touches
```

### 13.2 核心接口签名（实现契约）

```cpp
// ── src/core/query/Candidate.h ───────────────────────────────────────────
enum class Tier : uint8_t { Exact = 0, Fuzzy = 1, Typo = 2 };

enum class Origin : uint8_t { Phrase = 0, FullPinyin = 1, Shuangpin = 2 };

struct Candidate {
    const char* text;      // 指向词典 mmap 或短语表，生命周期与 Snapshot 绑定
    uint32_t    textLen;
    uint64_t    textHash;  // FNV1a64，用于跨源去重与用户词频比对
    int64_t     effWeight; // base uint32 + user delta，饱和到 int64
    Tier        tier;
    Origin      origin;    // 仅作 effWeight 相等时的次序键（见 5.1）
    uint32_t    wordId;    // 0xFFFFFFFF 表示短语候选
    bool        isPhrase;
};

struct CandidateList {
    static constexpr int kMax = 45;          // 5 页 × 9
    Candidate items[kMax];
    int       count = 0;
    int       totalPages = 0;
    void      Add(const Candidate&);
    void      RankAndTruncate();             // 稳定排序：(tier, -effWeight, origin, textHash)
};

// ── src/core/dict/DictFile.h ─────────────────────────────────────────────
struct PostingSpan { const uint32_t* wordIds; uint32_t count; };

class DictFile {
public:
    bool      Open(const std::wstring& path) noexcept;   // 只校验 128B 头 + 偏移自洽
    bool      IsValid() const noexcept;
    PostingSpan LookupExact(std::string_view letters) const noexcept; // O(1) 平均
    std::string_view Word(uint32_t id) const noexcept;
    uint32_t  Weight(uint32_t id) const noexcept;
    uint32_t  EntryCount() const noexcept;
    ErrorCode LastError() const noexcept;
};

// ── src/core/engine/EngineHost.h ─────────────────────────────────────────
class EngineHost {
public:
    static EngineHost& Instance() noexcept;
    // 惰性：首次调用完成 路径判定 + mmap(main/user) + scheme 读取；失败则降级为空快照
    bool                EnsureLoaded() noexcept;
    DictSnapshotPtr     Snapshot() const noexcept;   // 一次 lock + shared_ptr 拷贝
    PhrasePtr           Phrases() const noexcept;
    const SchemeTables& Scheme() const noexcept;
    UserFreqStore&      UserFreq() noexcept;         // bump 用非 const 入口（内部持锁）
    bool                ReloadAll(ReloadCause cause) noexcept; // 监听线程调用
    void                OnTipActivated() noexcept;   // 引用计数 +1
    void                OnTipDeactivated() noexcept; // 归零→flush + StopWatch
private:
    mutable std::mutex                      m_swapMutex;
    std::shared_ptr<const DictSnapshot>     m_dict;
    std::shared_ptr<const PhraseTable>      m_phrases;
    SchemeTables                            m_scheme;
    std::unique_ptr<UserFreqStore>          m_userFreq;
    std::unique_ptr<FileWatcher>            m_watcher;
    std::atomic<int>                        m_tipRefs{0};
};

// ── src/core/user/UserFreqStore.h ────────────────────────────────────────
struct UserWord { uint64_t wordHash; uint32_t weight; const char* text; uint32_t textLen; };
struct UserWordSpan { const UserWord* data; uint32_t count; };

class UserFreqStore {
public:
    bool         Open(const std::wstring& path) noexcept;  // 损坏→备份+空表+降级标志
    UserWordSpan LookupByCode(uint64_t codeHash) const noexcept; // 二分 Dir
    void         Bump(uint64_t codeHash, std::string_view word) noexcept; // 命中上限则 LRU 淘汰
    void         FlushAsync() noexcept;   // 后台 worker，距上次写 > 3s 才落盘
    bool         IsDegraded() const noexcept;
};

// ── src/tsf/KeyHandler.h ─────────────────────────────────────────────────
struct KeyInput { UINT vk; bool ctrl; bool alt; bool win; bool shift; };
struct KeyState {
    bool chineseMode;
    bool composing;      // 编码非空
    int  candidateCount;
    bool shiftPending;   // 已按 Shift 未放
    int  page, totalPages;
    bool caretAboveOk;   // 供 UI 决定翻转（不影响按键）
};
enum class KeyAction : uint8_t {
    Pass,                           // 放行宿主
    ObserveShiftDown, ObserveShiftUp,
    AppendCode,                     // 累积编码（含大写降格）
    CommitFirst, CommitDigit, CommitSpace, CommitEnter,
    Cancel, Backspace, PagePrev, PageNext,
    HighlightLeft, HighlightRight,
    PunctConvert,                   // 中文态标点全角化（编码为空 → 直接上屏；A6 分支 4）
    PunctConvertCommitFirst,        // 中文态标点 + 有候选可提交 → 先提交高亮再上屏（A6 分支 2）
    PunctConvertClearFirst,         // 中文态标点 + 编码非空但无候选 → 先清空编码再上屏（A6 分支 3）
    ToggleMode,
};
KeyAction Decide(const KeyInput&, const KeyState&) noexcept;  // 纯函数，单测覆盖 2.4 全表
wchar_t   MapPunct(wchar_t ascii) noexcept;                   // Q-1 固定映射表
// 分号语义（A6）：Decide 内部对 vk==VK_OEM_1 走 DecideSemicolon()，
// 判定条件 = SchemeTables::ShuangpinFinalOk(lastKey) && (codeLen 奇) —— O(1) 查表，不拼串、不分配。
// ── src/tsf/PageMath.h（D15：页数学纯函数，header-only / constexpr）
// 判定层与执行层共用；越界或槽位无候选 → -1，调用方据此放行（不吞键）
constexpr int PageSlotToIndex(int page, int slot, int count) noexcept;  // slot 0..kPageSize-1
constexpr int PageFirstIndex(int page, int count) noexcept;
constexpr int PageCountOf(int count) noexcept;                          // ceil(count/kPageSize) ≤ kMaxPages
// 使用约定：MoveHighlight(delta) 只服务左右方向键（保留页内夹取）；
//           HighlightIndex(absolute) 服务数字键/翻页（不夹取）；两者都不得各自重算页数学。

// ── src/tsf/CompositionSession.h ─────────────────────────────────────────
class CompositionSession {
public:
    bool  AppendCode(char ch) noexcept;   // 超 kMaxCodeLen 返回 false（E-11 静默忽略）
    bool  Backspace() noexcept;
    void  Refresh(QueryService&, CandidateWindow&, ITfContextView*, UINT dpi) noexcept;
    bool  CommitVia(QueryService&) noexcept;   // 同步编辑会话内 SetText+EndComposition
    bool  CommitThenPunct(wchar_t punct) noexcept; // A6 分支 2：提交高亮 + 上屏标点，同一编辑会话
    bool  ClearThenPunct(wchar_t punct) noexcept;  // A6 分支 3：清空编码 + 上屏标点，同一编辑会话
    void  CancelVia() noexcept;
    void  MoveHighlight(int delta) noexcept;      // 页内导航（左右方向键唯一入口，保留页内夹取，D15）
    void  HighlightIndex(int absolute) noexcept;  // 绝对索引（数字键/翻页用），**不做页内夹取**
    void  Page(int delta) noexcept;
    void  Reset() noexcept;                    // 不清 composition 指针（由 ContextEdit 释放）
    std::string_view Code() const noexcept;
    bool  IsComposing() const noexcept;
    int   HighlightedIndex() const noexcept;   // -1 = 无
};
```

### 13.3 `scheme.bin` 格式

```
magic "NOADSCH1" | u16 ver | u16 flags | u32 section_count
Section 目录：{ u32 type; u32 off; u32 bytes } × section_count
  type=1 SyllableList   : u16 count; 每项 u16 strOff → 音节 ASCII（含 '\0'）
  type=2 SyllableHash   : u32 slots; u32[slots] = syllId+1（0 空）
  type=3 SyllableSplit  : u16 count; 每项 { u8 initialLen; u8 finalLen; u16 syllId }
  type=4 FuzzyMap       : u16 count; 每项 { u8 altCount; u16 alt[3] }（按 syllId 索引）
  type=5 PrefixIndex    : 26 项 { u16 start; u16 count } → u16 syllId[]（按首字母）
  type=6 ShuangpinTable : u8 rows; u8 cols; u16[rows*cols] = syllId（0 非法）
  type=7 ShuangpinMeta  : u8 zeroInitialKey; u8 maxCodeLen; 保留
尾部 u32 crc32
```

### 13.4 `userfreq.bin` 格式

见 4.5（Header 64B + Dir + Records + TextPool）。**不变量**：`Dir` 严格按 `code_hash` 升序；同一 `code_hash` 的记录在 Records 中连续；记录块内按 `weight` 降序；`TextPool` 中每个词条以 1 字节长度前缀引导。

---

## 14. 关键流程时序图

配套文件：`docs/sequence-diagram.mermaid`（含下列 5 张图的合并版）。

### 14.1 按键 → 候选 → 上屏

```mermaid
sequenceDiagram
    autonumber
    participant Host as 宿主应用
    participant TS as TextService
    participant KH as KeyHandler
    participant CS as CompositionSession
    participant CE as ContextEdit
    participant QS as QueryService
    participant EH as EngineHost
    participant DF as DictFile
    participant UF as UserFreqStore
    participant PH as PhraseStore
    participant CW as CandidateWindow

    Host->>TS: OnTestKeyDown(VK_N)
    TS->>KH: Decide(KeyInput, KeyState)
    KH-->>TS: AppendCode
    TS-->>Host: TRUE 吞键
    Host->>TS: OnKeyDown(VK_N)
    TS->>CS: AppendCode('n')
    CS->>CE: RequestEditSession(SYNC|READWRITE)
    CE->>Host: SetText("n") + SetGUID(underline) + GetTextExt
    Host-->>CE: RECT caret (屏幕坐标)
    CE-->>CS: ok(caret)
    CS->>QS: Query("n", FullPinyin)
    QS->>EH: Snapshot() / Scheme() / Phrases()
    EH-->>QS: DictSnapshotPtr
    QS->>QS: Segmenter + 末音节枚举补全 + 模糊/错拼变体
    loop 每个候选键
        QS->>DF: LookupExact(letters)
        DF-->>QS: posting(wordIds, count) 取前 256
    end
    QS->>UF: LookupByCode(hash(letters))
    UF-->>QS: 用户选过的词(含文本+权重)
    QS->>PH: Lookup(letters)
    PH-->>QS: 短语项
    QS->>QS: 合并去重 + 分层排序 + 截断 45
    QS-->>CS: CandidateList
    CS->>CW: Show(list, caret, dpi)
    CW-->>Host: 不抢焦点的置顶浮层（编码不在窗内显示）

    Host->>TS: OnTestKeyDown(VK_SPACE)
    TS-->>Host: TRUE 吞键
    Host->>TS: OnKeyDown(VK_SPACE)
    TS->>CS: CommitVia()
    CS->>CE: 同步编辑会话 SetText(词) + EndComposition
    CE->>Host: 编码区被"你好"替换，一次可撤销编辑
    CS->>UF: Bump(codeHash, "你好")
    CS->>CW: Hide()
    UF-->>UF: 3 秒后 FlushAsync 落盘
```

### 14.2 词库导入

```mermaid
sequenceDiagram
    autonumber
    participant U as 用户
    participant CMD as tools/import-dict.cmd
    participant IMP as ImportCommand
    participant PR as ParserRegistry
    participant VA as DictValidator
    participant CO as DictCompiler
    participant FS as 文件系统
    participant EV as Global 命名事件
    participant W as FileWatcher(各宿主)
    participant EH as EngineHost

    U->>CMD: 拖放 xxx.dict.yaml
    CMD->>IMP: noadime-dict import <path>
    IMP->>FS: 预检 存在/可读/扩展名/大小 <= 100MB
    alt .scel 或 超限
        IMP-->>CMD: 退出码 3 / 5，现有文件零改动
    else 正常
        IMP->>PR: Pick(path, head)
        PR-->>IMP: RimeYamlParser / PlainTextParser
        IMP->>PR: Parse(ctx) 流式解析，条目 <= 200 万
        PR-->>IMP: RawEntry[] + errors
        IMP->>VA: Validate(batch)
        VA-->>IMP: ok / 首个错误(行:列:码)
        alt 校验失败
            IMP-->>CMD: 退出码 7/8/9，整批拒绝
        else 校验通过
            IMP->>IMP: 载入 main.dict 与 user.dict 键集去重
            IMP->>CMD: 预览 新增/更新/跳过/拒绝 + 首错位置
            CMD->>U: 等待确认（--yes 跳过）
            U-->>CMD: y
            IMP->>CO: AddEntry × n
            IMP->>CO: WriteFile(<dataRoot>/dict/.tmp-xxxx/user.dict)
            CO-->>FS: 写入 + 自检（magic/crc/抽样查询）
            IMP->>FS: MoveFileEx(tmp, user.dict, REPLACE_EXISTING) 原子替换
            IMP->>EV: SetEvent(Global/NoAdIME.Reload)
            EV-->>W: 唤醒
            W->>EH: ReloadAll(Import)
            EH->>FS: 重新 mmap user.dict
            EH->>EH: DictSnapshot 原子换手（查询零停机）
            IMP-->>CMD: 退出码 0
        end
    end
```

### 14.3 安装与注册

```mermaid
sequenceDiagram
    autonumber
    participant U as 用户
    participant N as noadime-setup(NSIS)
    participant FS as 文件系统
    participant R64 as noadime-reg-x64
    participant R86 as noadime-reg-x86
    participant REG as 注册表
    participant OS as TSF 语言栏

    U->>N: 运行安装包
    N->>N: 管理员权限检查（失败退出码 22）
    N->>U: 许可页 / 目录选择页（默认 D:/NoAdIME）
    U-->>N: 选定路径
    N->>N: 路径校验（系统目录/Program Files/盘根 → 拒绝，P0-43）
    N->>FS: 解包到 <dir>/.staging
    N->>FS: 升级场景 .keep-data / .backup 备份既有文件
    N->>FS: 提交 .staging 到顶层 + 还原 .keep-data
    N->>R64: register --dir <dir>
    R64->>REG: 写 64 位视图 CLSID/InprocServer32
    R64->>REG: 写 CTF/TIP 类别 + LanguageProfile（双视图）
    R64-->>N: 退出码 0 / 21
    N->>R86: register --dir <dir>
    R86->>REG: 写 32 位视图 CLSID/InprocServer32（幂等）
    R86-->>N: 退出码 0 / 21
    alt 任一注册失败
        N->>R64: unregister
        N->>R86: unregister
        N->>FS: 删除新文件 + 从 .backup 还原
        N-->>U: 错误码 + 已回滚结论（P1-05）
    else 成功
        N->>R64: verify（LoadLibrary 双 DLL + 头读）
        N->>OS: SHChangeNotify + WM_SETTINGCHANGE 广播
        N->>FS: 删除 .staging/.backup，写 config/build.ver
        N-->>U: 安装完成，语言列表可见 NoAdIME
    end
```

### 14.4 自定义短语热重载

```mermaid
sequenceDiagram
    autonumber
    participant U as 用户编辑器
    participant FS as 文件系统
    participant W as FileWatcher 线程
    participant PH as PhraseStore
    participant LOG as Logger
    participant EH as EngineHost
    participant TS as TextService(UI 线程)
    participant QS as QueryService

    U->>FS: 保存 custom_phrases.txt（新增/修改/删除）
    FS-->>W: ReadDirectoryChangesW 通知
    W->>W: 防抖 300ms
    W->>PH: Load(path)
    alt 解析成功
        PH-->>W: 新 PhraseTable（含条目数）
        W->>EH: 原子换手 m_phrases = 新表
        W->>LOG: I 级 phrases reloaded n=…
        Note over TS: UI 线程无需唤醒；下一次按键自动看到新表
    else 文件损坏
        PH-->>W: 错误（文件:行:原因）
        W->>LOG: E 级 phrases error（不弹窗，不写回）
        Note over EH: 保留上一份可用 PhraseTable，输入行为不变
    end
    TS->>QS: Query(code, mode)
    QS->>EH: Phrases()
    EH-->>QS: 当前表（新或旧，绝不为空/半成品）
```

### 14.5 分号 `;` 五分支（4 中文态 + 1 英文态，A6，最易出错路径，必须按图实现）

```mermaid
sequenceDiagram
    autonumber
    participant Host as 宿主应用
    participant TS as TextService
    participant KH as KeyHandler
    participant ST as SchemeTables
    participant CS as CompositionSession
    participant CE as ContextEdit

    Host->>TS: OnTestKeyDown(VK_OEM_1 / 分号)
    TS->>KH: DecideSemicolon(KeyState)
    KH->>ST: ShuangpinFinalOk(末位键)   O(1) 查表，不拼串
    ST-->>KH: true / false
    alt 英文态
        KH-->>TS: Pass
        TS-->>Host: FALSE 放行 半角直通
    else 中文态 + 长度奇数 + FinalOk == true
        KH-->>TS: AppendCode
        TS-->>Host: TRUE 吞键
        TS->>CS: AppendCode(';')
        CS->>CE: 同一次编辑会话 SetText(code+';') + 重查候选
        Note over CS: 编码里出现 ';' 只可能在此分支（16.5）
    else 中文态 + 编码为空
        KH-->>TS: PunctConvert
        TS-->>Host: TRUE 吞键
        TS->>CE: 同步编辑会话 直接插入全角 ；
        Note over CS: 不建 composition，不存在残留编码
    else 中文态 + 有候选可提交
        KH-->>TS: PunctConvertCommitFirst
        TS-->>Host: TRUE 吞键
        TS->>CS: CommitThenPunct('；')
        CS->>CE: 同一次同步编辑会话 SetText(词+；) + EndComposition
        CE-->>CS: ok 编码已随提交清空
    else 中文态 + 编码非空但无候选（如 v）
        KH-->>TS: PunctConvertClearFirst
        TS-->>Host: TRUE 吞键
        TS->>CS: ClearThenPunct('；')
        CS->>CE: 同一次同步编辑会话 SetText(；) + EndComposition
        Note over CS,CE: 禁止"；已上屏 + 编码仍在"的混合态（E-15）
    end
```

> 三条不变量（`test_keysink.cpp` 逐支断言）：① 五个分支都不吞键；② 除"进编码"分支外，**会话结束时编码串必为空**；③ 判定路径无堆分配。

---

## 15. 任务列表（按依赖顺序，5 个任务 / 每任务含有序子步骤）

> 拆分原则：按"可独立验证的纵向能力"分组，而非按文件。T01 必须是基础设施。任务数上限 5，粒度为"一个可运行、可验收的能力切片"；每个任务内部以子步骤（S1…Sn）给出实现顺序与并行标记。
> 依赖关系：T01 → T02 → T03 → T04 → T05，其中标注 ⚡ 的子步骤可跨任务并行。

### T01 项目基础设施与公共层（P0）

| 项 | 内容 |
|---|---|
| 目标 | 可编译、可测试、可门禁的空骨架；一切跨模块契约（常量/错误码/格式/日志/路径/守卫）在此定型 |
| 依赖 | 无 |
| 优先级 | P0 |
| 输入 | 本文件第 2/9/11/12/13/16 节 |
| 输出文件 | `CMakeLists.txt`、`CMakePresets.json`、`build.cmd`、`.gitignore`、`LICENSE`、`LICENSES.md`、`README.md`、`src/common/*`（17 个文件）、`src/core/dict/DictFormat.h`、`tests/TestFramework.h`、`tests/main.cpp`、`tests/test_format.cpp`、`tests/test_paths.cpp`、`scripts/ci/check-imports.cmd`、`docs/dict-format.md`（初版） |

子步骤：
- S1 工具链与 CMake（裁决 A4：环境已就绪，本步**必须实测通过**）：`build.cmd` 环境断言（`cmake` / `ninja` / `cl` v143 / `makensis` / `git` 版本打印 + 缺失即失败）；`x86`/`x64` 双 Ninja preset（架构由 `vcvarsall.bat` 决定）；`/W4 /WX /permissive- /utf-8`、静态 CRT；`noadime-core` 静态库 + 空壳 `noadime-tsf`/`noadime-dict`/`noadime-reg`/`noadime-tests` 目标。**验收**：在已装 VS 2022 Build Tools + CMake + Ninja 的本机上，`build.cmd x64` 与 `build.cmd x86` 各跑通一次且退出码 0，构建日志含 `[0]` 步版本打印；`build/x64` 与 `build/x86` 各自产出对应位宽的 DLL/EXE 骨架。
- S2 `src/common` 全量：`Types/Constants/ErrorCode/Log/Paths/MappedFile/FileUtil/Utf/ComPtr/ComGuard/Time`。**验收**：`test_paths` 覆盖"安装目录可写/不可写回退/回退也失败"三分支（P0-48 逻辑层）；日志滚动到 5 MB 生成 `.1`（P0-49 逻辑层）。
- S3 `DictFormat.h`：结构与偏移 `static_assert`、magic/版本、CRC32 实现。**验收**：`test_format` 覆盖偏移断言、CRC 计算、损坏头拒绝。
- S4 `scripts/ci/check-imports.cmd`：`dumpbin /imports` 黑名单（`ws2_32/winhttp/wininet/urlmon/dnsapi/sqlite*/v8*`）。**验收**：故意链一个黑名单库时构建失败（P0-50/P0-52 门禁）。
- S5 许可与文档：`LICENSE`（GPL-3.0-only 全文）、`LICENSES.md` 骨架（rime-ice 及上游待填）、`README.md`（构建/安装/已知限制/源码获取）。**验收**：P0-54/P0-55 文件齐全性。
- S6 `docs/dict-format.md` 初版（二进制格式表 + 布局图）。

### T02 词典引擎与词典工具（P0 主力）

| 项 | 内容 |
|---|---|
| 目标 | 从上游文本词库到可查询的紧凑二进制全链路打通，命令行可导入、可构建、可诊断；纠错与用户词频可用 |
| 依赖 | T01 |
| 优先级 | P0 |
| DoD（不可省略） | ① 三源全编入且**零裁剪**，每源"实际编入数 vs `entry_baseline`"差值 ≥ 0 已打印；② `shuangpin-pairs.txt` 由 **PM 按 §4.6 复核并签字**（签字记录进交付说明）；③ 双拼表与 §4.6 三张官方键位表**逐键一致**；④ `build.cmd x64` 与 `x86` 均跑通对应测试目标；⑤ **40 组对照的"可复核性"**：每行必须带**人工推导注释**（声母键 + 韵母键 → 拼接过程），**禁止批量生成**；PM 抽查 3 组用官方输入法实测；若出现"无推导过程"或"与 rime-ice `double_pinyin_sogou` 逐字一致"的批量痕迹，直接打回重做（PM 已在复核约定中明示） |
| 输入 | 第 4/5/6/7 节、13.2/13.3/13.4 节 |
| 输出文件 | `src/core/**`（28 个文件）、`src/tools/dictc/**`（18 个文件）、`data/scheme/*`（4 个）、`data/dict/sources.txt`、`data/dict/README-dict-source.md`、`data/custom_phrases.sample.txt`、`tools/import-dict.cmd`、`scripts/fetch-dict.cmd`、`scripts/build-dict.cmd`、`tests/test_query.cpp`、`tests/test_fuzzy.cpp`、`tests/test_shuangpin.cpp`、`tests/test_import.cpp`、`tests/test_userfreq.cpp`、`tests/test_phrase.cpp`、`tests/data/**` |

子步骤（S1~S4 内部有序；S5/S6 可与 T03 并行 ⚡）：
- S1 方案表与构建期编译：`data/scheme/*.txt` → `scheme.bin`（音节表/拆解/模糊映射/前缀索引/双拼表）；`SchemeTables` 读取。**验收**：**415** 音节全量装载（412 常用 + `tei`/`cei`/`fiao` 三例外，见 D17）；`syllable-split` 覆盖所有合法音节（无未拆解项），**新增音节必须两表同改**；**双拼表与 4.6 节三张官方键位表逐键一致**（含 `;`=`ing`、12 例零声母）；**分号规则表级单测**（A6 分支 1 的数据前提）：`ShuangpinFinalOk()` 对 `m/n/j/b/p/q/x/y` 等"声母键"返回 true（可接 `;` 成 `ing`），对 `v`（`zh`）返回 false（`v;` 无此音节）、对非法键返回 false；`;` 在合法情形下被消费（`m;`→`ming`、`n;`→`ning`、`j;`→`jing` 等 ≥3 组向量），在"偶数长度 / 空编码 / 拼不出合法音节"时一律不被消费（判定为标点）。
  > 用例落地位置：表级向量随 `scheme.bin` 建表用例落 `tests/test_query.cpp`（本任务内可执行）；**按键级五分支**落 `tests/test_keysink.cpp`（`KeyHandler` 属 T03-S3，届时补齐）。本任务的门禁是"表能正确提供分号判定所需的音节/矩阵数据 + 表级向量全绿"。
- S2 `DictCompiler` + `DictValidator` + `DictFile` + `DictSnapshot`：二进制读写往返、哈希查找、多音词条、损坏降级。**验收**：`test_format`/`test_query` 全绿；随机抽 50 条词条其全拼编码可检索回该词（P0-01）。
- S3 查询与纠错：`Segmenter`、`ShuangpinDecoder`、`VariantGen`、`QueryService`（**双路解释 D11**、分层排序、去重、截断、末音节补全）。**验收**：`test_fuzzy` 7 组 ×3 例 + 三类错拼 ×3 例全命中；精确候选序号恒小于纠错候选（P0-19~P0-22）；**双路解释用例**（`nihao`→全拼命中、`nihk`→双拼命中「你好」、`xian`→两路合并按权重）全通过；**双路互不污染 20 词用例**（AC-03/AC-04 附加判据）：高频全拼词 **必须含 `tang/mang/lang/yang/wang`** 这 5 个以 `ng` 结尾者，首屏前 3 位不得出现来自另一路解释的候选（理由见 4.3/R10——按 D4 的"整串字母做索引键"，错误双拼解产出的串如 `taneng` 在词库中不存在整词条目，posting 为空，理论污染≈0，此用例把"≈0"变成可判定）；`test_shuangpin` **40 组对照**全通过（P0-02/P0-03）。
  **DoD 显式步骤（不可省略）**：`tests/data/shuangpin-pairs.txt` 落地后由 **PM 按 A1/§4.6 表逐条复核并签字**（复核判据见 §4.6 第 4 点），签字记录进交付说明。这是唯一会"实现对了却被判失败"的验收风险。
- S4 `UserFreqStore` + `PhraseStore` + `EngineHost` + `FileWatcher`：bump/持久化/10 万上限/LRU/损坏备份；短语整表替换；`ReadDirectoryChangesW` + 命名事件。**验收**：`test_userfreq`/`test_phrase` 全绿，含"同词连选 5 次进入首屏前 3"（P0-23）、短语损坏保留旧表（P0-29）。
- S5 ⚡ `noadime-dict import`：`IDictParser`/`ParserRegistry` + 两种 parser + 预览二次确认 + 临时目录 + 自检 + 原子替换 + 命名事件通知。**验收**：`test_import` 10 类非法样例全拒并定位（P0-15）；编译阶段强杀后旧文件完好（P0-17）；`.scel` 被拒（P0-18）；**并须覆盖 4.7 的格式契约三例**——裸空格分隔行被拒（固定文案）、TAB 行被接受、拼音内空格被折叠为音节边界（D13 的门禁，防第三次同源事故）。
- S6 ⚡ `noadime-dict build` + `diag`：三源合并、权重归一、体积**报告**（非门禁）、诊断（条目数/重复率/未识别音节 + 来源行）。**验收**：三源全编入且**零裁剪**（`--no-trim`），产物体积写入 `BUILD-NOTES.txt`；超 30 MB 时输出豁免说明（裁决 A2，P0-42 改为目标值）；诊断可唯一定位未识别音节（P1-02）；三源各抽 20 条可检索（P0-08）；四类词条（单字/两字/长词/短语）各抽 20 条可检索（P0-12）；**每源"实际编入数 vs `entry_baseline`"差值 ≥ 0 且已打印**（A2 补充：这才可证伪"零裁剪"）。

### T03 TSF 文本服务（P0 核心闭环）

| 项 | 内容 |
|---|---|
| 目标 | 装进系统后能在记事本打出中文：按键→编码→候选→上屏；Shift 切中英；32/64 双 DLL 可注册可加载 |
| 依赖 | T01（契约）、T02（引擎查询接口，可先用桩实现并行开发 ⚡） |
| 优先级 | P0 |
| 输入 | 第 2/3 节、13.2 节 |
| 输出文件 | `src/tsf/**`（20 个文件）、`src/tools/reghelper/**`（4 个文件）、`tests/test_keysink.cpp` |

子步骤：
- S1 COM 骨架：`dllmain.cpp`、`noadime-tsf.def`、`ClassFactory`、`Guids`、`ComGuard` 接线。**验收**：`regsvr32 /s` 能注册、`DllCanUnloadNow` 语义正确；注入异常后无穿越 COM 边界（P0-37）。
- S2 `TextService` 激活/停用 + 全部 sink 注册/注销 + compartment 中英状态同步。**验收**：在记事本/Chrome/VS Code 中激活不崩、语言栏状态与内部状态一致（P0-06）。
- S3 `KeyHandler`（纯函数）+ `CompositionSession` + `ContextEdit`：编码累积、composition 建立/更新/提交/取消、`GetTextExt` 取光标。**验收**：`OnTestKeyDown`/`OnKeyDown` 结论表 100% 与 2.4 节一致（`test_keysink.cpp` 单测 + 手测）；**`;` 五分支全部有独立用例**（编号与 2.4/PRD §5.2 一致：① 奇数长度且构成合法音节（`m;`）→进编码；② 其余情形+有候选→先提交高亮再`；`；③ 其余情形+无候选（如 `v;`）→先清空编码再`；`；④ 编码空→`；`；⑤ 英文态→半角直通、不产生 composition；**除分支 1（进编码）外**每支断言编辑会话结束后编码串为空，且**无"已上屏 `；` 但编码仍在"的混合态**）；不吞键、不吞大写（P0-31/P0-04）；空候选隐藏窗但保留编码（E-12）。**分支 1 的可恢复性（D12）**：`min` + `;` → 编码原样显示 `min;`（不吞键、可见）→ **一次 Backspace 回到 `min` 且候选恢复**；此路径候选为 0 属双拼语义真实结果，**不得**通过在查询侧剥离 `;` 换取候选（见 16.5 查询侧归约）。
  > **页数学（D15）**：`PageMath.h` 的 `PageSlotToIndex` 为**唯一**页数学来源，`KeyHandler` 数字分支与 `CommitDigit` 共用；`HighlightIndex(absolute)` 不夹取，`MoveHighlight(delta)` 保留页内夹取（左右键唯一入口）。**验收必含三类**：① 契约完整性 6 行（含 `slot=9` → `-1`）；② 真实按键路径可达性 5 行（旧版数字分支只允许 `'1'..'9'`，`0` 走不到 `CommitDigit`）；③ 变异检验——把页数学换回旧写法应产生 **127 条红断言**（用例不得空跑）。
- S4 Shift 中英切换：单按抬起语义、Shift+字母 不切换、修饰键保护。**验收**：P0-04/P0-05/P0-07 三条手测通过；英文态零 composition。
- S5 `DisplayAttribute` 提供者 + `GUID` 注册（含 `GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER` 类别）。
- S6 `noadime-reg-x86/x64`：2.6 节全部注册项、双视图、幂等、失败回滚、`verify`。**验收**：干净机上 AC-01 通过；32/64 宿主分别加载对应 DLL 并输入（P0-36）；系统目录零 DLL（P0-44）；卸载后注册表 0 残留（P0-46）。
- S7 稳定性收口：SEH/`noexcept` 全量审计、多宿主并发 10 分钟无错乱、惰性加载（首键前不落盘不解析）。**验收**：P0-38/P0-39/P0-40/P0-41；冷启 < 100 ms（P0-42）。

### T04 候选窗与集成（P0）

| 项 | 内容 |
|---|---|
| 目标 | 候选窗按 PRD 5.1 规格落地：单行 9 项 / ≤5 页 / 序号+词+翻页提示 / 无纠错角标 / 不重复显示编码 / DPI 与多屏不错位 / 高对比度可读 |
| 依赖 | T01；绘制与定位子步骤可与 T02 并行 ⚡，集成需 T03 |
| 优先级 | P0 |
| 输入 | 第 8 节、13.2 节 |
| 输出文件 | `src/ui/**`（8 个文件）；集成改动 `src/tsf/CompositionSession.cpp`、`src/tsf/TextService.cpp` |

子步骤：
- S1 ⚡ `LayeredSurface`：DIB 表面 + GDI+ 绘制 + `UpdateLayeredWindow`；圆角/阴影/配色常量。**验收**：视觉与 8.2 表格逐项一致。
- S2 ⚡ `ScreenUtil`：DPI 计算、工作区夹紧、超出时上下翻转、单次重绘。**验收**：100%/150%/200% 缩放与跨屏均不越界（P0-34）。
- S3 `CandidateWindow` 布局：序号/词/间隔/翻页提示三态/高亮/空白态隐藏。**验收**：P0-30/P0-32 通过；窗内无编码串，纠错候选与普通候选同宽。
- S4 集成：跟随光标、取不到光标的三级回退、`WM_DISPLAYCHANGE`/`WM_SETTINGCHANGE` 重算。**验收**：跟随偏差 ≤ 2 px；回退位置完整可见（P0-33）。
- S5 高对比度：`SPI_GETHIGHCONTRAST` 切换系统色，无开关（Q-5）。
- S6 性能与闪烁：按键到显示 P95 实测 < 30 ms（P0-42）；DPI 按 **8.4 五条可判定判据**逐项验收（含 150% 正文 ≥ 22 px、无彩边、偏差 ≤ 2 px、拖屏 10 次无闪烁残影 P1-03）。

### T05 安装器、打包与验收交付（P0/P1/P2）

| 项 | 内容 |
|---|---|
| 目标 | 一键安装/干净卸载、事务回滚、体积与内存达标、文档与测试交付齐备 |
| 依赖 | T03（注册助手与双 DLL）、T04（打包内容） |
| 优先级 | P0（P1/P2 同批交付） |
| 输入 | 第 9/10/11 节 |
| 输出文件 | `installer/**`（6 个）、`scripts/sign.cmd`、`scripts/ci/perf-report.md`、`docs/manual-acceptance.md`、`docs/known-limitations.md`、`docs/licensing-appendix.md`、`docs/ARCHITECTURE.md` 终稿校对 |

子步骤：
- S1 ⚡ NSIS 骨架：MUI2 简中、许可页、目录选择页 + 校验回调（10.2 六条规则）。**验收**：四类受限路径全部被拒并给出可读提示（P0-43）。
- S2 分阶段安装 + 回滚：`install-commit.nsh`、`rollback.nsh`。**验收**：在注册、复制、自检三处注入失败，目录与注册表均恢复安装前状态（P0-45/P1-05 错误码唯一）。
- S3 卸载：二次确认数据删除、注册表清理、残留自检报告。**验收**（A3 + A5 口径）：
  ① **注销/重启后**系统语言列表无 NoAdIME；注册表两点位（含 WOW6432Node）残留 0；安装目录残留 0；
  ② **取消确认后 `dict\user.dict` 与 `data\userfreq.bin` 均保留**（两者同时存在，缺一即缺陷）；
  ③ **不存在部分删除状态**（禁止"词频删了词库留""词库删了词频留""短语单独删"，PRD E-16）；
  ④ 确认文案逐项列明"用户词频 / 已导入词库 / 自定义短语 / 输入设置"四项，`main.dict` 不出现于文案（P0-46/P1-06）。
- S4 打包与体积**报告**（裁决 A2：目标值 + 豁免，不做硬门禁）：`makensis`、`payload.list`、安装目录体积统计脚本。**验收**：统计脚本输出"程序 + 词库"实际体积并写入交付说明；**零裁剪证据**（`build` 日志含 `--no-trim` 与三源条目数）；超 30 MB 时交付说明含豁免条款；常驻内存 < 50 MB（P0-42）。
- S5 签名脚本：有证书签、无证书跳过且构建成功、无联网校验。**验收**：P0-56。
- S6 交付文档：`manual-acceptance.md`（12 条 AC + 7 宿主 × 2 系统 × 2 架构矩阵步骤，P1-07；须含：AC-12「卸载→注销→复查」三步 + **取消确认后用户词频、用户词库、自定义短语与 `settings.ini` 均保留**、设置面板 B10–B13、AC-04 `;` 五分支手测步骤、P0-34 的 8.4 五条判据）、`known-limitations.md`、`licensing-appendix.md`、`dict-format.md`、`sign.cmd`。
- S7 最终验收：AC-01~AC-12 全跑、隐私核对（防火墙 24h 出站 0、导入表无网络 API、日志无输入内容）。

### 15.1 需求覆盖矩阵

| 任务 | 覆盖 P0 | 覆盖 P1 | 覆盖 P2 |
|---|---|---|---|
| T01 | P0-37（守卫基座）、P0-48（判定逻辑）、P0-49（日志逻辑）、P0-50、P0-52（门禁）、P0-54、P0-55 | — | — |
| T02 | P0-01~P0-03（查询侧）、P0-08~P0-12、P0-13~P0-18、P0-19~P0-22、P0-23~P0-26、P0-27~P0-29、P0-39（导入侧）、P0-51 | P1-01、P1-02、P1-04 | P2-01（接口文档） |
| T03 | P0-04~P0-07、P0-35、P0-36、P0-37、P0-38、P0-40、P0-41、P0-44（注册落点）、P0-46（注册清理）、P0-48（实现） | — | — |
| T04 | P0-30~P0-34、P0-42（延迟项） | P1-03 | — |
| T05 | P0-42（体积/内存）、P0-43、P0-45、P0-46（卸载）、P0-47、P0-53、P0-56 | P1-05、P1-06、P1-07 | P2-02、P2-03 |
| 合计 | **P0 56/56 有归属** | **P1 7/7** | **P2 3/3 占位** |

> 注：P0-42 的"安装体积 < 30 MB"已按裁决 **A2** 降为目标值并附豁免条款（QA 按"实际体积已记录 + 未裁词"判定）；AC-12/P0-46 的卸载判定按裁决 **A3** 取"注销/重启后"口径。任务拆分本身**不变**，仅验收判据调整。

### 15.2 任务依赖图

```mermaid
graph LR
    T01["T01 基础设施与公共层"] --> T02["T02 词典引擎与工具"]
    T01 --> T03["T03 TSF 文本服务"]
    T01 --> T04["T04 候选窗与集成"]
    T02 --> T03
    T03 --> T04
    T02 --> T05["T05 安装器与验收交付"]
    T03 --> T05
    T04 --> T05

    subgraph 可并行子步骤
        P1["T02-S5/S6 导入与构建命令"]
        P2["T04-S1/S2 绘制与定位"]
        P3["T05-S1 NSIS 骨架"]
        P4["T03-S1/S2 COM 骨架（引擎用桩）"]
    end

    T02 -.-> P1
    T04 -.-> P2
    T05 -.-> P3
    T03 -.-> P4
```

---

## 16. 共享知识（跨文件约定）

### 16.1 命名

| 类别 | 约定 |
|---|---|
| 命名空间 | 全部位于 `namespace noadime`；子模块 `noadime::common`、`noadime::core`、`noadime::tsf`、`noadime::ui` |
| 文件 | 目录与文件名全小写或 PascalCase 单词，**统一 PascalCase 文件名**（`DictFile.cpp`），与类名一致 |
| 类 | `PascalCase`；COM 实现类可选 `C` 前缀但**统一不加**（`TextService`） |
| 成员变量 | `m_camelCase`；全局/静态 `g_camelCase` |
| 函数 | `PascalCase`（Win32 风格一致） |
| 常量 | `kPascalCase`（`kPageSize`），集中放 `Constants.h` |
| 枚举 | `enum class`，值 `PascalCase`（`Tier::Exact`） |
| 宏 | `NA_` 前缀，全大写 |

### 16.2 常量唯一来源（禁止散落魔数）

`src/common/Constants.h` 是**唯一**常量来源。任何模块出现字面量 `9`/`45`/`5`/`32`/`100000` 等都视为缺陷。关键值：

| 常量 | 值 | 来源 |
|---|---|---|
| `kPageSize` | 9 | PRD 5.1 |
| `kMaxPages` | 5 | PRD 5.1 |
| `kMaxCandidates` | 45 | 9×5 |
| `kMaxCodeLen` | 32 | E-11（全拼最长编码；双拼 ≤ 12 亦被此上限覆盖） |
| `kScanPerKey` | 256 | posting 扫描上限（性能预算内） |
| `kMaxFuzzyVariants` | 16 | 5.2 |
| `kMaxTypoVariants` | 24 | 5.3 |
| `kUserFreqMaxEntries` | 100000 | Q-3 |
| `kDictTargetBytes` | 20 × 1024 × 1024 | 4.2 体积**目标值**（超出仅告警 + 记录，不裁剪、不失败，见裁决 A2） |
| `kImportMaxBytes` | 100 × 1024 × 1024 | Q-6 |
| `kImportMaxEntries` | 2000000 | Q-6 |
| `kMaxWeight` | 4000000000u | 6.2 |
| `kLogMaxBytes` | 5 × 1024 × 1024 | N-22 |
| `kShiftToggleMaxMs` | 1000 | PRD 5.3 |
| `kDebounceMs` | 300 | 7.2 |
| `kUserFreqFlushDelayMs` | 3000 | 4.5 |

### 16.3 错误码（CLI 退出码 / 日志码统一）

| 值 | 名称 | 含义 | 可交互提示 |
|---|---|---|---|
| 0 | `Ok` | 成功 | — |
| 1 | `Usage` | 命令行用法错误 | 打印帮助 |
| 2 | `FileNotFound` | 文件不存在/不可读 | 是 |
| 3 | `UnsupportedFormat` | 格式不支持（含 `.scel`） | 是（"暂不支持 .scel"） |
| 4 | `ConfirmRequired` | 需确认但非交互环境 | 是（提示加 `--yes`） |
| 5 | `FileTooLarge` | 单文件 > 100 MB | 是 |
| 6 | `TooManyEntries` | 条目 > 200 万 | 是 |
| 7 | `BadEncoding` | 非法 UTF-8 / 非法字符 | 是（带行号） |
| 8 | `BadPinyin` | 拼音非法（不可分段） | 是（带行号+未识别音节） |
| 9 | `BadWeight` | 权重越界/非数 | 是（带行号） |
| 10 | `CompileFailed` | 编译或自检失败 | 是 |
| 11 | `AtomicReplaceFailed` | 原子替换失败（旧文件未变） | 是 |
| 12 | `PermissionDenied` | 权限/路径不可写 | 是 |
| 20 | `InstallBadPath` | 安装路径被拒 | 是 |
| 21 | `InstallRegisterFailed` | 注册失败（已回滚） | 是 |
| 22 | `InstallNoAdmin` | 缺少管理员权限 | 是 |
| 23 | `InstallFileOpFailed` | 文件复制/提交失败（已回滚） | 是 |
| 30 | `DictCorrupt` | 运行时词典损坏（降级，不提示） | 否 |
| 31 | `PhraseCorrupt` | 短语损坏（保留旧表，不提示） | 否 |
| 32 | `UserFreqCorrupt` | 用户词频损坏（降级排序，不提示） | 否 |
| 33 | `Oom` | 内存不足（空候选降级） | 否 |
| 34 | `CompositionFailed` | TSF 组合创建/更新失败（本次按键降级） | 否 |

规则：`1~23` 为**可见错误**（CLI 打印 / 安装器弹窗）；`30~34` 为**静默降级**，只写日志（E-13 与统一原则）。

### 16.4 日志格式

```
[<ISO8601 毫秒 UTC>][<E|W|I>][<module>:<line>] code=<ErrorCode 数字> msg=<静态英文串> ctx=<key=value 列表，仅整型/路径>
```
- `module` 为源文件名（去扩展名，小写）。
- 允许的 `ctx` 键：`path`、`line`、`count`、`bytes`、`dpi`、`fallback`、`arch`。**禁止**出现用户输入/编码串/候选词。
- 发布构建默认级别 `E`；`I` 仅用于：版本启动、数据根回退、词典/短语重载成功、注册完成。

### 16.5 权重域与拼音规范化

| 项 | 规定 |
|---|---|
| 权重域 | `0 … 4,000,000,000`（`uint32`）；**不做任何缩放存储**。用户词频以 `int64` 累加，饱和到该上界 |
| 上游权重归一 | 由 `noadime-dict build` 按 `sources.txt` 中的 `weight_scale` 逐源归一，归一规则写入 `BUILD-NOTES.txt` |
| 拼音输入规范 | 编码串字符集：`a-z`（大写降格）+ `'`（隔音，等价音节边界）+ `;`。**`;` 仅当「编码长度为奇数 且 `(末位键,';')` 构成合法音节」时才允许出现**（A6 分支 1）。方案启用是全局设置（D24）；单个分号按键仍只查 `ShuangpinFinalOk`，不引入“当前双拼态”分支状态。 |
| 词典内拼音 | 仅 `a-z`；构建期把空格/`'`/`;` 全部剥离后作为哈希键（剥离 `;` 只为净化上游脏数据，**不表示 `;` 是分隔符**） |
| **查询侧归约（D12，必须与上面分开理解）** | 编码串 → 两条路各自归约，**`'` 与 `;` 语义不同**：<br>• **全拼路**：`'` = 音节边界 → **剥离**；`;` **不是分隔符** → 一旦出现即判该路**整路作废**（返回空），**不得剥离后继续查**（否则 `min;` 会显示 `min` 的候选，提交时 `;` 被静默清空，比空候选更糟）<br>• **双拼路**：先按 `ShuangpinTable` 把每对键解成音节字母，`;` 作为 `ing` 韵母键被**展开**为字母 `ing`；解码产物只含 `a-z`<br>• 归约是**纯函数、无堆分配**（QA 实测 3968 次调用 0 次分配，x64/x86 × debug/release 四种组合） |
| 声调数字 | 仅导入解析时容忍（`0-5` 后缀剥离），词典内不存储 |
| 长度 | 单条拼音键 ≤ 32 字母（与 `kMaxCodeLen` 一致）；单条词条 UTF-8 ≤ 255 字节 |

### 16.6 硬性不变量（违反即缺陷）

1. **COM 边界不抛异常**：所有 `HRESULT` 方法双层（`try/catch(...)` + `__try/__except`）兜底。
2. **不跨 DLL 边界传递 C++ 对象**（STL 容器、带析构的类型）；跨边界只用 POD 指针/长度或 COM 接口。因为静态 CRT 各自一份堆。
3. **`DllMain` 零工作量**：不加载文件、不起线程、不调 COM、不建窗口。
4. **日志不含用户输入**（N-30）。
5. **运行时零网络**（N-27）：CI 导入表黑名单门禁 + 评审红线。
6. **除注册表外不写安装目录之外的位置**（N-14）；回退目录仅 `%LOCALAPPDATA%\NoAdIME`。
7. **词典文件只读打开且 `FILE_SHARE_DELETE`**，否则热替换失效。
8. **所有文件偏移访问必须过 `Span` 边界检查**。
9. **候选层序不可被权重颠覆**：`tier` 是排序第一关键字。
10. **候选窗绝不显示编码串**、绝不抢焦点、绝不进任务栏。
11. **设置读取只允许 D24 白名单**：候选字号、方案启用、模糊/错拼、标点、Shift 与默认中英态；不得读取任意键位、布局或网络配置。
12. **双拼无第二套词库**（仓库中不得出现第二份词库源或派生索引）。
13. **分号不吞键、不留残留编码**（A6）：`;` 要么进编码（仅分支 1），要么上屏 `；` 且编辑会话结束时编码串为空；禁止"`；` 已上屏、编码仍在 composition"的混合态（E-15）。

### 16.7 测试约定

- `tests/` 内自研框架：`TEST_CASE("name") { ... CHECK_EQ(a,b); }`；每个测试文件用例数 ≥ 10。
- 单测**不依赖真实词库**：用 `tests/data/tiny.dict`（约 200 条，含单字/两字/长词/短语/多音/生僻）与 `tests/data/bad/*`（10 类非法样例）。
- 涉及 mmap/文件路径的测试在 `%TEMP%\noadime-test-<rand>` 下运行，结束清理。
- 手测清单在 `docs/manual-acceptance.md`，逐条对 AC-01~AC-12 与 7 宿主矩阵。

### 16.8 版本与产物命名

- 版本号 `MAJOR.MINOR.PATCH`，同时写进 `config/build.ver`、安装包名、`noadime-dict version` 输出。
- 产物：`build/x64/Release/{noadime-tsf-x64.dll, noadime-dict.exe, noadime-reg-x64.exe, noadime-tests.exe}`、`build/x86/Release/{noadime-tsf-x86.dll, noadime-reg-x86.exe}`。
- 安装包：`dist/NoAdIME-<ver>-setup.exe`。

---

## 17. 风险与已裁决事项

> 只列**真正影响实现**的项。**当前无待决问题**：Q1~Q4（→A1~A4）与复核阶段新增 A5（卸载保护扩展）、A6（分号不吞键）已全部裁决；17.1 的 R1~R10 均已给出可直接执行的决策；U1~U6 为已采纳的措辞/判据解释（编号为 **D1~D24 / A1~A6 / U1~U6 / R1~R10**）。原"DPI 整数倍 vs ≥22 px"互斥项已随 PRD v1.2 定案，由裁决项降为解释项 **U6**（见 8.4）。

### 17.1 风险与决策（R1~R10）

| 编号 | 风险 | 影响 | 决策（直接执行） | 残余风险 |
|---|---|---|---|---|
| **R1** | **搜狗双拼键位表准确性**：用错键位表会导致 AC-04 直接失败 | 双拼全链路 | **已裁决（A1）**：键位以搜狗官方公开页面为准（两个 URL + 访问日期 2026-11-27，逐键表见 **4.6**）；落库 `data/scheme/shuangpin-sogou.txt` → 构建期编译为 32×32 表；代码中**不硬编码任何键位**；rime-ice `double_pinyin_sogou` 仅作交叉核对、不复制。门禁：**40 组词→双拼编码对照测试**（`tests/data/shuangpin-pairs.txt`，文件头记来源与日期） | 40 组黄金值的最终复核人由主理人指定；若与 rime-ice 配置有差异，以官方表为准并记录差异条目 |
| **R2** | HKLM 直写注册表能否让 Win10/11 语言条出现 TIP | AC-01、P0-43 | **已解决（2026-11-29）**：实测 HKLM/TIP 项齐全、Profile enabled 也可为真，但 `InputMethodTips` 缺失时仍不能切换。注册助手改为 TSF Category/Profile API + 当前用户 `InputMethodTips`，`verify` 同时校验两者 | UWP/Comless 宿主（任务栏搜索框等）仍不在验收矩阵；若需支持须额外注册 `IMMERSIVESUPPORT`，本期不做 |
| **R3** | rime-ice 三源合并后的产物体积可能超过 20 MB 目标 | P0-42（目标值） | **已裁决（A2）**：**保词量、放宽体积**。三源全编入优先；格式已留 `flags.bit1`（词条池共享后缀压缩）作为可选优化（做但不为达标而牺牲词条）；`build` 用 `--target-bytes 20MB --no-trim`，**超出只告警 + 写体积到 BUILD-NOTES.txt + 交付说明标注豁免**，不裁剪、不失败 | 安装总体积可能 > 30 MB，已在交付说明中声明；QA 按"实际体积已记录且未裁词"判定 |
| **R4** | 导入时"与内置词库去重"的内存峰值（200 万条 × 约 16 B 键集 + 词条） | P0-39（工具进程） | 去重键集用开放寻址 `uint64` 表（容量 2 倍，约 32 MB），扫描期不保留全部 RawEntry（流式两遍：第一遍建键集与统计，第二遍写入编译器）；工具进程峰值控制在 250 MB 内 | 100 MB 输入文件本身仍需流式读，禁止 `ReadAll` |
| **R5** | 分层窗口下的文字抗锯齿（ClearType 与 per-pixel alpha 冲突） | P0-34 主观验收 | 采用 GDI+ 灰度 AA（`TextRenderingHintAntiAliasGridFit`）；DPI 按 U6 精确缩放（150%→22 px，放大而非整数倍放大小字号），字号与布局均取整到设备像素。若实测不可接受，回退方案：`SetWindowRgn` 圆角 + 不透明背景（放弃阴影，可恢复 ClearType） | 判据已收敛为 8.4 的五条可判定项（"略软"不算失败、"彩边"算失败），不再依赖主观印象 |
| **R6** | 卸载后语言列表项可能需注销/重启才消失（语言栏缓存属 Windows 行为） | AC-12 | **已裁决（A3）**：验收口径固定为"**注销/重启后**列表无条目 + 注册表残留 0 + 文件残留 0"（判定细节见 **10.4**）；卸载时仍执行 `SHChangeNotify` + `WM_SETTINGCHANGE` 并提示需注销 | 不要求"卸载即时消失"；QA 需按三步证据（卸载→注销→复查）留痕 |
| **R7** | 用户词频以 mmap 原地写 + 周期性整文件重写，存在断电写坏窗口 | E-05 | 写入用"临时文件 + `MoveFileEx(REPLACE_EXISTING)`"；读取时 magic/ver/CRC 三重校验，任一失败即备份 + 空表降级（排序退化但输入正常） | 最多丢最近 3 秒的选择 |
| **R8** | 构建工具链 | 开工阻塞 | **已裁决（A4）**：主理人在本机安装 **VS 2022 Build Tools（MSVC v143 + Win10/11 SDK）+ CMake + Ninja**，工具链不再按"环境缺失"降级。`build.cmd` 增加 `[0]` 环境断言步（打印并校验 `cmake`/`ninja`/`cl`/`makensis`/`git` 版本，缺失即失败退出）；T01-S1 的验收是**实测双架构构建通过**（见 11.1/11.3） | NSIS 3.10 与 git 也需在打包/取词阶段就位；若 NSIS 未装，T05-S4 前补齐 |
| **R9** | `ITfCompartmentEventSink` 监听 `GUID_COMPARTMENT_KEYBOARD_OPENCLOSE` 可能与系统 `Ctrl+Space` 的中英切换语义耦合（系统把该 compartment 用于"输入法开/关"） | P0-06 状态一致性 | 使用该标准 compartment（语言栏状态与内部状态强一致，优于自定义 GUID），但**不拦截** `Ctrl+Space`：系统切换会通过 `OnChange` 回调同步到 `m_bChineseMode`，属"意料之内的一致" | 若某宿主下系统不回调该 compartment，退化为内部状态自洽（此时语言栏显示可能不同步），记入已知限制 |
| **R10** | **双路解释（D11）的"另一路"误命中**：某编码既是合法全拼又是合法双拼（如 `mama`、`ni`），两路候选按权重合并后，用户可能看到非预期候选 | P0-01 / P0-02 观感 | **按 D4 推演后风险判为≈0，不加任何优先级策略**：索引键是**整串字母**而非分词音节，错误双拼解产出的串在词库里几乎不可能正好是整词条目——如全拼 `tang` 的双拼解 `(t,a)=ta`+`(n,g)=neng` → `taneng`，查索引无 posting、零污染；`tang/mang/lang/gang/bang/pang/dang/fang/yang/wang/zang/cang/sang/rang` 这一族"偶数长度 + 以 `ng` 结尾"的音节全部走此路径、全部落空。真正会重合的是**两路解出同一字母串**的 2 键码（`ni`、`mama`），那就是本该合并的同一批候选，去重即完（**`xian` 不是重合样本**，见 D14 勘误）。故 `origin` 仅在同权重时作次序键；**不启用**"origin 前置优先级"（那会反而让双拼用户的高频词被低权重全拼候选压住）。**可判定验收项**：`tests/test_query.cpp` / AC-03 手测抽 20 个高频全拼词（**必须含 `tang/mang/lang/yang/wang`**），**首屏前 3 位不得出现来自另一路解释的候选** | 概率≈0 而非必然 0；"两路真实重合"的覆盖面比早期估计更窄（仅 2 键码，QA 实测确认），已转为 20 词可判定用例，若真出现干扰则先查该词的索引键构造，再考虑用词权重调序，不改排序主键 |

### 17.2 需求解释（U1~U6，已采纳，仅备查）

| 编号 | 歧义 | 采纳决策 | 依据 |
|---|---|---|---|
| **U1** | F-04「双拼由全拼词库在构建期派生索引」 | 构建期派生的是**键位→音节解码表**（`scheme.bin`），不是第二套词条索引；运行时双拼解码为全拼后共用同一索引 | 与 F-03/F-26/P0-03/P0-22 一致；可行性上第二套词条索引会让体积翻倍并违背"共用同一份词库"的精神 |
| **U2** | PRD 5.4 步骤 6「目录级原子切换」 | 采用**单文件原子替换**（`MoveFileEx(REPLACE_EXISTING)`，同卷原子），等价满足"替换失败则旧文件不变" | 单文件替换语义更强且更简单；目录级切换会引入目录重命名与正在运行的 DLL 占用问题 |
| **U3** | `custom_phrases.txt` 位置：PRD 5.6 说"安装目录（或回退数据目录）下固定路径" | 固定为 `<dataRoot>\data\custom_phrases.txt`，`dataRoot` 按 Q-7 判定 | 与 N-19/N-20 一致；不提供配置 |
| **U4** | 短语文件部分行损坏 | **整文件拒绝生效**，保留上一份可用配置 | F-34 语义是"保留上一份可用配置"，行级部分生效会造成不可预期状态 |
| **U5** | 用户词频是否可含"用户自造词" | 不支持自造词（自造词由自定义短语承担）；用户词频只记录"已选过的、词库中存在的词"的排序偏好 | F-31 不做导入导出；F-32 短语已覆盖自造需求；避免第二套用户词条存储 |
| **U6** | DPI 缩放口径（「150% 整数倍」vs「150% 正文 ≥22 px」互斥）+ P0-34 模糊判据 | **保 ≥22 px**：按 DPI 比例精确缩放、结果取整为整数设备像素（100%→15、125%→19、**150%→22**、200%→30）。判据收敛为 8.4 的五条可判定项（定位偏差 ≤2 px / 无彩色边缘（边缘略软不算失败）/ 150% 正文 ≥22 px / 三 DPI×多屏不越界 / 拖屏 10 次无闪烁）。**PRD v1.2 已删除"整数倍"字面并收录本节判据（§5.1 + §7.2.1）**，互斥已消解 | **8.2**、**8.4**、R5、T04-S6；灰度 AA"略软不算失败"同步写入 `manual-acceptance.md` |

### 17.3 已裁决事项（Q1~Q4 → A1~A4；复核阶段新增 A5、A6）

> 4 项全部已裁决，无待决项。逐条记录见 `docs/DECISIONS.md`（A1~A6 + D1~D24）；A1~A6 的编号与 PRD v1.4 头部台账一致。

| 编号 | 问题 | 裁决结果 | 落点 |
|---|---|---|---|
| **A1** | 搜狗双拼键位表的权威版本 | **以搜狗官方公开页面为准**（`shouji.sogou.com/bangzhu.php?pid=5&cid=99`、`pinyin.sogou.com/help.php?list=4&q=2`，访问日期 2026-11-27）。`ch=I, sh=U, zh=V`；`ai=L, an=J, ang=H, ao=K, ei=Z, en=F, eng=G, er=R, ia=W, ian=M, iang=D, iao=C, ie=X, in=N, ing=;, iong=S, iu=Q, ong=S, ou=B, ua=W, uai=Y, uan=R, uang=D, ue=T, ui=V, un=P, uo=O, v=Y, ve=T`；零声母 `a=OA, ai=OL, an=OJ, ang=OH, ao=OK, e=OE, ei=OZ, en=OF, eng=OG, er=OR, o=OO, ou=OB`。**不用 rime-ice 数据**，rime-ice `double_pinyin_sogou` 仅可交叉核对、不复制。保留 40 组对照测试门禁。 | **4.6**（完整键位表 + 来源）、2.4（`;` 键例外）、16.5（输入字符集）、R1 |
| **A2** | 体积冲突：`< 30 MB`（P0-42）vs 三源全编入（P0-08） | **保词量，放宽体积**。三源全编入优先；先做压缩优化但**不为达标牺牲词条**；超 30 MB **不裁 `others`**，记录实际体积并在交付说明标注豁免。`< 30 MB` 由硬门槛改为**目标值/豁免条款**；QA 按"实际体积已记录 + 未裁词"判定通过。 | **4.1/4.2**（`--target-bytes` + `--no-trim`）、11.3、16.2（`kDictTargetBytes`）、T02-S6、T05-S4、R3 |
| **A3** | AC-12 卸载消失的判定时机 | **注销/重启后**系统列表无条目 + 注册表残留 0 + 文件残留 0（保留用户数据时仅剩 `data\` 与 `dict\user.dict` + `README-data.txt`，不计残留）。不要求即时消失。QA 按"卸载→注销→复查"三步留证。 | **10.4**（验收口径）、T05-S3、R6 |
| **A4** | 构建工具链 | 本机将安装 **VS 2022 Build Tools + CMake + Ninja**；工具链**不再按"环境缺失"降级**。T01-S1 增加"实际安装工具链后的 `build.cmd`/`CMakePresets` 验证步骤"，验收为双架构实测构建通过。 | **11.1**（Ninja 方案 + 环境断言）、11.3（`[0]` 步）、T01-S1、R8 |
| **A5** | 卸载时哪些文件属于用户数据 | **共用同一次确认**：用户词频、已导入词库、自定义短语、`settings.ini`。取消则全部保留；`main.dict` 随程序删除 | **10.4**、T05-S3、T05-S6 |
| **A6** | 双拼 `ing` 在分号键后，`;` 何时算编码、何时算标点（编号与 PRD v1.1/v1.2 一致） | **仅当「编码长度为奇数 且 `(末位键,';')` 能构成合法音节」时进编码**（分支 1）；其余中文态分三支：**有候选 → 先提交再 `；`；无候选 → 先清空编码再 `；`；编码为空 → 直接 `；`**；英文态直通。三条铁律：不吞键、不污染编码、判定 O(1) 查 `ShuangpinTable`。相对 PRD 早期「双拼奇数长度」的字面，多出的「能构成合法音节」条件是为满足 E-15 所必需的收紧（`v;` = `zh`+`ing` 并无此音节）；「无候选先清空」是对分支 3 的补齐（PM 复查补充，PRD v1.2 §5.2/E-15 已同步） | **2.4 规则 5**（5 分支穷尽表）、**4.6 第 2 点**、**16.5**、T03-S3（`;` 五分支用例）、`tests/test_keysink.cpp` |

> **A1/A2/A3 的后续补充（2026-11-27，PM 复核后）**：
> - A1 补充：`;` 按键规则按 **A6** 修正（不再"编码非空即进编码"）；`ShuangpinTable` 保持 32×32；40 组对照由 **PM 复核签字**（T02-S3 DoD 显式步骤）。
> - A2 补充：`sources.txt` 必须**锁定 commit/tag + 记录每源 `entry_baseline`**，"零裁剪"以"实际编入数 vs 基线"证明（见 4.1）。
> - A3 补充：`user.dict` 归入用户数据，见 **A5**。

---

## 附录 A：与 PRD 异常边界（E-01~E-14）的对应实现位置

| 编号 | 实现位置 |
|---|---|
| E-01 / E-02 | `DictValidator` + `ImportCommand`（整批拒绝 + 行号定位） |
| E-03 | `AtomicReplace`（临时目录 + 启动时清理 `.tmp-*`） |
| E-04 | `DictFile::Open`（头校验）+ `MappedFile`（Span 越界视为空）+ 后台 CRC |
| E-05 | `UserFreqStore::Open`（备份 `.corrupt-<ts>` + 空表降级） |
| E-06 | `FileWatcher` + `PhraseStore`（保留旧表 + 行号日志） |
| E-07 | `Paths::ResolveDataRoot`（探测可写 + 回退 + I 级日志） |
| E-08 | `noadime-reg` + `rollback.nsh`（错误码 21 + 已回滚结论） |
| E-09 / E-10 | 不实现任何注入/提权路径；`known-limitations.md` 声明 |
| E-11 | `CompositionSession::AppendCode` 超 `kMaxCodeLen` 静默丢弃。**A6 边界**：`;` 在"双拼+奇数长度"下也计入编码长度，因此 `kMaxCodeLen=32` 的截断同样作用于 `;` |
| E-12 | `CompositionSession::Refresh` 候选 0 → `CandidateWindow::Hide()`，编码保留。**A6 边界**：分号被判为**标点**时**不进入空白态**（直接上屏 `；`）；只有 `;` 进入编码且整体无候选时才走 E-12 |
| E-15（PRD v1.1 新增，v1.2 补"无候选先清空"） | 分号不满足 A6 分支 1 时按标点上屏、编码不被污染：`KeyHandler::Decide` 返回三种标点动作——`PunctConvert`（编码为空）/ `PunctConvertCommitFirst`（有候选）/ `PunctConvertClearFirst`（无候选），三者都在**同一同步编辑会话**内完成"处理编码 + 上屏 `；`"，会话结束时编码串必为空；`test_keysink.cpp` 覆盖五分支并断言"无混合态" |
| E-16（PRD v1.1 新增） | 取消确认后不得出现部分删除：由 `uninstall.nsh` 的"三分支同进同退"逻辑保证（10.4 的"禁止状态"），T05-S3 验收项 ② |
| E-13 | 全部 `new` 用 `nothrow` 或包 `catch(bad_alloc)` → 空候选 + `Oom(33)` 日志 |
| E-14 | 安装器强制同时安装 x86/x64 两套 DLL 与两个注册助手（`payload.list` 校验） |

## 附录 B：交付物对照（需求第 9 节）

| 交付物 | 落点 |
|---|---|
| 完整 C++ 源码 | `src/**` |
| CMake 构建脚本（x86/x64） | `CMakeLists.txt`、`CMakePresets.json`、`build.cmd` |
| 词库构建工具 | `src/tools/dictc` → `noadime-dict.exe` |
| 安装器与卸载器 | `installer/**` → `NoAdIME-<ver>-setup.exe` + `uninstall.exe` |
| `LICENSE` / `LICENSES.md` / `README.md` | 仓库根目录 |
| 测试用例与手动验收清单 | `tests/**`、`docs/manual-acceptance.md` |
| 代码签名脚本 | `scripts/sign.cmd` |

