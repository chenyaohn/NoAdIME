# 上游来源变更追踪附录（P2-03）

用途：任何"上游变了"的情况都在这里留痕，避免许可与体积口径在无人察觉时漂移。
每条记录包含：日期、对象、变更内容、对本项目的影响、采取的动作。

---

## A. 当前基线（2026-11-27）

| 对象 | 版本/标识 | 许可 | 使用方式 |
|---|---|---|---|
| rime-ice `base.dict.yaml` | commit `927e1cf1d3eeb9bf4be85e3f684dba4dd485b6f6` | GPL-3.0 | 构建期解析并编译为 `main.dict` |
| rime-ice `8105.dict.yaml` | 同上 commit | GPL-3.0 | 同上 |
| rime-ice `others.dict.yaml` | 同上 commit | GPL-3.0 | 同上 |
| 搜狗双拼键位表 | 两个官方页面，访问日期 2026-11-27 | 事实性数据 | 人工录入 `data/scheme/shuangpin-sogou.txt` |
| 标点全角化集合（Q-1） | 固定常量表 | — | 硬编码于 `KeyHandler::MapPunct` |

基线 commit 的**权威记录位置**是 `data/dict/sources.txt`（构建脚本直接读取）；
本表是它的可读副本，两者不一致时以 `sources.txt` 为准。

---

## B. 变更记录

### B.1 模板

```
### YYYY-MM-DD  <对象>
- 变更：<上游做了什么>
- 影响：<词量 / 体积 / 许可 / 行为>
- 动作：<是否升级 commit；是否重跑 entry_baseline；是否更新 BUILD-NOTES>
- 结论：<通过 / 需产品确认 / 已回退>
```

### B.2 已记录条目

#### 2026-11-27 搜狗双拼键位表（首次录入）

- 变更：首次按官方页面录入 32×32 键位表（声母 3 项 + 韵母 29 项 + 零声母 12 例）。
- 影响：`ShuangpinTable` 由 26×26 扩为 32×32（新增 `;` 行/列），末音节补全枚举上限
  由 26 改为 27 个合法键；`kMaxCodeLen=32` 不变。
- 动作：`data/scheme/shuangpin-sogou.txt` 记录两个来源 URL 与访问日期；
  `tests/data/shuangpin-pairs.txt` 人工逐条推导 53 组并标注推导过程（PM 复核签字后生效）。
- 结论：通过（裁决 A1）。

#### 2026-11-27 分号规则（A6 收紧）

- 变更：原"中文态 + 编码非空 → `;` 进编码"改为"仅当编码长度为奇数 **且**
  `(末位键, ';')` 构成合法音节时才进编码"。
- 影响：`v;` 不再产生死编码；新增"编码非空但无候选 → 先清空再上屏"分支（分支 3）。
- 动作：`KeyHandler::DecideSemicolon` 只用 `SchemeTables::ShuangpinFinalOk`（O(1) 查表）；
  `tests/test_keysink.cpp` 覆盖五分支。
- 结论：通过（主理人追认）。

#### 2026-11-27 体积口径（A2）

- 变更：`< 30 MB` 从硬门槛改为**目标值**；超限不裁词，记录实际体积并豁免。
- 影响：`kDictTargetBytes` 语义变为"目标值，非硬门槛"；构建命令固定 `--no-trim`。
- 动作：`sources.txt` 增加 `entry_baseline` 列；`BUILD-NOTES.md` 增补豁免条款模板；
  `docs/manual-acceptance.md` 用"实际编入数 − baseline ≥ 0"作判据。
- 结论：通过。

#### 2026-11-27 双路解释（D11）

- 变更：新增"全拼与双拼同时生效、无方案开关"。
- 影响：`QueryService::Query` 内部双路解码合并；`Candidate.origin` 仅作同权重次序键。
- 动作：20 个高频全拼词的可判定用例落入 `tests/test_query.cpp`（含 `tang/mang/lang/gang/bang/pang/dang/fang/yang/wang`）。
- 结论：通过（不启用 origin 前置兜底）。

#### 2026-11-27 基线 commit 与许可登记更正（事实纠正）

- 变更：原 A 表登记的 commit `1f3f0a9d5c1b2e4d6a7b8c9d0e1f2a3b4c5d6e7f` 是**顺序占位串**
  （十六进制递增，非真实 commit）；许可登记为 `Apache-2.0` 亦为笔误。
  实测更正为：commit `927e1cf1d3eeb9bf4be85e3f684dba4dd485b6f6`
  （`git ls-remote https://github.com/iDvel/rime-ice.git HEAD`，提交日期 2026-11-11，
  提交信息 `dict(cn): 增改词汇 (#1646)`）；许可 `GPL-3.0`
  （GitHub API `"spdx_id": "GPL-3.0"`，`LICENSE` 文件为 GPLv3 全文）。
- 影响：许可层面无冲突——GPL-3.0 与本项目 GPL-3.0-only 同族、方向兼容（本项目更严格），
  三源词库数据随本项目以 GPL-3.0-only 分发。commit 由占位值变为真实值后，
  `entry_baseline` 必须重新回填（占位值 `0` 会让 A2 判据失效）。
- 动作：同步更正 `data/dict/sources.txt`（3 行 × commit/license）、`scripts/fetch-dict.cmd`
  的 `COMMIT`、`LICENSES.md` §3.1、`data/dict/README-dict-source.md` §1/§3；
  重跑 `scripts\fetch-dict.cmd` 与 `noadime-dict build`，按实测 `parsed=` 回填 `entry_baseline`。
- 结论：通过（主理人实测确认；`docs/DECISIONS.md` 以追加 D 条目方式留痕，不改原条目正文）。

---

## C. 升级上游词库的操作清单

1. 编辑 `data/dict/sources.txt`：更新 `commit`，把 `entry_baseline` 先置 `0`；
2. `scripts\fetch-dict.cmd`；
3. `scripts\build-dict.cmd x64`：读 `build\dict\BUILD-NOTES.txt` 中的 `parsed=` 值；
4. 把 `parsed=` 回填为新的 `entry_baseline`；
5. 重新构建并确认 `parsed == baseline`；
6. 对比体积变化，若超过 30 MB 目标值 → 在 `BUILD-NOTES.md` 记录豁免；
7. 检查上游 `LICENSE` 是否变化；若变化 → 更新 `LICENSES.md` 与本节 A 表；
8. 在本节 B 追加一条记录。

> **禁止**：把 `commit` 写成 `main` / `master` / 分支名。那会让"零裁剪"不可证伪。
