# NoAdIME 1.1.3 安装器清理修复说明

状态：**源码修改完成；NSIS 已通过警告即错误编译，尚待完整 Explorer/TSF 端到端验收。**

## 1. 1.1.0 故障链

1. 删除模式先逐项删除程序文件和部分用户数据，之后才尝试递归删除整个安装目录。
2. `config\build.ver` 在递归删除前被单独删除；若递归删除因锁定或其它错误未完成，安装目录失去 NoAdIME 识别标记。
3. 后续公共收尾只对 `data`、`dict` 和根目录执行非递归 `RMDir`，非空目录因此残留。
4. 安装器遇到“非空目录且没有 `config\build.ver`”时按未知目录拒绝，形成卸载后不能同路径重装的情况。
5. 1.1.0 的逐文件 `Delete /REBOOTOK` 还会按路径留下重启删除项；在重启前同路径重新安装可能误删新 DLL。

## 2. 1.1.3 源码变更

### `installer/uninstall.nsh`

- 删除模式在注销 TIP、改注册表或删除文件之前验证安装路径、`config\build.ver` 和系统保留目录边界。
- 删除模式在任何破坏性操作前创建 `%ProgramData%\NoAdIME\Cleanup` 唯一哨兵，并在 `HKLM\Software\NoAdIME` 写入 `InstallDir`、`CleanupMarkerPath`、`CleanupMarkerReady=0`、`CleanupPending=1`。
- 删除模式不再逐项删除 `data`、`dict` 或 `config\build.ver`；最终只执行一次 `RMDir /r /REBOOTOK "$INSTDIR"`。
- 若目录仍在且 NSIS reboot flag 已设置，调用 `MoveFileExW(MOVEFILE_DELAY_UNTIL_REBOOT)` 将哨兵删除请求追加到目录删除请求之后；只有该 API 成功并且 `CleanupMarkerReady=1` 写入成功后，才报告“已登记重启清理”。
- 若整目录已经消失，才删除 `HKLM\Software\NoAdIME`；若失败或待重启，保留恢复状态，不会清掉身份标记后继续普通目录清理。
- 保留模式改为按 `payload.list` 精确删除程序文件，移除 `*.dll` / `*.exe` 通配删除，并且不对 TSF DLL 使用 `/REBOOTOK`。DLL 仍被宿主锁定时留在原处，安装预检会阻止同路径覆盖。
- `KEPT-DATA.txt` 创建前确保 `data` 目录存在。

### 1.1.3 补充修复

- 删除模式在需要重启时注册 SYSTEM 权限的 ONSTART 清理任务。任务在下次启动、TSF 宿主加载之前再次删除整个安装目录，解决关机阶段 TSF 迟写导致目录重新出现的问题。
- 安装器的 `RecoverPendingCleanup` 同样可以注册上电清理任务，避免卸载器中断或任务注册失败后恢复路径继续循环。
- 清理状态目录在写入脚本前移除继承 ACL，只允许 SYSTEM 和 Administrators 修改，并拒绝重解析点，避免 SYSTEM 脚本路径被普通用户预创建或替换。
- 安装和卸载使用 `GetFileAttributesW` 检查目录本身，不再用 `*.*` 把空目录误判为已消失。
- `FinalizeInstall` 检查版本文件、卸载注册项、卸载器与快捷方式是否成功创建；失败时进入回滚。
- `RollbackAll` 累积关键恢复错误，不再无条件声称回滚完成。
- 上电清理脚本在删除自身状态目录后才删除计划任务，并检查失败状态。
- 修复 NSIS `DeleteRegValue` 对不存在的可选值设置错误标志、导致全新安装收尾必然失败的问题。
- 回滚会记录升级前的卸载登记；全新安装失败时清除本次创建的注册项和短语样例，覆盖安装失败时恢复旧版本登记。

### `installer/install-commit.nsh` 与 `installer/noadime.nsi`

- 安装启动时检查 `CleanupPending`。旧目录先通过路径安全检查，再根据 `CleanupMarkerReady` 和哨兵是否存在判断是否必须重启。
- `Ready=1` 且哨兵存在：明确要求重启并中止安装。
- `Ready=1` 且哨兵消失：重试普通递归删除并检查结果；残留仍存在则继续阻止安装。
- `Ready=0`：重试 `RMDir /r /REBOOTOK`；若 NSIS 确认有重启删除项，则创建新的唯一哨兵并追加到队列末尾，要求重启。
- `FinalizeInstall` 在新安装成功提交 `InstallDir` 前清除旧的清理状态值。

### `installer/ui-pages.nsh`

- 对 1.1.0 可能留下的“非空、无 `config\build.ver`”旧目录，不再只给出泛化拒绝信息。
- 显示准确目标路径和不可逆警告，默认选择 No；只有用户明确选择 Yes 才执行不带 `/REBOOTOK` 的普通递归清理。遇到锁定文件或清理错误就中止安装，避免旧路径待删项误伤新文件。
- 安装侧原有 `HasDotDot` 的 `IntCmp $R2 $R1 done done` 用法中，NSIS 的参数顺序为 equal / greater / less，less 分支会自然落入扫描循环；它本来就会在 `$R2 < $R1` 时继续，不是本次故障原因，因此没有进行错误的“修复”。

### 版本和文档

- CMake、NSIS、打包输出、README、构建说明和手工验收当前版本号更新为 1.1.3。
- `docs/release-record.md` 保留已有产物指纹，并追加 1.1.3 构建候选说明。

## 3. 关键安全设计

- 绝不直接读写或整体覆盖 `PendingFileRenameOperations`；由 `MoveFileExW` 追加操作。
- 重启哨兵必须由 `GetTempFileName` 在受控 ProgramData 子目录创建，不能使用用户可控的任意路径。
- 哨兵消失只是重启队列处理到屏障的证据；安装器仍会再次检查/删除旧目录，不能单凭哨兵消失就写入新 payload。
- 旧 1.1.0 残留目录没有可靠归属标记，因此必须由用户对确切路径作显式删除确认，且清理不使用 `/REBOOTOK`。
- 保留模式不得留下按同一路径触发的新版本 DLL 删除项。

## 4. 回归测试（Windows 10/11 均执行）

1. 删除模式且 DLL 未锁定：卸载立即移除整个安装目录和 APP_KEY。
2. 删除模式且 TSF DLL 被 Explorer 锁定：写入 `CleanupPending=1`，成功追加哨兵后写 `CleanupMarkerReady=1`，提示重启。
3. 重启前立即同路径安装：哨兵存在，安装器必须中止且不得写 payload。
4. 重启后再安装：哨兵消失后，安装器重试并确认旧目录实际清空。
5. 模拟在 `CleanupPending=1` 后中断：安装器以 `Ready=0` 恢复，重新排入目录删除和新哨兵。
6. 模拟重启后仍有 ACL/占用问题：安装器保留恢复键并中止，不报告成功。
7. 保留模式：`data`、`dict\user.dict`、`config\build.ver` 保留；程序文件按精确清单删除。
8. 保留模式下 DLL 仍被锁定：不安排 DLL 延迟删除；同路径安装因写打开检查而中止，重启释放后可重试。
9. 旧 1.1.0 残留目录：目录页默认 No；明确 Yes 才删除确切目标的全部内容；清理失败中止。
10. 检查 `PendingFileRenameOperations`：目录删除请求在前，唯一哨兵请求在后；禁止手工覆盖该 `REG_MULTI_SZ`。
11. 在 Windows 10/11 中持续产生词频更新并执行删除卸载；重启后若有迟到写入留下目录残留，安装器必须继续阻止覆盖并重试清理。

## 5. 构建/验收限制

`scripts\package.cmd` 已能在本机完成 NSIS 编译和签名。真实 Explorer/TSF 文件锁、SYSTEM 清理任务、重启顺序和同路径重装仍须在 Windows 10/11 测试机按 `docs/manual-acceptance.md` 的 U11–U23 验收后再发布。
