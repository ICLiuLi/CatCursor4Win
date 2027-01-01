# 猫猫光标 · Windows

当前版本用原生 C++ 绘制五只猫。支持 Windows 10 2004 及以上和 Windows 11（x64）。直接解压运行 `CatCursor.exe`，也可以从 ZIP 试用。

右键托盘图标即可选择普通 60 帧、高帧率 120 帧、低功耗 30 帧或低功耗 60 帧。两个低功耗档共享本地缓存，首次开启时会提示预计空间。用户选择安装目录并安装成功后会启用选中的档位。

设置和安装记录位于 `%LOCALAPPDATA%\Meowse`。从 CatCursor 升级时会迁移已有设置。「检查更新」可原地更新已解压的程序，从 ZIP 启动时可选择新版的保存位置。手动打开新版也可以替换已识别的原安装位置。安装助手启动新版时，程序会清空动画缓存，帧在用到时重新生成。同版本重新下载也会清空缓存。

## 构建和测试

在 Windows x64 上用 PowerShell 7 运行。在 `-Toolchain` 后指定 LLVM-MinGW x64 UCRT 的解压目录。构建时还需要 Python 3（`py -3` 或 `python`），仅使用标准库。原始 DV01 动作文件保留在源码目录，构建脚本将压缩表和差异表写入输出目录的 `motion` 文件夹，打包后由 C++ 按块解压到姿势表。

```powershell
.\Windows\build.ps1 -Toolchain 'C:\Tools\llvm-mingw-20261215-ucrt-x86_64' -Test
```

默认构建输出 `dist/native-realtime-full/CatCursor-Windows-x64.zip`。加 `-Test` 运行回归测试，`-Measure` 增加桌面合成测试。带有 Windows RAPL 和 NVIDIA NVML 的测试机可用 `-Power` 同时采集功耗。

[发布说明](RELEASING.md) · [性能报告](../../PERFORMANCE.md) · [使用说明](../../README.md)
