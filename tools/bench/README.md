# tools/bench — 真实词库性能测量（开发期工具）

> **不随安装包分发。** `tools/` 是源码目录，`package.cmd` 只收 `build\<arch>\` 下的产物，
> 这个工具需要时手动编译（或用 `scripts\bench.cmd`）。它不是产品表面，也没有 CLI 契约承诺。

## 为什么单独做一个可执行文件

单测用的是 `TestEnv` 现场生成的小 `main.dict`（几十条断言够用），
而下面这两条判据**只有在真实词库上才有意义**：

- 单次查询延迟 P95 < 30 ms
- 常驻内存 < 50 MB

真实词库是 550,643 条 / 30,148,162 B。把这种东西塞进单测会把每条用例拖成秒级，
所以测量单独成工具。

它走的是与 TSF DLL **完全相同**的生产路径：

```
EngineHost::SetPathsForTools(...)   // 仅开发期工具使用，注入词库路径
EngineHost::EnsureLoaded()
QueryService::Query(code)
```

**不另写"专供测量"的查询捷径**——那样量出来的数不代表产品行为。

### `EngineHost::SetPathsForTools` 的约束（重要）

这个内部 API **只为这个工具存在**，生产路径从不调用：

- 只在**首次 `EnsureLoaded()` 之前**生效；已加载后调用返回 `false` 且无任何副作用
  （单元测试 `engine_paths_injection_only_before_load` 钉住这条）。
- **不导出**：不进 `.def`、不加 `extern "C"`、不出现在任何安装包产物里
  （`noadime-tsf.def` 只导出 4 个 COM 入口）。
- **不要**用它做"运行期热切词库"——热重载走 `EngineHost::ReloadAll`，
  那条路径有自己的锁与原子换手；混用会与查询并发撞车。

之所以需要它：`Paths::Get()` 只认 exe 同级目录，没有注入就只能把 exe 摆到词库旁边，
工具就不可复用，"可复现"变成空话。替代方案（`--install-dir`）是把目录约束转嫁给调用方，更脏。

## 怎么跑

```cmd
scripts\bench.cmd                          :: x64 + build\dict\main.dict，20 词 × 200 轮
scripts\bench.cmd x64 --sweep              :: 再穷举全部 1..3 字母码，逼近 working set 上界
scripts\bench.cmd x86                      :: 32 位构建（需要先跑 build.cmd x86 release）
scripts\bench.cmd --dict D:\tmp\other.dict --scheme D:\tmp\scheme.bin
```

前置条件：先跑过 `build.cmd <arch> release`（要 `build\<arch>\lib\*.lib` 里的 Release 静态库）。
脚本会自己调 `cl`，产物在 `build\bench\noa-bench-<arch>.exe`。

参数：

| 参数 | 默认 | 说明 |
|---|---|---|
| `--dict <path>` | `build\dict\main.dict` | 被测的真实词库 |
| `--scheme <path>` | `<dict 所在目录>\scheme.bin` | 方案表 |
| `--codes <file>` | 内置 20 条常用码 | 一行一个码，`#` 开头为注释 |
| `--iterations N` | 200 | 每个码跑几轮 |
| `--sweep` | 关 | 穷举全部 1..3 字母码（18,278 次） |

**不需要复制 30 MB 词库**：路径是参数传进去的。
（早先的本地探针曾在 `build\` 下用硬链接把 `main.dict` 映射到 exe 同级目录，
那是为了绕开 `Paths::Get()` 只认 exe 同级目录的限制；现在路径注入之后没这个必要了。）

## 读数的三个坑

1. **`workingSet` 不是常驻成本，`commit` 才是。**
   词库是 `mmap` 惰性映射：只有**被触碰**的页才计入 working set，
   而且那些页是 file-backed、系统随时可回收。所以 working set 报的是
   "**已经踩过的页的上界观测值**"，会随"踩过多少键"变；`commit` 才是硬成本。
2. **只跑 20 个词会低估长跑宿主。**
   实测：20 词 × 200 轮后 working set 约 14.6 MiB，而穷举 1..3 字母码之后是 37.98 MiB。
   要看内存水位就加 `--sweep`；只看 14.6 会得出"很省"的错误结论。
3. **这是最好情况，不是最坏情况。**
   单线程、热文件缓存、空载机器。30 ms 这条判据真正要防的是冷启 / 高负载 /
   杀软扫目录那一类场景，本工具**不覆盖**那些条件，报 PASS 不等于那些场景也 PASS。

## 内置的 20 条码为什么是这个集合

里面故意留了 `a` / `shi` / `zhong` 这种**倒排链最长**的单字短码当最坏档。
只挑 `nihao`、`pengyou` 这类长码，P95 会被系统性低估。
