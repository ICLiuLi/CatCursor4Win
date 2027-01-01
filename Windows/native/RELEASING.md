# Windows 发布

Windows 版发布到 `ICLiuLi/Meowse`。可执行文件为 `Meowse.exe`，设置保存在 `%LOCALAPPDATA%\Meowse`。

1. 在 `app.rc` 同步 `CATCURSOR_RELEASE_VERSION` 和 `CATCURSOR_RELEASE_TEXT`，使它们与发布标签一致。
2. 从待发布的提交运行正式构建，核对输出的包、README 和更新日志。GitHub Actions 调用同一个构建入口，发布前核对该提交的 Windows tests 已通过。
3. 按[项目发布规则](../../AGENTS.md#发布)，把完整更新日志交给用户确认。用户已经指定完整内容时直接使用指定文案。
4. 上传 `Meowse-Windows-x64.zip`、SHA-256 文件和 `v1-upgrade` 中的 `Meowse-Windows-x64-Full.zip`。

v1.5.1 同时附上两个旧下载文件名作为兼容链接。旧 ZIP 名分别对应同一份统一包和完整兼容包，解压后都是 `Meowse.exe`。

```powershell
.\Windows\build.ps1
```

构建输出在 `dist/native-realtime-full`。两份 ZIP 都含五只猫和相同的功能。兼容包只改变 EXE 版本资源的包型标记，供仍按完整包检查的旧版更新器匹配。从 v1.5.0 升级使用统一包。新版首次启动会迁移旧设置，安装时也会将已有自启动快捷方式指向新版。

正式构建强制运行动作资源校验、缓存恢复、运行与安装、更新器解包、像素回归、动作加载、缓存模式切换和位图复用测试。开始时清理之前的正式 ZIP，候选 ZIP 用于解包测试，全部通过后才移到正式输出路径。发布使用这次构建输出的文件。

使用 `-Measure` 可在可见且已解锁的桌面上重新测量四档。`-Power` 还会在具备相应硬件传感器的机器上采集功耗。

历史图集版的构建入口在 `Windows/build-legacy.ps1`，用于复现旧版性能数据。
