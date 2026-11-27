# NoAdIME

Windows 10/11 本地中英文输入法（TSF 文本服务）。**零网络、零遥测、零广告、零第三方运行时依赖**。

- 全拼与搜狗双拼 **同时生效**，无方案开关、无设置界面（D11 / P0-07）
- 中文标点全角化、`;` 分号按"是否构成合法音节"智能判定（A6）
- 候选窗为分层窗口自绘，支持高 DPI 精确缩放与系统高对比度
- 内置词库来自 rime-ice 三源合并，构建期编译为紧凑二进制
- 许可：**GPL-3.0-only**

---

## 1. 功能范围

| 能力 | 状态 |
|---|---|
| 全拼输入（含末音节补全） | 已实现 |
| 搜狗双拼（32×32 键位表，`;` = `ing`） | 已实现 |
| 双路解释（同一编码同时按全拼/双拼解） | 已实现（D11） |
| 模糊音（zh/z、ch/c、sh/s、n/l、in/ing、en/eng、an/ang） | 已实现，固定 7 组 |
| 错拼容忍（相邻颠倒、漏字母、多字母） | 已实现，带误纠控制 |
| 用户词频（10 万条上限 + LRU 淘汰） | 已实现，独立 `userfreq.bin` |
| 自定义短语（热重载） | 已实现，`custom_phrases.txt` |
| 词典导入（纯文本 / Rime YAML） | 已实现，`import-dict.cmd` |
| 中英态切换（Shift 单按 ≤1s） | 已实现，按 TSF 会话隔离 |
| 分页 / 高亮 / 数字选词 | 已实现，9 项/页，≤5 页 |

**明确不做**：Windows 7、五笔、皮肤、emoji、云输入、上下文智能选词、英文自动纠错、
IMM32 兼容层、`.scel` 解析、键位/候选窗/模糊音配置界面、词频导入导出。

## 2. 构建

### 2.1 工具链

| 工具 | 版本 | 说明 |
|---|---|---|
| Visual Studio 2022 Build Tools | MSVC v143 + Windows 10/11 SDK | 必须 |
| CMake | ≥ 3.21 | 必须 |
| Ninja | ≥ 1.10 | 首选生成器 |
| Git | 任意 | 仅取词阶段需要 |
| NSIS | 3.x | 仅打包阶段需要 |

### 2.2 一键构建

```
build.cmd x64          :: 环境断言 → 配置 → 编译 → 编词库 → 导入表核验 → 单测
build.cmd x86
build.cmd x64 package  :: 额外产出 dist\NoAdIME-1.0.0-setup.exe
```

`build.cmd` 的第 `[0]` 步会打印并校验 `cmake` / `ninja` / `cl` / `makensis` / `git`
版本；任一缺失会打印安装指引并**以错误退出**（不静默跳过，裁决 A4）。

### 2.3 手工构建

```
call "<VS>\VC\Auxiliary\Build\vcvarsall.bat" x64
cmake --preset x64
cmake --build --preset x64
scripts\build-dict.cmd x64
build\x64\Release\noadime-tests-x64.exe
```

### 2.4 产物

| 路径 | 说明 |
|---|---|
| `build\x64\Release\noadime-tsf-x64.dll` | 64 位文本服务 |
| `build\x86\Release\noadime-tsf-x86.dll` | 32 位文本服务（WOW64 宿主） |
| `build\x64\Release\noadime-reg-x64.exe` | 64 位注册助手 |
| `build\x86\Release\noadime-reg-x86.exe` | 32 位注册助手 |
| `build\x64\Release\noadime-dict-x64.exe` | 词库工具（import / build / diag） |
| `build\dict\main.dict`、`scheme.bin` | 编译后的词库与方案表 |
| `dist\NoAdIME-1.0.0-setup.exe` | 安装包 |

## 3. 安装与卸载

### 3.1 安装

1. 运行 `dist\NoAdIME-1.0.0-setup.exe`（需要管理员权限）。
2. 选择安装目录：**拒绝**盘符根目录、`%SystemRoot%`、`Program Files*`、
   `ProgramData`、`Users` 等系统保留路径。
3. 安装器分阶段提交：解包到 `.staging` → 备份旧文件 → 就位 → 注册 x86+x64 → 自检 → 收尾。
   任一步失败会自动回滚到安装前状态并给出错误码。
4. **注销或重启后**，语言列表才会出现 NoAdIME（Windows 语言栏缓存行为）。

### 3.2 卸载

卸载时会**一次性**询问是否删除以下三项用户数据：

- `data\userfreq.bin` —— 用户词频
- `dict\user.dict` —— 已导入词库
- `data\custom_phrases.txt` —— 自定义短语

选「否」→ 三项**全部保留**；选「是」→ 三项**全部删除**。不存在部分删除（A5）。
`dict\main.dict` 属于程序数据，始终随程序删除。

卸载判定口径（AC-12 / A3）：**卸载 → 注销/重启 → 复查**，
要求语言列表无条目、注册表两处（含 WOW6432Node 视图）残留为 0、安装目录残留为 0。

## 4. 词典导入

```
tools\import-dict.cmd "D:\team.dict.yaml"
```

或直接拖文件到 `import-dict.cmd` 上。流程：预检 → 解析 → 三层校验 → 与既有
`user.dict` 合并去重 → 编译 → **预览四类计数 + 首条错误** → 二次确认 → 自检 →
原子替换 → 通知已运行的输入法重载。

支持的格式：

- 纯文本 `.txt`：`词 <TAB/空格> 拼音 <TAB/空格> 权重`
- Rime 词典 `.yaml`：只取 `...` 之后的词条区

限制：单文件 ≤ 100 MB、条目 ≤ 2,000,000、**整批拒绝**（任一条非法则不写入任何东西）。
`.scel` 不支持（明确报错，不猜格式）。

## 5. 已知限制

见 `docs/known-limitations.md`。要点：

- 语言栏/CTF 缓存需要注销或重启才刷新（Windows 行为，不可控）；
- 提权窗口（UAC 桌面）与部分全屏独占游戏中无法显示候选窗；
- UWP/AppContainer 应用的输入支持取决于宿主是否接受 TSF 文本服务；
- 候选窗使用灰度抗锯齿（非 ClearType），避免分层窗口 alpha 冲突产生彩边。

## 6. 源码获取（GPL-3.0 §6 合规）

本项目以 GPL-3.0-only 分发。**对应源码**即本仓库的完整内容，包括：

- 全部 C++ 源码（`src/`）
- 构建脚本与 CMake 配置（`CMakeLists.txt`、`CMakePresets.json`、`build.cmd`、`scripts/`）
- 安装器脚本（`installer/`）
- 方案表源数据（`data/scheme/`）
- 单元测试（`tests/`）

获取方式：从发布页下载对应版本的源码压缩包，或使用与二进制版本相同的 Git tag 克隆仓库。
二进制分发者若修改了代码，必须同样提供修改后的完整源码。

## 7. 文档索引

| 文件 | 内容 |
|---|---|
| `REQUIREMENTS.md` | 需求基线（F/N/P/AC 编号的唯一来源） |
| `docs/PRD.md` | 产品需求文档 |
| `docs/ARCHITECTURE.md` | 架构设计（模块、格式、时序、任务拆分） |
| `docs/DECISIONS.md` | 决策台账（D1~D11 / A1~A6 / U1~U6 / R1~R10） |
| `docs/dict-format.md` | 二进制格式与解析器扩展接口 |
| `docs/manual-acceptance.md` | 手动验收清单 |
| `docs/known-limitations.md` | 已知限制 |
| `docs/licensing-appendix.md` | 上游来源变更追踪 |
| `LICENSES.md` | 许可与第三方来源汇总 |
| `BUILD-NOTES.md` | 构建说明、体积口径、实测性能与豁免条款 |
| `tools/bench/` | 真实词库性能测量工具（开发期工具，**不随安装包分发**），入口 `scripts\bench.cmd` |

## 8. 许可

GPL-3.0-only。全文见 `LICENSE`。第三方来源与许可见 `LICENSES.md`。
