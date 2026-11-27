# NoAdIME Round 2-A 回归报告（范围：① 栈溢出 / ⑥ 长度上限 / ② 词库解析器）

| 项 | 内容 |
|---|---|
| 报告人 | QA（Edward） |
| 日期 | 2026-11-27 |
| 轮次 | Round 2-A（主理人拆分：2-A 只验 ①②⑥，2-B 验 ③④） |
| 判据来源 | DECISIONS D11 / D12、PRD v1.3 P0-31、ARCHITECTURE 不变量 |
| 缺陷编号 | 沿用 `docs/qa-report-phase1.md` §5，便于追溯 |
| 上一份 | `docs/qa-report-phase1.md`（阶段一静态审计 + 对抗性补测） |

---

## 一、结论（只针对 ①②⑥）

| 项 | 上轮 | 本轮 2-A |
|---|---|---|
| **①** 致命 `Segmentable` 栈缓冲越界（CWE-121） | 可打崩宿主进程 | **已修复，验收通过 → 关闭** |
| **⑥** 一般 `QueryService` 对超长编码不设上限 | 开 | **已修复，验收通过 → 关闭** |
| **②** 词库解析器 TAB 语义（A2 交付阻塞） | 开 | **未修好**：加 `\t` 只把失败点前移；根因已定位并给出隔离 A/B 证据 |

**判定：①②⑥ 范围内 2 项关闭、1 项仍开。**

**③（多页数字）与 ④（`Reset()` 野指针）按主理人裁定押后到 Round 2-B，其"未修"属预期状态，不计入本轮回归失败。**

---

## 二、验证矩阵

```
x64 Debug     : 76 case(s) executed, 0 failed check(s)  PASS
x64 Release   : 76 case(s) executed, 0 failed check(s)  PASS
x86 Release   : 76 case(s) executed, 0 failed check(s)  PASS   ← ① 的唯一可靠观测点
x86 Release   : qa_ 子集 22 条 × 连续 5 轮   全 PASS，无 0xC0000409
```

用例 70 → **76**（新增 7 条、2 条 opt-in 取证探针转正、1 条改名，逐条见 `qa-report-phase1.md` §4 追记）。

> **前提必须写明**：三个配置的**首跑**都会红 1 条 `userfreq_bump_and_lookup`
> （`tests/test_userfreq.cpp:50`）。手删 `build/<arch>/<cfg>/tmp/userfreq-basic.bin` 后即全绿。
> 这是阶段一已定性的一般 #5（用例非幂等），**不是产品缺陷、也不属 2-A 范围**，但会让 CI 随机红。
> 上表三行 PASS 均为**删除残留文件之后**的结果 —— 我不把"删了才过"写成"过了"。

---

## 三、① 致命缺陷验收：通过（关闭）

### 3.1 修复形态（静态确认）

| 位置 | 内容 |
|---|---|
| `src/common/Constants.h:29` | `inline constexpr int kMaxLetterLen = kMaxCodeLen * 4;`（=128） |
| `src/common/Constants.h:30-31` | `static_assert(kMaxLetterLen >= kMaxCodeLen * 3, ...)` |
| `src/core/pinyin/SchemeTables.cpp:312` | 入口防御性硬上界 `if (letters.size() > kMaxLetterLen) return false;` |
| `src/core/pinyin/SchemeTables.cpp:316` | 缓冲 `bool reachable[kMaxLetterLen + 1]{}` |

与主理人复核后的方案一致：**按字母量纲重开缓冲**，而非按 `kMaxCodeLen` 截断。
（我阶段一建议的按长度截断已被否决，更正过程见 `qa-report-phase1.md` §8.3。）

### 3.2 断言改写：守两个方向相反的性质

阶段一的两条 opt-in 探针（`NA_QA_RUN_KNOWN_DEFECTS=1` 才跑，因为必然 abort）已按"修好后转正"处理：
**开关删除、纳入默认用例集**，且**不再**断言"33 字母必须返回 false"——那等于把错误修法钉成契约。

**(a) 超长入参：绝不能崩**（返回值不作约束）

`qa_segmentable_over_hard_bound_never_crashes`：129 / 200 / 512 / 4096 字母各调两次，
断言"返回了"且"两次一致"，**不约束取值**。实测：

```
Segmentable(129 x 'a') = 0    Segmentable(200 x 'a') = 0
Segmentable(512 x 'a') = 0    Segmentable(4096 x 'a') = 0
```

**(b) 合法长编码：绝不能被长度静默压成 false**（防修过头，比防崩溃更重要）

`qa_segmentable_long_legal_letters_not_silently_false`：`'a'` 是合法单字母音节，故 n 个 `'a'`
必然可完整切分；只要 n 在 `kMaxLetterLen` 契约内就必须 `true`。实测：

```
Segmentable(33 / 48 / 64 / 96 / 127 / 128 x 'a') = 1    全部 true
```

这条是**唯一能抓住"修过头"的断言**：若缓冲被改回 32，上面六行会立刻全变 0
（静默失效、不崩、用户只在长编码下丢纠错候选，极难发现）。
另断言 `kMaxLetterLen > kMaxCodeLen` 且 `>= kMaxCodeLen * 3`，防止常量被悄悄改回等值。

### 3.3 生产路径复现

`qa_segmentable_decoded_long_letters_is_segmentable`：32 键 `vh`×16 → `BuildKeysDual` 解出
**80 字母**（`vh` = `zhang`，5 字母/对）→ 正是被击穿的那条链（`VariantGen::Accept` → `Segmentable`）。

- `letters.size() <= kMaxLetterLen`：修法覆盖真实生产长度（不是只覆盖 32）✔
- `Segmentable(80 字母) == true`：纠错候选不会被静默丢弃 ✔
- `Query(32 键)` 端到端不崩、结果 ≤ `kMaxCandidates` ✔

### 3.4 用数据钉住 128 这个常量

`qa_max_shuangpin_expansion_fits_letter_bound`：穷举全部 **27×27 个两键组合**，
用生产线自己的 `BuildKeysDual` 求"每对键最多展开几个字母"：

```
键对最大展开 = 6 字母（id -> chuang）
32 键最坏字母数 = 16 x 6 = 96，kMaxLetterLen = 128
```

→ 96 这个上限**得到实测印证**（`i`=`ch`、`d`=`uang` → `chuang` = 6 字母），128 有余量。
断言 `16 × maxPerPair <= kMaxLetterLen`：将来键位表若引入更长韵母，本用例会先红，
提醒同步上调常量，而不是等用户打长编码时静默丢候选。

### 3.5 x86 Release 单独验（唯一可靠观测点）

`x86 Release` 上 `Query(14 键)`、`Query(32 键)`、`Segmentable(4096 字母)` 均正常返回；
`qa_` 子集连跑 5 轮，0 失败、无 `0xC0000409`。

不拿 x64 作判据：修复前 x64 Release 的同类越界是**静默**的（越界写后"看起来正常"），
只有在 x86 Release 上才会以 `STATUS_STACK_BUFFER_OVERRUN` 暴露。

**验收判定：通过（关闭）。**

---

## 四、⑥ 验收：通过（关闭）

`src/core/query/QueryService.cpp:286-291`：入口 `code.size() > kMaxCodeLen` 早返回空表
（注释写明"按键层已拦，查询层是纯函数入口，这里再挡一次"）。

- `qa_query_hard_limit_is_defense_in_depth`：32 键正常查询；33 键 → `count = 0`
  —— 不崩、**也不按前缀截断出候选**。
- `qa_regression_key_length_sweep_never_crashes`：键数 **2→40** 逐档扫描，任何一档都不中止；
  超限档（34/36/38/40）全部返回 0。

```
Query(33 x 'n') count=0（期望 0）
键数扫描 2..40 完成：无中止、超限档均返回 0
```

**验收判定：通过（关闭）。**

---

## 五、② 词库解析器：加 `\t` 没修好（A2 仍阻塞）

### 5.1 失败行

`thirds/rime-ice/cn_dicts/base.dict.yaml:3289`，是 `...` 之后的**第一条真实词条**：

```
哈哈哈哈<TAB>a a<TAB>27365
```

即：**三字段用 TAB 分隔，拼音字段内部用空格分音节**（rime 标准格式，全库同构）。

### 5.2 为什么仍然失败

`IsFieldSeparatorAt`（`PlainTextParser.cpp:37`）把 `' '` 与 `'\t'` **同时**当分隔符：

```
"哈哈哈哈\ta a\t27365" → fields = ["哈哈哈哈", "a", "a"]   // maxFields=3 到顶，27365 被丢弃
RimeYamlParser.cpp:95   NormalizePinyin("a") → 成功，pinyin = "a"
RimeYamlParser.cpp:104  count>=3 && hasWeightColumn → ParseWeight("a") → 失败
                        ↑ 即 "parse failed at line 3289"
```

### 5.3 隔离 A/B（合成词库，已删除）

**未触碰 `data/dict/`、`scripts/`、`thirds/`**；在 `build/qa-tmp/` 造 2 条词条，
唯一变量是拼音字段内是否有空格：

| 合成词条 | 结果 |
|---|---|
| `好<TAB>hao<TAB>50` + `你好<TAB>nihao<TAB>100` | **通过**，`parsed=2 baseline=2` |
| `好<TAB>hao<TAB>50` + `你好<TAB>ni hao<TAB>100` | **失败于多音节那一行** |

→ 边界精确锁定在"拼音字段内的空格"，与 TAB 本身无关。

### 5.4 附带发现：另一条**静默污染**路径

`DeclaresTwoColumnsOnly`（`RimeYamlParser.cpp:20-27`：头部含 `columns` 且不含 `weight`）为真时，
权重列不校验，于是：

```
两列词典：你好<TAB>ni hao
→ fields = ["你好", "ni", "hao"]，count=3，但 hasWeightColumn=false ⇒ 跳过 fields[2]
→ entry.word = "你好"，entry.pinyin = "ni"        ← 只剩第一个音节！
```

实测 `diag`：`ni → 你好`、`unsegmentable: none`、`parsed=2`，**零告警**。
三个当前源都是三列，走的是报错路径；但这条路径一旦被两列源触发就是无告警的数据错误。

### 5.5 建议修法

`SplitEntryLine` 的分隔符**按行择一**：行内含 `\t` 时只用 `\t` 切 3 段
（拼音字段内的空格保留在字段内；`NormalizePinyin` 本就剥离空格，`DictValidator.cpp:26-28`），
不含 `\t` 时回退空格 / 全角空格（兼容旧纯文本源）。另把"`maxFields` 到顶后静默丢弃剩余"
改成"剩余非空即报错"。

### 5.6 影响

`main.dict` 至今产不出（三次构建均 `[build-dict] error`），因此
**A2（`实际编入数 − entry_baseline ≥ 0`）、真实词库规模下的 D11 污染抽查、多页数字手测全部无法进行**。
这是交付阻塞项，不是 QA 的失败项。已单独同步给工程师（含 A/B 证据与建议修法）。

---

## 六、③ 的"钉死用例"：目前**写不出来**，需要一行源码重构才能钉住

主理人要求"构造 ≥2 页候选、按 `5`、断言提交本页第 5 项，让它必红"。
我按这个要求试了，结论是**当前测试架构下无法实现**，三条硬约束（均已核实）：

1. **候选表只能经真实 `ITfContext` 填充**：`CompositionSession::Refresh` 开头就是
   `if (m_context == nullptr) { return; }`（`CompositionSession.cpp:105-107`），
   而 `m_candidates` 没有任何公开写入接口。没有宿主环境 → 候选表恒为空 → 无法构造"≥2 页"。
2. **`CommitDigit` 在 `TextService` 里**（`TextService.cpp:348-357`），它需要 `ITfThreadMgr` /
   `ITfContext` / 候选窗，测试目标不链接它。
3. **测试目标只编 `KeyHandler.cpp`**（`tests/CMakeLists.txt:27`，注释原文是"不引入 TSF DLL 的
   注册与 COM 依赖"）。把 `CompositionSession + ContextEdit + CandidateWindow` 拉进来要一并
   引入 `msctf` / `gdiplus` / `dwmapi`，等于把 TSF 模块在测试 exe 里再实现一份，破坏项目
   "唯一实现"的既有原则 —— 这不是我该单方面决定的。

**同时我也不接受"绕过去"的两种写法**（虽然它们都能造出一条红的用例）：

- 在测试里复制那两行表达式（`next = h + (target - h)` + `if (next < pageFirst) next = pageFirst`）
  然后断言 `next == pageFirst + target` —— 这测的是我抄的副本，**产品改了它也不会变绿**，
  是假测试。
- 断言"`MoveHighlight` 的夹取行为" —— 没有候选表就调不动，且夹取本身对左右方向键可能是**有意的**，
  钉错了会把正确行为钉成缺陷。

### 6.1 建议（20 行，一次解决"不可测"这个根问题）

把页/槽换算抽成**无 TSF / 无 UI 依赖的纯函数**，与 `KeyHandler` 同构（阶段一建议 #11 的具体化）：

```cpp
// src/tsf/PageMath.h  —— 纯函数，仅依赖 Constants.h，测试目标可直接覆盖
namespace noadime::tsf {
/// 页内序号（0 基）→ 全局候选索引；越界返回 -1。
/// 返回 -1 的语义是"本页没有这个序号"，调用方必须放行不吞键（P0-31「不吞键」）。
[[nodiscard]] constexpr int PageSlotToIndex(int page, int slot, int count) noexcept {
  if (page < 0 || slot < 0 || slot >= kPageSize || count <= 0) return -1;
  const int index = page * kPageSize + slot;
  return index < count ? index : -1;
}
}  // namespace noadime::tsf
```

配套：`CompositionSession` 加 `HighlightIndex(int index)`（**绝对索引，不做页内夹取**），
`CommitDigit` 改为

```cpp
const int index = PageSlotToIndex(m_session.PageIndex(), static_cast<int>(input.vk - '1'),
                                 m_session.Candidates().count);
if (index < 0) { return false; }   // 放行不吞键
m_session.HighlightIndex(index);
```

**这个函数一落地，我立刻补上这组表驱动用例（已准备好）**，全部是产品级断言：

| page | slot | count | 期望 `PageSlotToIndex` | 说明 |
|---|---|---|---|---|
| 0 | 0 | 45 | 0 | 首页首项 |
| 0 | 4 | 45 | 4 | 首页按 `5` |
| 0 | 8 | 45 | 8 | 首页末尾 |
| 1 | 0 | 45 | 9 | 第 2 页首项 |
| **1** | **4** | **45** | **13** | **第 2 页按 `5` ← 当前实现必然错成 9** |
| 2 | 8 | 45 | 26 | 第 3 页末尾 |
| 4 | 0 | 41 | 36 | 末页首项 |
| 4 | 4 | 41 | 40 | 末页第 5 项（恰好最后一条） |
| 4 | 5 | 41 | **-1** | 末页不足 9 条 → 放行不吞键 |
| 1 | 8 | 12 | **-1** | 第 2 页只有 3 条 → 放行不吞键 |
| 0 | 9 | 45 | **-1** | slot 超出 `kPageSize` |

**当前状态**：用例已**落盘但未接入构建** —— `tests/test_qa_pagemath.cpp`
（3 条用例：11 行主用例表 / 退化输入 / 与页数公式 1..45 全量交叉校验）。
它**故意**没有写进 `tests/CMakeLists.txt`：在 `PageMath.h` 存在之前接入 = **编译错误**，
而一条编译不过的用例既不能证明缺陷存在、也不能证明被修好，只会污染整套回归。

接入只需一行（Round 2-B 第一件事）：在 `add_executable(noadime-tests ...)` 里加
`test_qa_pagemath.cpp`，然后 `build\x64\Debug\noadime-tests-x64.exe qa_pagemath_` **先跑红**。

**主理人已裁定走本路线并否决**"把 TSF 源码编进测试目标"（会引入 `msctf`/`gdiplus`/`dwmapi`，
在测试 exe 里再造一份 TSF 模块，破坏"唯一实现"）。故本项在 `PageMath.h` 落地前
**不产出红用例，也不产出假测试** —— 这是刻意选择，不是遗漏。

**③ 缺陷本身仍然成立**（静态推演确定，见 `qa-report-round2.md` §5 / `phase1` §5 严重 #2 状态追记），
只是"钉住"这一步缺一个可测的落点。

---

## 七、本次未改动的东西

- 没有为变绿放宽任何断言、没有删除任何用例（变动逐条见 `phase1` §4 追记，含去向说明）。
- 没有改 `data/dict/`、`LICENSES.md`、`scripts/`、`build/dict/`、`thirds/`。
- 桌面 / GUI：**零执行**（无截图、无 SendInput、无剪贴板、无抢焦点）；`build/qa-a4/` 只剩
  `ime-settings-original.json` 只读快照，注入工具已删除且不重建。

---

## 附：可复现命令

```bat
:: 构建（绕开本机 reg.exe 黑名单）
set NA_USE_EXPLICIT_ENV=1
build.cmd x64 debug   nopackage
build.cmd x64 release nopackage
build.cmd x86 release nopackage

:: 跑测试（每个配置先删残留，否则必然红 1 条 —— 见 §2 前提）
del /q build\x64\Debug\tmp\userfreq-basic.bin
del /q build\x64\Release\tmp\userfreq-basic.bin
del /q build\x86\Release\tmp\userfreq-basic.bin
build\x64\Debug\noadime-tests-x64.exe      :: 76/76
build\x64\Release\noadime-tests-x64.exe    :: 76/76
build\x86\Release\noadime-tests-x86.exe    :: 76/76   ← ① 唯一可靠观测点

:: 只看 QA 的 22 条
build\x86\Release\noadime-tests-x86.exe qa_

:: ① 的三条关键证据
build\x64\Debug\noadime-tests-x64.exe qa_max_shuangpin_expansion_fits_letter_bound
build\x64\Debug\noadime-tests-x64.exe qa_segmentable_long_legal_letters_not_silently_false
build\x64\Debug\noadime-tests-x64.exe qa_segmentable_over_hard_bound_never_crashes
```

> 阶段一的 `NA_QA_RUN_KNOWN_DEFECTS=1` 开关**已删除**——两条取证探针已转为默认用例，
> 现在无需任何环境变量即可回归 ①。
