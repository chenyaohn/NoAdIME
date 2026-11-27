# 性能测量与记录模板（P0-42 验收用）

> 本文件是**测量脚本说明 + 记录模板**，不是历史结果。每次发布前按下列步骤实测并填表。
> 禁止把"未测量的估算"写进结论栏。

## 1. 硬指标与目标值

| 编号 | 指标 | 类型 | 判据 |
|---|---|---|---|
| N-05 | 按键到候选显示 | 硬 | P95 < 30 ms |
| N-06 | 冷启动（首次按键到可用） | 硬 | < 100 ms |
| N-07 | 常驻内存 | 硬 | < 50 MB |
| P0-42-a | 安装体积 | **目标值** | < 30 MB（超限不判失败，需记录豁免） |
| P0-42-b | 编入条目数 | 硬 | 实际编入数 − `entry_baseline` ≥ 0 |

## 2. 测量步骤

### 2.1 按键延迟（N-05）

1. 安装 Release 版（`build.cmd x64` + `scripts\package.cmd`）。
2. 打开记事本，切换到 NoAdIME，输入 200 次随机双字词（含 `nihao`、`nihk`、`m;` 等边界样本）。
3. 用 ETW 或 WPA 采样 `noadime-tsf` 的 `OnTestKeyDown → CandidateWindow::Present` 区间。
4. 记录 P50 / P95 / 最大值。

### 2.2 冷启动（N-06）

1. 结束所有宿主进程，等待 5 秒。
2. 打开记事本并立即按第一个键，记录到候选窗可见的时间。
3. 重复 5 次取最大值。

### 2.3 常驻内存（N-07）

```
tasklist /fi "imagename eq notepad.exe" /fo list
```
记录同一宿主在"加载 NoAdIME 后输入 20 个词"的 Working Set。

### 2.4 体积与条目数（P0-42）

```
scripts\ci\check-imports.cmd x64
scripts\build-dict.cmd x64
powershell -c "Get-ChildItem build\dict | Select-Object Name,Length"
```

同时读取 `build\dict\BUILD-NOTES.txt` 里的三源 `parsed=` / `baseline=` 行。

## 3. 记录模板

| 项 | 机器 / 版本 | 实测值 | 结论 |
|---|---|---|---|
| 按键延迟 P95 | | | |
| 冷启动 | | | |
| 常驻内存 | | | |
| main.dict 体积 | | | |
| scheme.bin 体积 | | | |
| 程序文件合计 | | | |
| 三源编入数 vs baseline | | | |
| 体积豁免是否触发 | | | |

## 4. 结论

- 硬指标全部达标 → `PASS`
- 任一硬指标未达标 → `FAIL`，附 WPA 截图与优化假设
- 仅体积目标值超限 → `PASS（含豁免）`，并在 `BUILD-NOTES.md` 写明实际体积
