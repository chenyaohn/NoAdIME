# NoAdIME Round 2-B 回归报告（合同约定的最后一轮回归）

| 项 | 内容 |
|---|---|
| 报告人 | QA（Edward） |
| 日期 | 2026-11-27 |
| 轮次 | Round 2-B（③ 多页数字 / ④ `Reset()` / ② 词库解析器 / #5 幂等 / 真实体量性能） |
| 判据来源 | PRD v1.3 P0-31、DECISIONS D11 / D12 / A6、ARCHITECTURE 4.6 / 4.7 / 5.2 / 12.9 |
| 缺陷编号 | 沿用 `docs/qa-report-phase1.md` §5 |
| 前序 | `qa-report-round2a.md`（①②⑥）、`qa-report-round2.md`（全程记录） |

---

## 一、结论：**可以进阶段二**

| 项 | 2-A | 2-B |
|---|---|---|
| **③** 严重 #2 多页数字选词错位 | 假修（恒等式） | **关闭**：判定层 + 页数学纯函数双覆盖，全量扫描吞键 0 |
| **④** 严重 #3 `Reset()` 复用失效 `ITfRange` | 未修 | **关闭**，证据等级=静态复核（低于 ③，见 §4） |
| **②** 词库解析器（A2 交付阻塞） | 未修好 | **关闭**：`main.dict` 产出，A2 差值 0 |
| **#5** 一般 用例非幂等 | 复现 | **关闭**：不删残留连跑 3 轮全绿 |
| **新增** 真实体量性能（**分量**） | 无数据 | **分量达标**：`QueryService::Query` 核心 P95 **0.054 ms**、`commit` 峰值 **2.33 MiB**。**N-05 / N-06 / N-07 端到端未验**（见 §5） |

**阶段一"打回"的理由已全部消解，且真实体量性能有了第一份分量级实测数据。**
剩余未验项全部只能在真实安装/真实宿主/第三方实现下观察，已逐条列在 §8，均不构成"代码有缺陷"。

> **阶段二的前置条件有新进展，也有新问题（本轮复核新增，不改变上面的结论）**：
>
> 1. **NSIS 已装好**：`C:\Program Files (x86)\NSIS\makensis.exe`，`//VERSION` → **v3.13**。
> 2. **出包链路已打通**（我实测）：`scripts\package.cmd` → `[package] ok`，产物
>    `dist\NoAdIME-1.0.0-setup.exe` 7,751,349 B。中途发现并已由工程师修掉两处出包阻断
>    （`Call ` 缺 `un.` 前缀导致 `makensis` 拒编译；`payload.list` 15 条只拷进 9 条且静默不报错），
>    两条都留档在 `qa-installer-review.md` §0。
> 3. **但"能出包"不等于"能装"**：`docs/qa-installer-review.md` 累计识别 **6 处 S1**
>    （I-1 装完没词库 / I-2 弹窗语义反 / I-3 `RMDir /r dict` 抢先 / I-4 删用户 exe dll /
>    I-5 收尾 `RMDir /r $INSTDIR` / I-6 `IsPrefix` A/W + 无边界），另 1 处 S2（I-7 预检不阻断）。
>    **截至 2026-11-27 20:09（按文件 mtime 重核，`ui-pages.nsh` 20:05:40 / `uninstall.nsh` 20:05:58）：
>    I-1、I-3、I-4、I-5、I-6、I-7 已修；只剩 1 条开放 —— I-2 残留（`× / Esc` 仍落到删除分支）。**
>    **这 6 条不是"代码有缺陷"那一类**（不涉及输入法内核，82/82 与它们零重叠），
>    但它们**阻断阶段二执行** —— 现在跑卸载验收，等于拿测试机的数据去试错。
>    **一处必须写明的更正**：我最初把 I-1 的机制写成"`CopyFiles` 不递归"，
>    主理人核了 `NSIS.chm` 原文指出**官方文档没有这句话**（`/FILESONLY` 反而暗示默认会复制目录）。
>    该机制**降级为未证实**；工程师的修法（`dict\` 逐层显式搬 + `[V]` 校验 `main.dict`）**不依赖该语义**，所以修法本身有效。
> 4. 因此"可以进阶段二"的含义限定为：**输入法内核可以进；安装包要先把 I-2 残留修完
>    （另有 P2 卸载侧通配删除、P3 `KEPT-DATA.txt` 前缺 `CreateDirectory`）再装。**
> 5. **还有一道包的门禁没满足**：`dist\NoAdIME-1.0.0-setup.exe` 的 mtime 是 **20:04:24**，
>    早于 `ui-pages.nsh`(20:05:40)、`install-commit.nsh`(20:05:51)、`uninstall.nsh`(20:05:58) ——
>    **这个包里没有 I-4 / I-6 的修复，不能拿它跑 A 段或 C 段。**
>    包的可用判据：**`dist\*.exe` mtime 必须晚于 `installer\` 下所有文件**（已写进 `manual-acceptance.md` §0 硬门）。

> **口径声明（本报告全文适用）**：§5 的性能数字只覆盖 `QueryService::Query` **核心查询**，
> 它是 **N-05 / N-06 / N-07 的下界分量**，**不是**这三条判据的验收结论。
> 本报告**不出现**「N-05 PASS」「N-06 PASS」「N-07 PASS」，也不出现"余量 N 倍"这类只对分量成立的表述。

```
x64 Debug    82/82 PASS
x64 Release  82/82 PASS
x86 Release  82/82 PASS        ← ① 栈溢出唯一可靠观测点
x86 Release  不删残留连跑 3 轮  82/82 x3      ← #5 幂等实证
```

---

## 二、③ 多页数字选词：关闭

### 2.1 修复形态

| 位置 | 内容 |
|---|---|
| `src/tsf/PageMath.h`（新） | `constexpr int PageSlotToIndex(page, slot, count)`，与主理人批准签名逐字一致；header-only，只 include `common/Constants.h` |
| `CompositionSession::HighlightIndex(int)` | **绝对索引直取**，越界返回 `false` 且不改高亮 |
| `TextService::CommitDigit` | `PageSlotToIndex(PageIndex(), vk-'1', count)` → `HighlightIndex` → `CommitVia`；`-1` 时 `return false` |
| `KeyHandler` 数字分支 | **判定层也改用同一个纯函数**（工程师主动扩的范围，不在主理人清单内） |

判定层与执行层共用一个函数，"两处各写一遍页数学"的复发源头被消除 —— 这比修好单个 bug 更有价值。

### 2.2 "用例能红"的证据：变异检验（**我没有改产品代码**）

主理人要求"把 `PageSlotToIndex` 换回旧逻辑看红不红"，并授权临时改产品代码。
我的做法**没有动 `src/` 任何一行**，效果等价且零风险：

> 在 `build/qa-mut/tsf/PageMath.h` 放一份**复刻旧算法**的同名头文件
> （`next = highlight + (target - highlight)` ≡ target，再叠页内夹取 `if (next < pageFirst) next = pageFirst`，
> 末尾 `next >= count → count-1`），用 `-Ibuild/qa-mut` 抢在 `-Isrc` 之前命中，
> 单独编译 `test_qa_pagemath.cpp` + 一个最小 runner 并运行。
> 检验完成后 `rm -rf build/qa-mut`。

结果（复刻旧逻辑后）：

```
!! page=1 slot=4 count=45 -> 9 （期望 13）   第 2 页按 5 —— 旧值 = pageFirst
!! page=2 slot=8 count=45 -> 18（期望 26）
!! page=4 slot=4 count=41 -> 36（期望 40）
!! page=4 slot=5 count=41 -> 36（期望 -1）   末页不足 9 条
!! page=1 slot=8 count=12 -> 9 （期望 -1）   第 2 页只有 3 条
!! page=0 slot=9 count=45 -> 8 （期望 -1）   slot 越界（仅契约）
slot 表 11 行，错配 6 行
failed checks: 127
```

**我动过什么、怎么还原的**：只新建并删除了 `build/qa-mut/`（影子头 + runner + obj/exe），
`src/`、`tests/`、`CMakeLists.txt` **零改动**，因此**无需还原任何产品代码**。
比"临时改产品代码再改回"少一个"忘记还原"的风险面。

主理人裁定：**不需要**再补一次真改 `src/` 的复现，并把这个影子头文件手法**记为标准手法**。

**诚实边界（不许冒充"当时的红"）**：这是一次**旧逻辑重构复现**，
不是接线那一刻的原始观测 —— 工程师的修复先落地、我的用例后接入，接线时必然一次全绿（新函数的构造函数，绿是构造必然）。
**重构复现是真证据，但不能冒充当时观测。** 它的价值在于：127 条红里**第一行正是我事前预测的 `9`（期望 13）**，
**预测与复现一致**，这比"事后补个红"强得多。

### 2.3 主理人要求区分的两个口径（已落进报告与用例）

| 口径 | 行数 | 行 | 含义 |
|---|---|---|---|
| **契约完整性** | **6** | `{1,4,45}` `{2,8,45}` `{4,4,41}` `{4,5,41}` `{1,8,12}` `{0,9,45}` | 纯函数必须对 `slot=9` 也返回 `-1`（防御性，防止将来有人把数字键扩到 `0`） |
| **真实路径可达性** | **5** | 去掉 `{0,9,45}` | 旧 `KeyHandler` 只认 `'1'..'9'`，`0` 到不了 `CommitDigit`，所以真实按键路径上只有 5 行会红 |

两者都保留，但**不混谈**：报告里凡说"真实缺陷"只用 5 行口径，凡说"契约"才用 6 行。

### 2.4 `{4,5,41}` / `{1,8,12}` 的键最终去向 —— **已证实不吞键**

主理人指出的关键语义："返回 `-1` 之后键去哪了？漏给宿主 = 对；就此消失 = 缺陷换了个形态。"
逐行核实 `src/tsf/TextService.cpp`：

| 路径 | 代码事实 | 结论 |
|---|---|---|
| **① 主路径** | `OnTestKeyDown` 入口 `*pfEaten = FALSE`（:446）；`Decide` 对越界数字返回 `KeyAction::Pass`（`KeyHandler` 用同一个 `PageSlotToIndex` 判定）→ `if (action == KeyAction::Pass) return S_OK;`（:465-467），**不置 TRUE** | 框架不把该键路由给本 TIP → **宿主当普通字符处理**（记事本里按 `6` 就打出 `6`） |
| **② 防守路径** | 若状态在 TestKeyDown 与 KeyDown 之间变化、真走到 `ExecuteAction`：`OnKeyDown` 入口 `*pfEaten = FALSE`（:479），末尾 `*pfEaten = ExecuteAction(...) ? TRUE : FALSE`（:503）；`CommitDigit` 返回 `false` → **FALSE** | 同样落到宿主 |

**两条路都不吞键**，区别只在"哪一层拒"。这条语义**没有换个形态继续存在**。

#### 2.4.1 一个必须写清的陷阱：`:468` 的 `*pfEaten = TRUE` 在主路径上走不到 —— 但它决定了"两层都得改"

`OnTestKeyDown` 的结构是这样（`TextService.cpp:464-469`）：

```cpp
  const KeyAction action = KeyHandler::Decide(input, state);
  if (action == KeyAction::Pass) {
    return S_OK;          // :465-467  Pass 直接返回，不进 :468
  }
  *pfEaten = TRUE;        // :468     只有 action != Pass 才到这里
  return S_OK;
```

也就是说：**`*pfEaten = TRUE` 只在判定层说"这个键我要用"时才执行。**
推论——如果只修执行层（`CommitDigit` 返回 false）而**判定层仍然判 `CommitDigit`**，那么：

1. `:468` 先把 `*pfEaten = TRUE` → 框架已经把键**路由给本 TIP**；
2. `OnKeyDown` 里 `CommitDigit` 返回 false → `*pfEaten` 回到 FALSE；
3. 但键在 TestKeyDown 阶段**已经被认领**，宿主收不到它 → **键消失**。

**这正是"缺陷换个形态继续存在"的那条路。** 所以"判定层与执行层共用一个 `PageSlotToIndex`"
**不是代码洁癖，是功能必要条件** —— 只改一层，用户按 `6` 既上不了屏也打不出 `6`。
本报告 §2.1 里记的"工程师主动把 `KeyHandler` 数字分支也改了（不在主理人清单内）"，
按这个陷阱看**不是多做的，是必须做的**；漏掉它，单测（判定层 + 纯函数双绿）会全部通过而用户端仍然吞键。

证据等级：主路径在单测层已被我钉死 —— `qa_keysink_digit_page_slot_contract` 断言
"落点不存在 ⇒ 判定**恰好是** `Pass`"（不是"非 CommitDigit"，因为 `*pfEaten` 只在 `Pass` 时保持 FALSE），
2,760 组全量扫描 **0 例外**；`*pfEaten` 的最终取值本身需要真实宿主，属阶段二 E2E 观测项（§8）。

### 2.5 用例覆盖

- `tests/test_qa_pagemath.cpp`（3 条）：11 行主用例表（失败打印实际/期望/理由）、退化输入（负页/负槽/`count<=0`/越页，
  并**反向**卡住"防御把正常值也挡了"：`(0,0,1)→0`、`(0,8,9)→8`、`(1,0,10)→9`；`kPageSize==9`）、
  `count 1..45 全量`交叉校验（末页首项/末项/越页/越槽四条）。
- `qa_keysink_digit_page_slot_contract`（判定层）：11 个关键点 + `count 0..45 × page 0..5 × digit '0'..'9'`
  = **2,760 组全量扫描**，双向不变量（有落点必须提交 / 无落点必须恰好 Pass），实测
  `吞键 0、有落点未提交 0`。
- **与工程师用例重叠**：他新增了 `keysink_digits_are_page_aware`（`test_keysink.cpp:168`，spot 级）。
  我的更全（全量扫描 + `Pass` 精确语义），**未删除他的**。两人用例**不重复而是分层**：
  他覆盖"第 2 页按 5 → CommitDigit"这类**正向**；我覆盖"无落点必须恰好 Pass"这类**否定侧**。
  重复覆盖无害 —— **测试用例不像产品代码，冗余不产生维护债，缺口才产生**。已如实登记，避免"重复劳动"被误读。

### 2.6 未覆盖

`CommitDigit` 是否**真的调用**了 `PageSlotToIndex`（纯函数绿 ≠ 接上了）：靠代码复核（已确认）+ 阶段二 E2E 落点手测。

**验收判定：通过（关闭）。**

---

## 三、④ `Reset()` 后复用失效 `ITfRange`：关闭（证据等级：静态复核）

### 3.1 修复形态与"哪一行保证置空"

`CompositionSession::ResetAfterExternalTermination(ITfComposition*)`：

```cpp
if (terminated != nullptr && terminated == m_composition) {   // ① 是我们持有的那个
  if (m_range != nullptr) { m_range->Release(); m_range = nullptr; }   // ← range 置空
  m_composition->Release(); m_composition = nullptr;                   // ← composition 置空
} else if (terminated == nullptr && m_composition != nullptr) {        // ② 拿不到对象
  m_range = nullptr;                                                   // ← 只置空不释放
  m_composition = nullptr;
}
Reset();
```

- **置空保证**：三个分支的出口都让 `m_composition`/`m_range` 要么有效、要么 `nullptr`；
  `ContextEdit.cpp:111` 的 `if (*m_range == nullptr)` 不会再误判"已有可用 range"。
- **可能漏的地方（我逐条查过，没有找到）**：`terminated != m_composition`（别人终止了另一个 composition）时
  **不进任何分支**，指针保持原值 —— 这是**正确的**，因为被终止的不是我们持有的对象，
  此时我们的 composition 仍然有效，不该释放（释放会双重释放/释放他人引用）。
- 删除 `TextService.h::m_compositionGuard` 是对的：该字段从未被赋值，属"看着像有守卫、实际永远 nullptr"的死状态，
  留着比删掉更危险。

### 3.2 未覆盖（不编假测试）

`OnCompositionTerminated` 只能由宿主调用，`m_composition` 是 `ITfComposition*`，
不引入真实 TSF 无法构造。**本项无单测也不可能有**，证据只有静态复核。
E2E 场景（§8 第 2 条）：打 `ni` 建立 composition → 切焦点/关文档触发宿主终止 → 再打 `hao`，
断言新建 composition 且编码可见、不落到旧位置。

**验收判定：通过（关闭），但证据等级低于 ③ —— 不写成"实测通过"。**

---

## 四、② 词库解析器：关闭，A2 差值 0

### 4.1 修复形态

`SplitEntryLine` 引入 `FieldSeparator` 模式 + **按行择一**：

```cpp
const bool tabSeparated = line.find('\t') != StringView::npos;
if (tabSeparated) return SplitByTab(...);   // 拼音字段内的空格保留在字段内
```

另加两条：整行无任何分隔符 → 视为"只有词、没有拼音"的单词行，计数跳过（**不判错**，
否则整个 `others.dict.yaml` 构建失败）；格式要求 TAB 而该行只有空格 → 报 `UnsupportedFormat`，
文案写明"要求 TAB 分隔字段、拼音内空格表示音节边界"。

### 4.2 三探针

| 探针 | 内容 | 原判据 | 实测 | 判定 |
|---|---|---|---|---|
| A | `你好<TAB>nihao<TAB>100` | `parsed=1` | **`parsed=1 baseline=1`** | 通过 |
| B | `你好<TAB>ni hao<TAB>100` | `parsed=1` | **`parsed=1 baseline=1`** | 通过 |
| C | 两列 `columns: [text, code]` + `你好<TAB>ni hao` | ~~必须报错~~ → **已改为「正确解析」** | **`parsed=1`，`diag` 给出 `nihao → 你好`，`ni` 这条错键不存在** | **通过** |

**口径已由主理人裁定（不是我自行放宽）**：原判据「C 必须报错」被裁定为错，理由有三 ——

1. 两列 rime 词典是**合法格式**，架构师 §4.7 契约第 1 条写的就是「行内 TAB 数 = 1（2 列）或 2（3 列）」；
   原判据**与架构师契约自相冲突**。
2. 要拒的是**「两列时把 `ni hao` 切成 `ni` 并静默当成功」这个污染**，不是「两列格式本身」。
3. 真实数据也反对报错：`others.dict.yaml` 以 2 列为主（348 行带权重、272 行只有词），
   按"文件级列数一致"报错会让**整个 `others` 源构建失败**。

**新判据（已写入 DECISIONS D18 与附录 5.1）**：
**「拼音完整为 `nihao` 且不存在 `ni` 这条错键」= 通过。**
上一轮的静默污染是 `ni`，本轮是完整 `nihao` —— **污染确实修掉了，只是修法是"正确解析"而非"报错"**。
两列/三列**按行判定**（纯按本行字段数），不按文件级列数判定。

### 4.3 三源真实数字与 A2

```
base   : parsed=543423 baseline=543423 commit=927e1cf1...  wordonly=0
8105   : parsed=8757   baseline=8757   commit=927e1cf1...  wordonly=0
others : parsed=633    baseline=633    commit=927e1cf1...  wordonly=272
main.dict: 30,148,162 B, entries=550643, keys=457144
           （target 20,971,520 → EXCEEDS-TARGET, exempt, not a failure）
diag: postings 552570 / syllables 415 / payload crc ok: yes / unsegmentable: none
```

**A2 `实际编入数 − entry_baseline ≥ 0`：三源差值均 0 → 通过。**

**口径陷阱（必须写清）**：用 `entries`(550,643) 减 baseline 总和(552,813) 会得到 **−2,170**，
字面上像"上游删词、必须人工确认"。逐项对账后 **无一条丢词**：

| 项 | 数字 | 说明 |
|---|---|---|
| 三源可索引行合计 | 552,813 | = `parsed` 之和 = `baseline` 之和 |
| 跨源重复 (词, 拼音) 合并 | −243 | 全部是 `others` 与 `base` 完全相同的行 |
| 多音字共用一条词记录 | −1,927 | 一词多音 → 1 条 entry、多条 posting |
| `entries`（唯一词数） | **550,643** | 与 `diag` 逐位一致 |
| `postings`（唯一 (词,拼音) 数） | **552,570** | 与 552,813 − 243 逐位一致 |

Python 独立重算：唯一词 550,643、唯一 (词,拼音) 552,570 → 与 `diag` **逐位吻合**。

**A2 分子口径已写死为 `parsed`（主理人采纳，入 DECISIONS D18）**，理由：baseline 本身也是 parse 级快照，
两者**同口径**才能相减。用 `entries` 去比 baseline 是**量纲错配** —— 与本轮 `kMaxCodeLen` 去比字母串、
`page*9+slot` 那条假修、是同一种病：**拿两个不同量纲的数直接减**。
工程侧配套已到位：构建汇总行加了 `postings=`，并在其上方注明「A2 判据是 `parsed − entry_baseline`，不是 `entries − baseline`」。

### 4.4 两个观察（非缺陷）

1. `others` 有 **272 行 `wordonly`**：`两个火`、`两个一`、`两个山`… 是拆字描述，无读音、**永远不可索引**。
   计为 wordonly 跳过是对的，但**这 272 个词用户永远打不出来**；若 PRD 对 others 源有"全量可见"期待需另行确认。
   工程师已确认事实层面：**没有任何代码能查到它们**，要让用户看见 `两个火` 需要一条**按词面查的独立机制**，**改词库解决不了**。
   这条归 PRD/架构确认，**不是代码缺陷**，不进缺陷台账。
2. `main.dict` **30.1 MB 超 20 MiB target**：按主理人裁定，**30 MB 是目标值不是门禁**，A2 又明确"保词量优先、不裁剪"，
   所以**不构成失败、不写成缺陷**；但也**不写成"exempt 所以没事"**。
   唯一正确写法：**已知取舍，待阶段二数据评估**（详见 §5.5，已给出 commit/workingSet/冷启三个可用输入）。

### 4.5 新增音节与两个方案表的一致性（主理人要求顺手核）

工程师加入 `tei` / `cei` / `fiao`。实测两表**完全一致**：

```
syllables.txt 条目 415（去重 415）    syllable-split.txt 条目 415（去重 415）
只在 syllables.txt: 无     只在 split.txt: 无
split 结构性异常: 无（每行恰好 3 列，且 声母+韵母 == 音节）
tei / cei / fiao 在两表中各出现 1 次
```

`diag` 的 `syllables: 415` 与两表一致。**未发现"只改一个文件"的残留。**

---

## 五、真实体量性能：**核心查询分量达标**，N-05 / N-06 / N-07 端到端未验

> **先看口径，再看数字。** 本节所有数字来自同一条测量路径：
> `EngineHost::EnsureLoaded()` + `QueryService::Query()`，即**查询核心**。
> 它**不包含** `OnTestKeyDown` 回调、候选窗 `Present`、宿主消息往返、DLL 注册与 COM 激活、宿主进程自身基线。
> 因此：**它是 N-05 / N-06 / N-07 的下界分量，不是这三条判据的结论。**
> 拿 0.073 ms 去签「N-05 按键到候选显示 P95 < 30 ms」，就是拿分量冒充整条判据。

### 5.1 三次独立测量（不同工具、不同人、不同时刻）

| | ① 我的探针 `build/qa-bench/bench.cpp` | ② 工程师 `tools/bench/bench_main.cpp` | ③ 我复核仓库工具 `scripts\bench.cmd` |
|---|---|---|---|
| 性质 | 自写，不进仓库（已随 `build/` 清理） | 已入仓库 `tools/bench` | **跑工程师的仓库工具，本轮实测** |
| `entries` 自证 | **550,643** | 550,643 | **550,643** |
| `EnsureLoaded` | 首次 10.24 ms | 0.4 ms（热）/ 7.7 ms（冷启） | **0.3 ms（热）** |
| p50 | 16.5 us | 18.5–23.5 us | **18.9 us** |
| **p95** | **53.8 us** | **71.8–77.6 us** | **73.3 us** |
| p99 | 66.9 us | — | **82.1 us** |
| max | 308.5 us | — | **208.4 us**（离群，见 5.4） |
| 扫键均耗时 | 32.8 us（18,278 键） | 32.2 us | **32.7 us（18,278 键，598 ms）** |
| 20 码后 workingSet | 13.27 MiB | 14.7–15.5 MiB | **14.77 MiB** |
| 穷举后 workingSet（上界） | 38.62 MiB | 38.8 MiB | **38.13 MiB** |
| commit 峰值 | 2.33 MiB | 2.42 MiB | **2.38 MiB** |
| 零候选查询 | 0 / 4000 | — | **0 / 4000** |

三条路径的 p95 落在 **53.8–77.6 us**、扫键均耗时落在 **32.2–32.8 us**（互差 ≤2%）、
commit 峰值 **2.33–2.42 MiB**（互差 ≤4%）、workingSet 上界 **38.13–38.62 MiB**（互差 ≤1.7%）。
**量级互证成立，可以采信。**
`entries 550,643` 三次都由测量工具自己打印并核对 `diag`，**不存在"测错了词库"这类基本错误**
（这正是本轮反复踩的"引用证据时把代码当产物"那类跟头的防线）。

一处**不一致必须说明**：`EnsureLoaded` 首次我测 10.24 ms、工程师测 0.3–0.4 ms（热）/ 7.7 ms（冷启），**差 25 倍**。
原因是我那次把"进程首触缺页 + 首次 mmap 建页表"全算进去了，属**冷启**口径；仓库工具默认跑在预热后，属**热**口径。
**这个 25 倍的差本身就是"冷启 ≠ 热查询"的证据**，也是为什么 N-06 不能用热查询数字去签。

### 5.2 判据对照：**只有分量成立，整条判据都不成立**

| 判据（`scripts\ci\perf-report.md`） | 本工具覆盖 | 实测（分量） | 缺什么 | 能否据此判过 |
|---|---|---|---|---|
| **N-05** 按键到候选显示 **P95 < 30 ms** | **否** | `Query` 核心 P95 **0.054 ms** | `OnTestKeyDown` 回调 + 候选窗 `Present` + 宿主消息往返；需真实宿主 + ETW/WPA（`perf-report.md` §2.1） | **不能**。这是**下界分量**，端到端必然 ≥ 它，但**大多少未知** |
| **N-06** 冷启动 **< 100 ms** | **否** | `EnsureLoaded` 冷 **7.7–10.24 ms** | DLL 注册、COM 激活、首次 `Present` | **不能**。只是其中一段 |
| **N-07** 常驻内存 **< 50 MB** | **否（只给分量）** | `commit` 峰值 **2.33–2.38 MiB** | 宿主进程（notepad.exe 等）自身基线要另计 | **不能**。给的是"本进程加载词库之后" |
| A2 词库体量 | 是 | `main.dict` **30,148,162 B** | — | 见 5.5 |

**本报告结论只写到这里**：核心查询分量 P95 在 **0.054–0.078 ms** 区间，比 30 ms 小三到四个数量级；
如果端到端被宿主消息往返主导（这是 TSF 的常态），N-05 仍有可能不达标 —— **这只能由阶段二的真实宿主数据回答。**

### 5.3 内存两个口径的消解（主理人采纳的论证方式）

`workingSet 38.13–38.62 MiB` 与 `commit 2.33–2.38 MiB` **都 < 50 MB**，
所以 N-07 的分量部分**无论采用哪个口径都达标** —— 结论不依赖于"哪个口径才对"这场争论。
但这不等于 N-07 达标，因为 N-07 的分母是**宿主进程常驻内存**，不含在本次测量内。

**测量口径（写进阶段二性能验收方法）**：

- **`commit`（PrivateUsage）才是常驻成本**。`main.dict` 30 MB 而 commit 只涨 **0.08 MiB**（1.96→2.04），
  这直接证明词库是 **mmap 惰性映射**、被触碰的页是 **file-backed 可回收**，不计入私有提交。
  拿 workingSet 当"内存占用"会把它算成 38 MiB，**夸大 16 倍**。
- **但 workingSet 不能丢**：它是"被触碰过的页"的**上界观测值**。只跑 20 码是 13.27–14.77 MiB，
  穷举 1..3 字母码后才到 38.13–38.62 MiB —— **只测 20 码会得到偏低的数**。真实用户长期使用会逐步逼近这个上界（仍 < 50 MB）。
- **`max` 不宜作判据**：我测到 308.5 us、仓库工具测到 208.4 us，而 p95 只有 53.8–73.3 us。
  max 是**单次调度抖动**污染的结果，拿它卡"最坏延迟"会让结论随机器负载漂移。
  要卡最坏延迟，用多次采样的 **P99.9 或直方图分桶**，不用 max。（主理人已采纳，入阶段二方法。）

### 5.4 仓库工具自身有一处口径隐患（我发现的，已报工程师）

`scripts\bench.cmd` 的输出末尾有一行：

```
criteria: p95 < 30 ms = PASS (0.073 ms)   peak working set < 50 MiB = PASS (38.13 MiB)
```

**这行字本身就是宽口径** —— 它把分量直接标成 `criteria ... PASS`，任何人复制这行输出去签 N-05 都会踩同一个坑。
建议改成 `component p95 = 0.073 ms (N-05 lower bound; end-to-end NOT measured)`。
我把它记在这里，是为了让将来拿这行输出的人看到这句提醒。

### 5.5 `main.dict` 30.1 MB 对 20 MiB target：**已知取舍，待阶段二数据评估**

主理人核过需求基线：**30 MB 是目标值不是门禁**，且 A2 明确"保词量优先、不裁剪"。
因此超 target **不构成失败，也不能写成缺陷**；同时 **exempt ≠ 没事**。
正确写法只有一句：**已知取舍，待阶段二数据评估** —— 要回答的是"这个体积对安装包大小和宿主常驻内存有没有实际影响"，
而那正是 N-07 与安装包体积的阶段二数据要回答的。本次已给出可用的输入：
词库是 mmap，30 MB **不进 commit**（commit 全程 2.04→2.38 MiB），代价体现在 **workingSet 上界 38.13 MiB** 与 **冷启 7.7–10.24 ms**。

**验收判定：核心查询分量达标；N-05 / N-06 / N-07 端到端未验，转阶段二。**
**没有为了过判据调任何参数。**

---

## 六、#5 用例非幂等：关闭

工程师改法：临时名带 `PID + 序号`、去掉"先删既有"、清理失败只记 warning，**产品断言未变**。
**按主理人要求先不删残留直接连跑**：

```
x86 Release 连跑 3 轮（不删 build/x86/Release/tmp/*）：82/82、82/82、82/82
```

**不信代码信结果**：不再需要人工删任何文件，幂等成立。

---

## 七、全量回归与不变项

```
x64 Debug    82/82 PASS    x64 Release 82/82 PASS    x86 Release 82/82 PASS
```

用例 76 → **82**（+3 `test_qa_pagemath`、+1 判定层数字契约、+1 工程师新增 `keysink_digits_are_page_aware`、+1 工程师新增 `engine_paths_injection_only_before_load`）。
三轮构建**零 `/WX` 警告**。

**这 82 条我自己跑过，不是抄工程师的**（`82 case(s) executed, 0 failed check(s)` × 三配置，二进制 19:43）。
其中新增的 `engine_paths_injection_only_before_load` 是主理人给 `SetPathsForTools` 加的硬约束"必须有测试"的落地：
`EnsureLoaded()` 之后再调返回 false、快照没换手、`entries` 不变、路径没被改写、拒绝后引擎仍可用。
**这条值得单独说一句**：它守的是"测试用的后门不许在生产路径上生效"这一条 —— 后门有测试，后门才不算后门。
§六 的幂等实证也已在 **82** 基线重跑：不删 `build/x86/Release/tmp/*` 连跑 3 轮，`82/82 × 3`。

分号五分支 352 组矩阵、D11 去污染、`ShuangpinFinalOk` 27 键一致性：按主理人要求**未重跑全量**，
但在三配置全量回归中均执行且**全部保持绿色**，**无一条因新增音节 `tei`/`cei`/`fiao` 而变红**
（§4.5 已核两表一致，未引入分段变化）。

---

## 八、仍未验证的（不阻塞进阶段二，但必须在阶段二闭合）

| # | 项 | 为什么现在验不了 |
|---|---|---|
| 1 | 安装/卸载、TSF 注册/注销、语言栏、A5 卸载保护、DPAPI 路径回落 | **NSIS 已装（v3.13，实测 `makensis //VERSION` → `v3.13`）**，但**安装包尚未产出**；有包即可按 `docs/manual-acceptance.md` 执行 |
| 2 | ④ 的 E2E：打 `ni` → 切焦点/关文档触发宿主终止 → 再打 `hao` | 需真实 TSF 宿主 |
| 3 | ③ 的真实落点：第 2 页按 `5` 提交的是否真是第 5 项；**以及 `*pfEaten` 的真实取值** | 判定层已单测，执行层需宿主 |
| 4 | P0-31 ⑨「编码在候选区可见」 | 渲染半边需 TSF（数据半边 2-A 已过） |
| 5 | **N-05 / N-06 / N-07 端到端性能** | §5 只给**下界分量**（`Query` 核心 / `EnsureLoaded` / 本进程 commit）。端到端需真实宿主 + ETW/WPA（`perf-report.md` §2.1）。**不得用 0.073 ms 签 N-05** |
| 6 | D11 20 词去污染**在真实词库体量下**的语义复核 | 性能已在真实库上测，但"污染语义"仍跑小库；建议阶段二补一次真库 20 词候选检查 |
| 7 | 候选窗 / DPI 100%–200%、多屏负坐标、高对比度 | 需 GUI |
| 8 | **A4 第三方同方案实现抽查** | **延后至开发完成后执行（用户 2026-11-27 决定），不解除发布阻断**（见 `phase1` §7 第 11 条） |

> 第 1–7 项**全部**已落成可照单执行的步骤，见 `docs/manual-acceptance.md`。
> 本报告只负责声明"阶段一验不到"，**不在这里给任何一项写"已验"**。

---

## 九、过程事故与处置

沿用 `docs/qa-report-phase1.md` §8 与 `qa-report-round2.md` §10，不重复。
要点：① 共享桌面误注入（已撤回、主理人复核文件完好）；② 越权改注册表并陈述失真
（已复原并二次校验，键值数回到 14 = 快照，主理人独立核实）；③ 我给主理人的致命 #1 修法建议方向错误
（已更正为按字母量纲重开缓冲）。**本轮桌面操作零执行**，注入工具已删除且未重建。

本轮新增自查：**变异检验采用影子头文件注入，未改 `src/` 任何一行**
（主理人授权了改产品代码，我选了零风险等价方案，并在 §2.2 写明"我动过什么、怎么还原"）。

---

## 十、缺陷结算

| 编号 | 缺陷 | 状态 |
|---|---|---|
| 致命 #1 | `Segmentable` 栈越界 | **关闭**（2-A） |
| 严重 #2 | 多页数字选词错位 | **关闭**（2-B §2，含变异检验 + 吞键语义证实） |
| 严重 #3 | `Reset()` 复用失效 `ITfRange` | **关闭**（2-B §3，静态复核） |
| 一般 #4 | `;` 进编码后全拼路作废 | **已撤销**（D12），转 P0-31 ⑨ 验收 |
| 一般 #5 | 用例非幂等 | **关闭**（2-B §6） |
| 一般 #6 | 查询层无长度上限 | **关闭**（2-A） |
| 建议 #7~#11 | 文档举例错误 / 死枚举 / 单例误用 / 空断言 / 会话零覆盖 | 未处理（非阻塞）；#11 已由 `PageMath.h` 部分解决 |

**结论：代码侧无已知未修缺陷。放行与否只剩阶段二（安装/卸载/E2E/端到端性能）与 A4。**

两条口径已由主理人裁定、**不再是"建议"**：
A2 分子 = `parsed`（入 DECISIONS D18）；C 探针 = 「拼音完整为 `nihao` 且无 `ni` 错键」（入 D18 与附录 5.1）。

---

## 附：可复现命令

```bat
set NA_USE_EXPLICIT_ENV=1
build.cmd x64 debug   nopackage    :: 82/82 PASS（构建后自动跑）
build.cmd x64 release nopackage    :: 82/82 PASS
build.cmd x86 release nopackage    :: 82/82 PASS   ← ① 唯一可靠观测点

:: ③ 页/槽契约（11 行主用例表 + 2,760 组全量扫描）
build\x64\Debug\noadime-tests-x64.exe qa_pagemath_
build\x64\Debug\noadime-tests-x64.exe qa_keysink_digit

:: ② 词库三源数字与体量
build\x64\Debug\noadime-dict-x64.exe build --sources data/dict --scheme data/scheme --out build\dict
build\x64\Debug\noadime-dict-x64.exe diag build\dict\main.dict

:: 性能复核（仓库内工具，开发期工具、不随安装包分发）
:: 注：输出末行 "criteria: p95 < 30 ms = PASS" 是宽口径，只对 Query 核心分量成立，勿据此签 N-05
scripts\bench.cmd x64 --sweep
scripts\bench.cmd x86 --sweep

:: #5 幂等：**不要删** tmp 下的文件，直接连跑
build\x86\Release\noadime-tests-x86.exe
build\x86\Release\noadime-tests-x86.exe
```
