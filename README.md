<p align="center"><img src="Assets/MeowseIcon.png" width="108" alt="三花德文跳起来扑红点"></p>
<h1 align="center">Meowse · 猫猫光标</h1>

<p align="center">一只会追着光标跑的桌面小猫</p>
<p align="center"><a href="https://github.com/ICLiuLi/CatCursor4Win/releases/latest">下载 Windows 版</a> · <a href="#从源码构建">从源码构建</a> · <a href="LICENSE">MIT 许可证</a></p>

<p align="center"><img src="Assets/preview/chase-roll-yarn.gif" width="700" alt="银渐层追着红点边跑边滚，转身推着毛线球往回走"></p>

## 下载安装

适用于 **Windows 10 2004 及以上和 Windows 11（x64）**。

| 下载 | 有哪些猫 | 包体 |
| --- | --- | ---: |
| [精简版](https://github.com/ICLiuLi/CatCursor4Win/releases/latest/download/CatCursor-Windows-x64.zip) | 黑猫、橘猫 | 约 112 MB |
| [完整版](https://github.com/ICLiuLi/CatCursor4Win/releases/latest/download/CatCursor-Windows-x64-Full.zip) | 再加银渐层、三花德文、蓝灰英长 | 约 378 MB |

双击 ZIP 里的 `CatCursor.exe` 就能试用，也可以解压到常用目录后运行。找不到猫咪图标，可以展开任务栏的隐藏图标。

精简版可以从托盘 **「更新为完整包」**，原来的设置会保留。

## 怎么玩

红点中心就是你点下去的位置。

| 你动一下 | 猫猫怎么接 |
| --- | --- |
| 移动鼠标 | 走几步，离得远了就跑起来 |
| 点左键、右键或中键 | 分别拍左爪、右爪或两只爪 |
| 按住左键拖动 | 推着毛线球走，松手后球再滚一小段 |
| 滚动滚轮 | 边打滚边追鼠标 |
| 快速左右晃鼠标 | 转晕了，缓一下再追 |
| 让鼠标停一会儿 | 先坐下，再找个姿势睡。醒了还会伸懒腰 |

<p align="center">
  <img src="Assets/preview/sitting.gif" width="315" alt="两只小猫坐着歪头，头顶冒出问号">
  <img src="Assets/preview/sleep-turn.gif" width="315" alt="黑猫和橘猫睡着后翻身，露出肚皮">
</p>

## 选一只小猫

<p align="center"><img src="Assets/preview/five-cats.png" width="700" alt="从左到右依次是黑猫、橘猫、银渐层、三花德文和蓝灰英长"></p>

| 猫咪 | 小习惯 |
| --- | --- |
| **黑猫** | 趴下先揣手，睡熟了还会翻个面 |
| **橘猫** | 趴着也要把两只爪子伸老远 |
| **银渐层** | 圆滚滚，黑尾尖，困了就把下巴往地上一搁 |
| **三花德文** | 有板就跳，趴稳了还要从板边垂下一只爪 |
| **蓝灰英长** | 短腿长毛，侧躺着也要动动耳朵 |

<p align="center"><img src="Assets/preview/devon-board.gif" width="320" alt="德文踮脚看了一眼高板，跳上去趴好，垂下一只前爪"></p>

## 托盘设置

**右键**托盘猫咪可换猫、选大小或打开设置。**双击**关闭或启动猫猫光标。把鼠标放到托盘图标上可看猫咪的帧率。

| 设置 | 怎么用 |
| --- | --- |
| 不透明度 | 拖动滑杆，在 25% 到 100% 之间调节。猫咪和毛线球会一起变淡 |
| [紧密跟随](#紧密跟随) | 可以按动作选择哪些时候要紧跟鼠标 |
| 高性能模式 | 普通模式最高 60 FPS，坐趴时按动作刷新。高性能模式最高 120 FPS，休息时也跟着屏幕刷新 |
| 开机自启动 | 默认关闭。首次开启时选一个安装目录，程序安装好后会随当前用户登录启动 |
| 检查更新 | 两种包各自更新。已解压的版本可以原地更新，从 ZIP 试用时先选新版的保存位置 |

### 紧密跟随

在托盘里选 **「紧密跟随」→「启用紧密跟随」**。总开关默认关闭。打开以后，小猫平时会跟得更快，下面几项可以各自勾选，重启后会记住。

| 默认 | 可以调整的动作 |
| --- | --- |
| 已勾选 | 坐姿后直接跟随、趴姿后直接跟随、睡醒后跳过伸展和慢追 |
| 可选 | 停步后就近休息、眩晕转圈时继续跟随、三花德文加快下板（完整版） |

<details>
<summary>更新、恢复指针和本地数据</summary>

- 从 ZIP 打开时，检查更新只查询版本。点「选择保存位置」并确认后才下载。已是最新版时，也可以点「重新下载」。
- 手动下载新版后，如果程序识别到已安装的旧版，可以更新原来的位置，也可以仅运行这一次。
- 发布包未签名。可以用 `Get-FileHash .\CatCursor-Windows-x64.zip` 计算 SHA-256，与[发布页](https://github.com/ICLiuLi/CatCursor4Win/releases)核对。
- 关闭猫猫光标或退出程序时会恢复系统指针。若主进程和指针恢复进程都被强制结束，在程序目录运行 `.\CatCursor.exe --restore`，也可以在 `main.cpl` 的「指针」选项卡重新应用指针方案。
- 鼠标位置和点击只在本地用于动画，程序不保存鼠标轨迹。自绘指针、独占全屏和安全桌面可能继续显示原来的指针。
- 当前版本的设置和安装记录保存在 `%LOCALAPPDATA%\CatCursor`。临时打开其他副本时，原有自启动位置会保留。

</details>

## 更新日志

### v1.4.3 · 紧密跟随与不透明度调节

- 新增「紧密跟随」，默认关闭。开启后可按动作勾选，默认勾选坐姿、趴姿和「睡醒后跳过伸展和慢追」。
- 猫猫打滚时也会跟着鼠标跑了。猫咪和毛线球的不透明度可以一起拖动调节。
- 托盘提示新增最长帧间隔，换上了新的猫猫图标。
- 首次开启自启动时可以选择安装目录。手动打开新版时，也可以替换识别到的旧版。

[查看历次更新](CHANGELOG.md)

[查看 Windows 性能报告](PERFORMANCE.md)

## 从源码构建

安装 Visual Studio 2022 的 C++ 桌面开发工具和 Windows SDK，以及 Node.js 和 npm。然后在项目根目录运行构建脚本。

```powershell
.\Windows\build.ps1
```

默认构建精简版。加 `-Package Full` 构建完整版，加 `-Package Both` 构建两种包。构建结果在 `dist`。[Windows 构建和性能自测说明](Windows/native/README.md)

项目源自 [CatCursor](https://github.com/SpaceX-Vision/CatCursor)，采用 [MIT 许可](LICENSE)。
