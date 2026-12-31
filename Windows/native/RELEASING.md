# Windows 发布

v1.5.0 发布到现有的 `ICLiuLi/CatCursor4Win`。可执行文件名继续使用 `CatCursor.exe`，用户设置仍保存在 `%LOCALAPPDATA%\CatCursor`。

1. 在 `app.rc` 同步 `CATCURSOR_RELEASE_VERSION` 和 `CATCURSOR_RELEASE_TEXT`，使它们与发布标签一致。
2. 运行构建及测试，核对包、README 和更新日志。功耗和桌面性能原始记录随版本保留。
3. 按[项目发布规则](../../AGENTS.md#发布)，把完整更新日志交给用户确认。使用确认后的文案发布。
4. 上传 `CatCursor-Windows-x64.zip` 和 SHA-256 文件。v1.5.0 还上传 `v1-upgrade` 中的 `CatCursor-Windows-x64-Full.zip`。

```powershell
.\Windows\build.ps1 -Test -CompatibilityAsset
```

构建输出在 `dist/native-realtime-full`。两份 v1.5.0 ZIP 都含五只猫和相同的功能。兼容包只改变 EXE 版本资源的包型标记，供旧版更新器匹配。v1.5.0 两份包的「检查更新」都读取 `CatCursor-Windows-x64.zip`。从 v1.4.3 直接升级到以后版本的用户，可以先通过 v1.5.0 的兼容入口更新，也可以手动下载最新的 ZIP。

`-Test` 覆盖发布包解包校验、更新对话框、低功耗安装、缓存、设置和动作。使用 `-Measure` 可在可见且已解锁的桌面上重新测量四档。 `-Power` 还会在具备相应硬件传感器的机器上采集功耗。

之前的图集打包脚本仍在 `Windows/build-legacy.ps1`，供历史性能数据复现。将来如果迁移仓库和程序名，再为新包确定版本、文件名、配置迁移及兼容测试。
