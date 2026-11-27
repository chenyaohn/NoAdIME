# 二进制格式与解析器扩展接口（P2-01）

本文档面向两类读者：
1. 需要读/写 `main.dict`、`user.dict`、`scheme.bin`、`userfreq.bin` 的工具作者；
2. 想新增词典格式的贡献者（只需实现 `IDictParser`）。

**唯一真相**是 `src/core/dict/DictFormat.h`。该文件用 `#pragma pack(push,1)` 与
`static_assert(offsetof(...))` 锁定每个字段的偏移；本文档与之不一致时，以头文件为准。

---

## 1. `main.dict` / `user.dict`

### 1.1 整体布局

```
[0,   128)  DictHeader
wordPoolOff .. +wordPoolBytes   词条文本池（UTF-8，不以 '\0' 结尾）
wordLenOff  -> u16[entryCount]  每条词条字节长度
wordOffOff  -> u32[entryCount]  每条词条在 wordPool 中的偏移
weightOff   -> u32[entryCount]  每条词条权重
postingOff  -> PostingBlock[] + u32[]（wordId）
slotOff     -> u32[slotCount]   槽值 = posting 块相对 postingOff 的偏移，0 = 空
keyPoolOff  -> 拼音键池（以 '\0' 结尾的 ASCII）
[fileSize-4, fileSize)          尾部 CRC-32（覆盖 [0, fileSize-4)）
```

### 1.2 `DictHeader`（128 字节）

| 偏移 | 类型 | 字段 | 说明 |
|---|---|---|---|
| 0 | `char[8]` | `magic` | `"NOADDICT"` |
| 8 | `u16` | `verMajor` | 当前 1 |
| 10 | `u16` | `verMinor` | |
| 12 | `u32` | `headerSize` | 128 |
| 16 | `u32` | `flags` | bit0 词条去重、bit1 共享后缀、bit2 多拼音 |
| 20 | `u32` | `reserved0` | |
| 24 | `u64` | `fileSize` | 含尾部 CRC |
| 32 | `u32` | `entryCount` | 去重后的词条数 |
| 36 | `u32` | `postingCount` | posting 块数（= 键数） |
| 40 | `u32` | `keyCount` | |
| 44 | `u32` | `slotCount` | 2 的幂 |
| 48 | `u32` | `wordPoolOff` | |
| 52 | `u32` | `wordPoolBytes` | |
| 56 | `u32` | `wordLenOff` | |
| 60 | `u32` | `wordOffOff` | |
| 64 | `u32` | `weightOff` | |
| 68 | `u32` | `postingOff` | |
| 72 | `u32` | `postingBytes` | |
| 76 | `u32` | `slotOff` | |
| 80 | `u32` | `keyPoolOff` | |
| 84 | `u32` | `keyPoolBytes` | |
| 88 | `u32` | `buildTimeUnix` | 秒 |
| 92 | `u32` | `sourceFlags` | bit0 base、bit1 8105、bit2 others、bit3 用户导入 |
| 96 | `char[16]` | `sourceNote` | 来源短标记 |
| 112 | `u32` | `headerCrc32` | 覆盖 `[0,112)` |
| 116/120/124 | `u32` | `reserved1..3` | 必须为 0 |

### 1.3 `PostingBlock`（16 字节）

| 偏移 | 类型 | 字段 |
|---|---|---|
| 0 | `u32` | `keyOff`（相对 `keyPoolOff`） |
| 4 | `u32` | `wordCount` |
| 8 | `u32` | `wordIdsOff`（相对 `postingOff`） |
| 12 | `u32` | `flags`（bit0 = 权重降序已排序，bit1 = 多拼音） |

**不变量**
- 槽值 0 表示空槽，否则等于 `kPostingFirstOffset(16) + index * 16`；
- posting 内的 `wordIds` 按权重降序；
- 同一个词的多个拼音共用同一个 `wordId`。

### 1.4 键哈希与探测

```cpp
u32 DictHashKey(StringView letters);   // = FNV-1a 32
slot = hash & (slotCount - 1);
while (slot 非空) { 比较 keyPool 字符串; slot = (slot + 1) & (slotCount - 1); }
```

索引键是**无分隔符的整串全拼字母**（D4）。这是 D11"双路解释零污染"的基础：
`tang` 的双拼解 `taneng` 在词库里没有对应整词条目，因而查不到 posting。

---

## 2. `scheme.bin`

```
magic "NOADSCH1" | u16 verMajor | u16 verMinor | u32 sectionCount
Section 目录：{ u32 type; u32 off; u32 bytes } × sectionCount
tail: u32 crc32
```

| type | 节 | 内容 |
|---|---|---|
| 1 | `SyllableList` | `u16 count`；每项 `u16 strOff` → ASCII 音节 |
| 2 | `SyllableHash` | `u32 slots`；`u32[slots]` = `syllId+1`（0 = 空） |
| 3 | `SyllableSplit` | `u16 count`；每项 `{u8 initialLen; u8 finalLen; u16 syllId}` |
| 4 | `FuzzyMap` | `u16 count`；每项 `{u16 alt[3]; u8 altCount; u8 reserved}` |
| 5 | `PrefixIndex` | 26 项 `{u16 start; u16 count}` → `u16 syllId[]` |
| 6 | `ShuangpinTable` | `u8 rows; u8 cols; u16[rows*cols]` = syllId（0 = 非法） |
| 7 | `ShuangpinMeta` | `u8 zeroInitialKey; u8 maxCodeLen; reserved` |

`ShuangpinTable` 为 **32×32**（`a`–`z` + `;`，按 32 对齐），索引顺序由
`SchemeTables::KeyIndex()` 决定：`a-z` → 0..25，`;` → 26。

分号判定（A6）就是一次矩阵下标：
`ShuangpinFinalOk(key) := ShuangpinTable[KeyIndex(key)][KeyIndex(';')] != 0`。

---

## 3. `userfreq.bin`

```
magic "NOAUFREQ" | u16 ver | ... | u32 dirCount | u32 dirOff | u32 recOff
| u32 textOff | u32 textBytes | u32 payloadCrc32
Dir      : UserFreqDirEntry[dirCount]   { u64 codeHash; u32 recOff; u32 recCount; }
Records  : UserFreqRecord[]             { u64 wordHash; u32 weight; u32 lastUsed; u32 textOff; }
TextPool : 每项 1 字节长度前缀 + UTF-8 正文
```

**不变量**
- `Dir` 按 `codeHash` 升序；
- 同一 `codeHash` 的记录在 `Records` 中连续；
- 块内按 `weight` 降序；
- `payloadCrc32` 覆盖 `[40, end)`；
- 上限 100,000 条，超限按 LRU 一次淘汰 5%。

---

## 4. 新增词典格式（P2-01 扩展点）

### 4.1 接口

```cpp
class IDictParser {
 public:
  virtual ~IDictParser() = default;
  virtual const char* Name() const noexcept = 0;
  virtual bool CanHandle(const std::wstring& path, StringView head) const noexcept = 0;
  virtual ParseOutcome Parse(const ParseContext& context) const = 0;
};
```

### 4.2 步骤

1. 新建 `src/tools/dictc/parsers/MyFormatParser.h/.cpp`，实现 `IDictParser`；
2. 在 `ParserRegistry::ParserRegistry()` 里 `Register(std::make_unique<MyFormatParser>())`；
3. 补 `tests/test_import.cpp` 的合法/非法样例；
4. 在 `docs/licensing-appendix.md` 记录该格式的来源与许可（若来自第三方）。

### 4.3 硬约束

- 解析器**只做解析**，不做校验、不做去重、不写文件（校验在 `DictValidator`，
  写入只有 `DictCompiler` 一份实现）；
- 任何非法输入 → 返回非 `Ok` 的 `ErrorCode`，**整批拒绝**；
- 不得引入第三方库（N-23）；
- `truncatedByLimit = true` 时调用方必须整批放弃（Q-6：不分块导入）。

### 4.4 明确不支持

`.scel`（搜狗细胞词库）：`ParserRegistry::Pick` 直接返回 `nullptr` +
`ErrorCode::UnsupportedFormat`，**不做格式猜测**。
