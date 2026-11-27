# 上游词库来源说明（F-10 / A2）

本项目的内置词库由第三方开源词典合并编译而成。**仓库不存放词典正文**（体积与许可双重考虑），
只保存构建脚本与锁定信息，由构建期拉取并编译为紧凑二进制 `main.dict`。

## 1. 来源

| 源 | 上游仓库 | 用途 | 许可 |
|---|---|---|---|
| `base` | [rime-ice](https://github.com/iDvel/rime-ice) `cn_dicts/base.dict.yaml` | 常用词主干 | GPL-3.0 |
| `8105` | 同上 `cn_dicts/8105.dict.yaml` | 通用规范汉字 8105 字表覆盖 | GPL-3.0 |
| `others` | 同上 `cn_dicts/others.dict.yaml` | 补充分词、专名 | GPL-3.0 |

锁定 commit 与条目基线见 `sources.txt`。**禁止**把分支名当 commit 使用。

## 2. 获取与编译

```
scripts\fetch-dict.cmd          :: 按锁定 commit 拉取到 thirds\rime-ice 并校验
scripts\build-dict.cmd x64      :: 合并三源 + 编译 scheme.bin → build\dict\
```

产物：

- `build\dict\main.dict` —— 只读主词库，随程序安装与删除；
- `build\dict\scheme.bin` —— 方案表（音节 / 拆解 / 模糊映射 / 双拼 32×32 表）；
- `build\dict\BUILD-NOTES.txt` —— 体积、条目数、三源 `parsed` 值（验收证据）。

## 3. 许可合规

- 本项目代码与词库数据均为 **GPL-3.0-only**；上游 rime-ice 为 **GPL-3.0**，
  与本项目同族、方向兼容（本项目"only"更严格），三源词库数据随本项目以
  GPL-3.0-only 分发；两者通过"独立数据文件 + 运行时读取"的方式组织，
  不构成"源码混用"式的许可冲突；
- 完整上游清单与许可原文索引见 `LICENSES.md` 与 `docs/licensing-appendix.md`；
- 若上游变更许可，必须更新 `docs/licensing-appendix.md` 并重新评估分发方式。

## 4. 体积口径（裁决 A2）

- `< 30 MB` 是**目标值**，不是硬门槛；
- 超限时**不裁任何条目**，改为在 `BUILD-NOTES.md` 记录实际体积与豁免条款；
- 可证伪的"零裁剪"判据是：`实际编入数 − entry_baseline ≥ 0`，逐源比对。

## 5. 不在范围内

- `.scel`（搜狗细胞词库）**不支持**：需要解析私有二进制格式，且涉及词库版权；
  导入时明确返回"暂不支持"，不做格式猜测。
- 不做云端词库、不做词库在线更新（N-19：运行期零网络）。
