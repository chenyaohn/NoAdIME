# NoAdIME 许可证与第三方来源（P0-54）

NoAdIME 本体：**GNU General Public License version 3 only**（GPL-3.0-only）。
全文见仓库根目录 `LICENSE`。

## 1. 本体

| 项 | 内容 |
|---|---|
| 项目 | NoAdIME —— Windows 10/11 本地中英文输入法 |
| 许可 | GPL-3.0-only（**不含** "or later"） |
| 版权 | Copyright (C) 2026 NoAdIME contributors |
| 源码获取 | 见 `README.md` 第 6 节（P0-55：源码可获取性声明） |

选择 GPL-3.0-only 而非 "or later" 的理由：本项目不引入任何需要升级许可版本的
第三方代码（N-23 零第三方运行时依赖），锁定 v3 可让合规边界保持确定。

## 2. 第三方运行时依赖

**无**。运行时只链接 Windows 自带的系统 DLL：

`kernel32` `user32` `gdi32` `gdiplus` `advapi32` `shell32` `shlwapi` `ole32`
`oleaut32` `uuid` `version` `shcore` `comctl32`

说明：`msctf.dll`（TSF 运行时）**不在导入表内**——本项目的 TSF 交互全部走 COM
（`CoCreateInstance` 激活 `CLSID_TF_ThreadMgr`），由系统在运行期加载，因此不需要
`msctf.lib`（Windows SDK 10.0.26100.0 也已不再随附该导入库）。

该清单由 `scripts\ci\check-imports.cmd` 用 `dumpbin /imports` 机器校验（P0-50/P0-52）：
禁止出现网络（`ws2_32`/`wininet`/`winhttp`/`urlmon`）、数据库（`sqlite3`/`odbc32`/`oledb32`）、
脚本引擎（`jscript`/`vbscript`/`chakra`）等导入。

构建期工具链（**不随产品分发**）：MSVC v143、Windows SDK、CMake、Ninja、NSIS、Git。

## 3. 数据与素材

### 3.1 内置词库（构建期合并，不随仓库分发正文）

| 上游 | 文件 | 许可 | 说明 |
|---|---|---|---|
| [rime-ice](https://github.com/iDvel/rime-ice) | `cn_dicts/base.dict.yaml` | GPL-3.0 | 常用词主干 |
| 同上 | `cn_dicts/8105.dict.yaml` | GPL-3.0 | 通用规范汉字表覆盖 |
| 同上 | `cn_dicts/others.dict.yaml` | GPL-3.0 | 补充分词 |

> **许可证兼容性说明**：rime-ice 为 GPL-3.0，与本项目 GPL-3.0-only 同族、方向兼容
> （更严格一方向），三源词库数据随本项目以 GPL-3.0-only 分发。
> 依据：GitHub API 对 `iDvel/rime-ice` 返回 `"spdx_id": "GPL-3.0"`，其 `LICENSE`
> 文件为 GPLv3 全文（2026-11-27 实测核对，此前登记为 Apache-2.0 系笔误）。

- 使用方式：**读取并编译为自有二进制格式**（`main.dict`），不做代码级链接，
  不修改上游文件后回分发；
- 锁定 commit 与条目基线：见 `data/dict/sources.txt`；
- 获取方式：`scripts\fetch-dict.cmd`（构建期下载，不进入版本库）；
- 许可原文：随上游仓库分发，见其 `LICENSE` 文件。

### 3.2 搜狗双拼键位表

| 项 | 内容 |
|---|---|
| 内容 | 声母 3 项 + 韵母 29 项 + 零声母 12 例的**键位对应关系**（事实性数据） |
| 来源 | `https://shouji.sogou.com/bangzhu.php?pid=5&cid=99`、`https://pinyin.sogou.com/help.php?list=4&q=2` |
| 访问日期 | 2026-11-27 |
| 收录位置 | `data/scheme/shuangpin-sogou.txt` |
| 说明 | 键位对应关系属不可版权化的功能性事实；本项目**未复制** rime-ice 的 `double_pinyin_sogou` 配置，仅在其上做交叉核对（裁决 A1） |

### 3.3 汉字与标点

不内嵌任何字体文件；候选窗使用系统字体 `Microsoft YaHei UI`（缺失回退 `Segoe UI`）。

### 3.4 图标

`assets\noadime.ico` 为本项目原创，随项目以 GPL-3.0-only 分发。

## 4. 合规检查清单

- [x] 每个源文件含 `SPDX-License-Identifier: GPL-3.0-only` 头
- [x] `LICENSE` 为 GPL-3.0 全文（非摘要）
- [x] 运行期无网络、无遥测、无广告（N-19/N-20）
- [x] 无第三方运行时 DLL（`check-imports.cmd` 门禁）
- [x] 上游词库保留原许可并注明来源与锁定 commit
- [x] `README.md` 提供源码获取方式（GPL-3.0 §6 / P0-55）
- [x] 卸载不删除用户数据，除非用户在一次确认中明确选择删除（N-17 / A5）
