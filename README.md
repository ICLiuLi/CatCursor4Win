<p align="center"><img src="Assets/AppIcon.png" width="136" alt="黑猫伸爪推着一团金色毛线"></p>
<h1 align="center">猫猫光标</h1>

<p align="center">一只追着鼠标跑、会推毛线球，也会找地方睡觉的小猫。</p>
<p align="center"><a href="https://github.com/ICLiuLi/CatCursor4Win/releases/latest">下载 Windows 版</a> · <a href="https://github.com/SpaceX-Vision/CatCursor/releases/latest">下载 macOS 版</a> · <a href="#从源码构建">从源码构建</a> · <a href="LICENSE">MIT 许可</a></p>

## 和小猫互动

**红点中心就是点击位置。** 小猫在旁边追着跑，点击、选字和拖动仍由指针所在的应用处理。

| 操作 | 小猫的反应 |
| --- | --- |
| 移动指针 | 跟在红点旁边走，拉开距离时跑起来 |
| 单击左键、右键或中键 | 分别用左爪、右爪或双爪拍一下 |
| 按住左键拖动 | 隐藏红点并推起毛线球。松手后红点恢复，毛线球继续滚动并淡出 |
| 滚动滚轮（Windows） | 原地翻滚，动作结束后再追过去 |
| 快速左右晃动鼠标（Windows） | 原地转到眩晕，站稳后再追向最新的指针位置 |
| 悬停在托盘或菜单栏图标上 | 查看近期动画帧率。macOS 还显示最长帧间隔 |

### Windows 的步态和睡姿

- **移动和推球**会随速度切换小碎步、慢走、快走和跑步。停步后，小猫稍等一会儿就会走回休息点坐下。

  <img src="Assets/preview/run.png" width="46%" alt="黑猫跑起来"> <img src="Assets/preview/push-yarn.png" width="46%" alt="橘猫推毛线球">

- **休息时**先坐一会儿，再起身慢慢转一圈，抬着头趴下。黑猫和橘猫会有不同的表现。此时移动鼠标，小猫会直接起身跟上。

  <img src="Assets/preview/black-loaf.png" width="46%" alt="黑猫揣手趴着"> <img src="Assets/preview/orange-rest.png" width="46%" alt="橘猫伸着前爪趴下">

- **入睡时**会缓缓低头、收爪并蜷起身体。隔一段时间后，小猫会换成更放松的睡姿。

  <img src="Assets/preview/curled-sleep.png" width="46%" alt="黑猫蜷着睡觉"> <img src="Assets/preview/belly-up-sleep.png" width="46%" alt="橘猫露出肚皮仰睡">

- **醒来时**小猫会伸个懒腰，有时还会慵懒地多伸展一会儿，再慢慢跟上。

  <img src="Assets/preview/front-stretch.png" width="46%" alt="橘猫压低胸口伸前爪"> <img src="Assets/preview/rear-stretch.png" width="46%" alt="黑猫同时伸展两条后腿">

## 设置与刷新率

两平台都能切换黑猫、橘猫和小、中、大三档尺寸。随时可从托盘或菜单栏暂停、恢复或退出。

| 功能 | Windows | macOS |
| --- | --- | --- |
| 设置入口 | 右键任务栏托盘猫咪图标 | 单击菜单栏猫咪图标 |
| 刷新率 | 默认最高 **60 FPS**。开启「高性能模式」后最高 **120 FPS**，解码帧缓存从 40 张增至 96 张 | 最高 120 Hz。开启「低占用模式」后，动画和指针采样限制在约 60 Hz |
| 暂停与恢复 | 托盘菜单或双击托盘图标 | 菜单栏里的「暂停并恢复系统光标」和「恢复猫猫光标」 |
| 指针显示 | 暂停或退出时重新加载当前系统指针方案 | 可开启「始终保留系统指针」。检测到 UU 远程操作时也会自动保留 |

Windows 的实际动画帧率随指针所在屏幕的刷新率和系统负载变化。静坐和睡觉时自动降帧，睡稳后以 10 FPS 更新。高性能模式即时生效并自动保存。

## 下载和安装

| 系统 | 下载 | 运行要求 |
| --- | --- | --- |
| Windows | [CatCursor-Windows-x64.zip](https://github.com/ICLiuLi/CatCursor4Win/releases/latest/download/CatCursor-Windows-x64.zip) | Windows 10 2004 或更新版本、Windows 11，x64 |
| macOS | [CatCursor-macOS-arm64.zip](https://github.com/SpaceX-Vision/CatCursor/releases/latest/download/CatCursor-macOS-arm64.zip) | Apple 芯片，macOS 14 或更新版本 |

### Windows

1. 从托盘退出旧版，解压后双击 `CatCursor.exe`。可在文件属性的「详细信息」中查看产品版本。
2. 在右下角任务栏找到猫咪图标。如果没看到，可以展开隐藏的托盘图标。

Windows 版无需安装 WebView2、.NET 或 Node.js。发布包未签名，可用 `Get-FileHash .\CatCursor-Windows-x64.zip` 与 GitHub 发布页的 SHA-256 核对。

**恢复系统指针**　程序会临时替换当前会话中的常用系统指针，拖动时隐藏红点。暂停或退出会重新加载当前指针方案。任务管理器里的第二个 CatCursor 进程负责在主程序意外退出时恢复指针。如果两个进程同时被终止，按 Win + R，输入 `main.cpl`，在「指针」选项卡重新应用原方案。也可以在程序所在目录打开 PowerShell，运行以下命令。

```powershell
.\CatCursor.exe --restore
```

### macOS

1. 在 [Releases](https://github.com/SpaceX-Vision/CatCursor/releases/latest) 下载 `CatCursor-macOS-arm64.zip`。预编译版适用于运行 macOS 14 或更新版本的 Apple 芯片 Mac。
2. 解压后把「猫猫光标.app」拖到「应用程序」，双击打开。
3. 点击菜单栏的猫咪图标，选择黑猫或橘猫，以及小、中、大三种尺寸。应用不显示 Dock 图标。
4. 想降低占用时，勾选「低占用模式（60 帧）」。动画绘制和指针采样都会限制在约 60 Hz，取消勾选可恢复最高 120 Hz。选择会在下次启动时保留。

发布包使用临时签名，未经 Apple 公证。若 macOS 阻止打开，请先核对发布页的 SHA-256，或从源码构建。可在终端运行 `shasum -a 256`，在命令后加空格并拖入压缩包，再按回车。

#### 与 UU 远程等软件的兼容性

旧版猫猫光标会持续隐藏 macOS 系统指针。这种做法可能与远程桌面软件的指针同步发生冲突，导致你从另一台设备通过 UU 远程操作 Mac 时，**能点击，却无法移动光标**。

从 v1.2.0 起，猫猫光标会在本机判断鼠标事件来自哪个应用，并检查 UU 远程是否显示了全屏控制窗口。检测到远程操作时，猫猫光标会停止隐藏系统箭头，猫咪和红点仍会跟随鼠标。这个判断不需要读取屏幕画面。

仅在后台运行 UU 远程不会触发兼容模式。远程操作结束后，移动 Mac 的鼠标或使用触控板即可恢复自动隐藏。如果你使用的远程桌面软件未被识别，可在猫咪菜单中勾选「始终保留系统指针」。

## 工作方式与隐私

猫猫光标是本地光标动画工具。鼠标位置、点击和滚动只在本地用于动画，不保存或上传鼠标轨迹。透明窗口允许鼠标事件穿透，自绘指针、独占全屏或安全桌面仍可能显示原指针。

Windows 使用 Win32 和 Windows 图像处理组件（WIC），按需解码预绘动画，只更新小猫和毛线球所在的小窗口。毛色、尺寸和高性能模式保存在 `%LOCALAPPDATA%\CatCursor\preferences.txt`。

macOS 使用 AppKit 管理菜单、指针和透明窗口，WebKit 在本地绘制小猫和毛线球。

指针更新目标最高 120 Hz，实际动画帧率随屏幕和系统负载变化。后台隐藏指针与高刷动画使用非公开系统接口，系统升级后可能回退到系统箭头或较低帧率。部分全屏应用可能短暂显示原指针。

## 从源码构建

### Windows 构建

安装 Visual Studio 2022（含 C++ 桌面开发工具及 Windows SDK）、Node.js 和 npm，在项目根目录用 PowerShell 运行以下命令。构建脚本会生成 `dist/CatCursor-Windows-x64.zip` 并显示 SHA-256。

```powershell
.\Windows\build.ps1
```

在可写目录运行以下命令。程序会模拟约 10 秒的移动、拖动和翻滚，将目标刷新率、动画帧数、平均帧率和最短调度间隔写入当前目录的 `benchmark.txt`。测试期间系统指针照常工作。

```powershell
Start-Process .\dist\native\CatCursor.exe -ArgumentList '--benchmark' -Wait
Get-Content .\benchmark.txt
```

可以用 `--benchmark 120` 测试 120 FPS 调度。显示器的实际画面刷新仍取决于 Windows 的显示设置。

### macOS 构建

安装 Xcode 或包含 Swift 的命令行工具，在项目根目录运行以下命令。

```sh
zsh build.sh
open "dist/猫猫光标.app"
```

构建脚本使用本机架构，在 `dist/` 中生成应用和压缩包，无需开发者证书。先退出正在运行的猫猫光标，再分别运行以下命令测试指针恢复和模拟拖拽帧率。测试结束后应用会自动退出。

```sh
"dist/猫猫光标.app/Contents/MacOS/CatCursor" --self-test
"dist/猫猫光标.app/Contents/MacOS/CatCursor" --benchmark-drag
```

## 更新日志

### v1.3.1 · Windows 睡姿与追逐

- 延长停步后坐下的等待。睡前慢慢转一圈，分开清醒趴姿和睡姿，加入横着仰睡和两种睡姿之间的翻身。
- 修复睡觉时上下抖动和趴下末尾上跳，放慢趴下到蜷睡的衔接。
- 黑猫休息时揣手，橘猫向前伸爪。醒来后根据指针速度和距离决定短跑起步，或伸展两条后腿再慢步跟上。
- 快速起步后更早接回平时的追逐。提高 PNG 压缩级别，让重复帧共用图像数据。

### v1.3.0 · Windows 高刷与动画过渡

- 新增高性能模式，支持最高 120 FPS，并扩大解码帧缓存。
- 停步保留朝向，坐下、睡前转圈和睡醒伸展使用连续过渡。醒来时根据指针速度选择伸展和追逐动作。
- 推球步态随速度变化。翻滚和眩晕转圈在原地播放，结束后逐渐追向鼠标。

### v1.2.0 · Windows 原生绘制与 macOS 远程兼容

- Windows 改用 C++ 和 Win32，动画上限为 60 FPS。同机连续移动测试中，私有提交内存由 543.1 MiB 降至 9.4 MiB。

- 修复旧版隐藏系统指针时与 UU 远程的冲突。远程操作期间保留系统箭头、猫咪和激光红点，已验证移动、单击和拖拽。
- 新增「始终保留系统指针」，供无法自动识别的远程工具使用。
- 新增「低占用模式（60 帧）」，减少动画绘制和指针采样，合并重复拖动事件。暂停时停止刷新。

| Windows 同机连续移动测试 | v1.1.0 | v1.2.0 |
| --- | ---: | ---: |
| 私有提交内存 | 543.1 MiB | 9.4 MiB |
| 工作集之和 | 606.1 MiB | 29.6 MiB |
| CPU 占用（单个逻辑核心为 100%） | 77.8% | 3.1% |
| 进程数（含指针恢复进程） | 8 | 2 |

<details>
<summary>测试口径</summary>

两版使用相同的模拟鼠标路径。启动约 6 秒后，对整个进程树每 0.5 秒采样一次，共 12 次。工作集之和可能重复统计共享页。v1.1.0 的进程树 GPU 引擎忙碌时间约占采样时长的 20.1%，v1.2.0 未采到对应的进程 GPU 引擎计数器。这组 GPU 计数覆盖进程树，桌面窗口管理器的开销另计。

</details>

### v1.1.0 · Windows 版

- 新增 Windows x64 托盘版、指针恢复机制和双平台安装说明。

### v1.0.0 · macOS 首发

- 支持黑猫和橘猫、三档大小、红点定位、拖动毛线球和菜单栏暂停。
