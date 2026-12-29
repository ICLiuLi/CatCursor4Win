# Windows 仓库迁移

1. 先在 `ICLiuLi/CatCursor4Win` 发布包含新更新器的版本。用比旧版高的版本号，保持两种 ZIP 的旧文件名，ZIP 第一项仍为 `CatCursor.exe`。这样已安装旧版的用户能先收到这次更新。
2. 发新仓库首个版本时，在 `app.rc` 更新 `CATCURSOR_RELEASE_VERSION` 和 `CATCURSOR_RELEASE_TEXT`，并将随包说明里的版本号一并更新。从项目根目录运行 `.\Windows\build.ps1 -Package Both -Meowse`，把两种包发布到 `ICLiuLi/Meowse`。正式 Release 的标签须与 EXE 版本一致，且高于迁移版。
3. 新仓库保留构建脚本生成的 `Meowse-Windows-x64.zip` 和 `Meowse-Windows-x64-Full.zip` 文件名，ZIP 第一项须为 `Meowse.exe`。测试精简版、完整版和「更新为完整包」三条路径。

迁移版的「检查更新」会优先寻找新仓库中版本更高、包型相符的正式发布，用户可以直接更新到新仓库的最新版。新仓库没有合适的发布包或暂时无法连接时，继续查旧仓库。采用 `-Meowse` 构建的版本只从新仓库检查更新。

升级时，标准文件名 `CatCursor.exe` 会换成 `Meowse.exe`。新版成功启动前会保留原程序。如果安装目录已有同名 `Meowse.exe`，更新器会沿用当前 EXE 的文件名。

小版本继续使用 `%LOCALAPPDATA%\CatCursor`。只有用 `-Meowse` 构建的版本才会在首次启动时把旧设置复制到 `%LOCALAPPDATA%\Meowse`。已有的 Meowse 设置优先，旧目录保留。安装位置和原来的自启动目标在新版成功初始化时更新。临时运行便携副本时保留原安装位置和自启动目标。

手动打开更高版本的压缩包时，程序会检查已记住的位置、旧版自启动快捷方式、同目录下的旧程序和正在运行的 CatCursor。用户选「更新已安装版本」后才关闭旧版并替换。较早的便携用户如果没有这些记录，可在开机自启动的目录选择框里选择旧程序所在目录。

旧仓库应继续保留迁移版和两种安装包，方便隔了一段时间才来更新的用户。

## 发布前测试

按[项目发布规则](../../AGENTS.md#发布)同步 README 和更新日志，把本次更新日志发给用户确认，再发布正式版。

在 Windows 项目根目录运行 `.\Windows\tests\run.ps1`。脚本构建两种包，验证安装、迁移、回滚、自启和动画设置，并各跑 60 FPS、120 FPS 的性能自测。报告写入 `dist/test-results/performance.md`，原始数据写入同目录的 `performance.json`。测试用独立目录和快捷方式，性能自测使用独立配置目录。

平时跑测试时，本地版本默认取原始历史里最近一次正式发布的补丁号加一。可以用 `-PerformanceVersion v1.5.0` 指定本次版本。加 `-RecordPerformance` 会把本地实测写入历史，原有正式发布的数据会保留。

发布前在同一台 Windows 机器上更新 EXE 版本号，再运行以下命令记录正式版实测。

```powershell
.\Windows\tests\run.ps1 -RecordPerformance -ReleasePerformance
```

正式版号取自两种包的 EXE 版本。随发布提交 [PERFORMANCE.md](../../PERFORMANCE.md) 和 [performance-history.json](../tests/performance-history.json)。报告仅展示最新记录和上一正式版。原始记录保留已测的各版本，同版本同类型重跑会更新对应记录。

| 测试部分 | 覆盖内容 |
| --- | --- |
| 发布包和更新源 | 两种品牌与包型的 ZIP 首项、跨仓库选包、旧仓库回退、校验失败和取消 |
| 安装器 | 便携保存、自启安装、同名冲突、旧版替换、启动失败回滚 |
| 原生运行 | 小版本保留旧配置、Meowse 首次复制配置、便携副本保留原自启、透明度和紧密跟随 |
| 性能 | FPS、活跃帧间隔、CPU、峰值私有内存、峰值工作集和 EXE 大小 |

本地只跑回归时可以加 `-SkipBenchmark`。GitHub Actions 会在 Windows 源码、动作资源或测试变更时运行同一套脚本，在任务摘要显示 Markdown 报告，并保留 Markdown 和 JSON。发布前可再用真实的新仓库 Release 验证应用内的网络下载。
