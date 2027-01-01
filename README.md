<p align="center"><img src="Assets/MeowseIcon.png" width="88" alt="Meowse 图标"></p>
<h1 align="center">Meowse · 猫猫光标</h1>
<p align="center">桌面上住着个小家伙</p>
<p align="center"><a href="https://github.com/ICLiuLi/Meowse/releases/latest/download/Meowse-Windows-x64.zip">Windows 下载</a> · <a href="#从源码构建">从源码构建</a> · <a href="LICENSE">MIT 许可证</a></p>
<p align="center"><img src="Assets/preview/chase-roll-yarn.gif" width="620" alt="银渐层追红点、打滚和推毛线球"></p>

## 原生实时渲染

| 指标 | v1.4.3 · 完整包 | 当前版本 |
| --- | ---: | ---: |
| 下载包大小（ZIP） | 约 360 MiB | **2.26 MiB** |
| 应用 CPU 占用（单核） | 6.4% | 9.8% |
| 私有内存 | 6.4 MiB | 8.9 MiB |
| 峰值内存工作集 | 23.7 MiB | 21.6 MiB |

包体小了约 **99%**。Windows 版采用原生 C++ 实时绘制，小家伙追鼠标时能连续转身。普通档的 CPU 占用有所增加，低功耗 60 帧档在缓存就绪后测得 **5.1%**。

包体采用 v1.5.1 的发布包。CPU 和内存采用 v1.4.3 与 v1.5.0 的 60 帧档混合动作测试，作为实时渲染切换时的基线。私有内存旧版取峰值，新版取测试结束值。[完整性能报告](PERFORMANCE.md)

## 下载安装

支持 **Windows 10 2004 及以上、Windows 11（x64）**。下载后解压，双击 `Meowse.exe`。也可以直接在 ZIP 里双击试用。从 CatCursor 升级会保留角色选择、不透明度和紧密跟随等设置，并更新已启用的开机自启动。

想开机就见到小家伙，在托盘勾选「开机自启动」并选择安装目录。低功耗模式同样需要安装，首次开启会提示所需的缓存空间。

## 选个小家伙

目前有五只猫可选。

<p align="center"><img src="Assets/preview/five-cats.png" width="620" alt="黑猫、橘猫、银渐层、三花德文和蓝灰英长"></p>

| 猫咪 | 小习惯 |
| --- | --- |
| 黑猫 | 趴下先揣手，睡熟了还会翻个面 |
| 橘猫 | 趴着也要把两只爪子伸老远 |
| 银渐层 | 圆滚滚，困了才把下巴往地上一搁 |
| 三花德文 | 有板就跳，趴稳了还会垂下一只爪 |
| 蓝灰英长 | 侧躺着也要动动耳朵 |

[坐着歪头](Assets/preview/sitting.gif) · [睡着翻身](Assets/preview/sleep-turn.gif) · [三花德文跳上板](Assets/preview/devon-board.gif)

## 怎么玩

| 你的操作 | 它会怎么做 |
| --- | --- |
| 移动鼠标 | 走几步，离得远了就跑起来 |
| 点左键、右键或中键 | 拍左爪、右爪或两只爪 |
| 按住左键拖动 | 推着毛线球走，松手后球再滚一小段 |
| 滚动滚轮 | 边打滚边追鼠标 |
| 快速左右晃鼠标 | 转晕了，缓一下再追 |
| 让鼠标停一会儿 | 先坐下，再找个姿势睡 |

## 托盘设置

**右键**托盘图标可以换个小家伙、调整大小或打开设置。**双击**可以启用或停用 Meowse。**悬停**可以查看帧率和最长帧间隔。

| 设置 | 怎么用 |
| --- | --- |
| 不透明度 | 拖动滑杆调节小家伙和毛线球的不透明度，范围 25% 到 100% |
| [四档帧率](#四档帧率) | 直接在右键菜单里选普通、高帧率或低功耗 |
| [紧密跟随](#紧密跟随) | 按动作选择什么时候要紧跟鼠标 |
| 开机自启动 | 默认关闭，首次开启可选安装目录 |
| 检查更新 | 查看更新说明、下载新版或重新下载 |

### 四档帧率

| 档位 | 怎么选 |
| --- | --- |
| 普通模式 · 最高 60 帧 | 默认档，CPU 实时绘制 |
| 高帧率模式 · 最高 120 帧 | CPU 实时绘制，适合高刷新率屏幕 |
| 低功耗模式 · 最高 60 帧 | 复用本地缓存，减少重复绘制 |
| 低功耗模式 · 最高 30 帧 | 共用同一份缓存，减少刷新次数 |

实际帧率受屏幕刷新率影响。休息画面随动作变化刷新。低功耗档首次使用时一边绘制，一边把常用动作缓存到本机。

### 紧密跟随

「启用紧密跟随」默认关闭。开启后，默认勾选坐姿后直接跟随、趴姿后直接跟随、睡醒后跳过伸展和慢追。停步后就近休息、眩晕转圈时继续跟随、三花德文加快下板也可单独勾选。

## 常见问题

<details>
<summary>更新、保存位置与校验</summary>

- 已解压的版本可以原地更新。从 ZIP 启动时，先选新版的保存位置。
- 手动打开新版后，如果发现已安装的旧版，可以更新原来的位置，也可以仅运行这一次。
- 程序未签名。可用 `Get-FileHash .\Meowse-Windows-x64.zip` 计算 SHA-256，与发布页核对。设置和安装记录保存在 `%LOCALAPPDATA%\Meowse`。[发布页](https://github.com/ICLiuLi/Meowse/releases)

</details>

<details>
<summary>如何恢复系统指针？</summary>

停用 Meowse 或退出程序时会恢复系统指针。若主进程和指针恢复进程都被强制结束，可以运行 `.\Meowse.exe --restore`，也可以到 `main.cpl` 的「指针」选项卡重新应用指针方案。

</details>

## 更新日志

### v1.5.1 · 更名与渲染优化

- GitHub 仓库更名为 Meowse，原仓库地址会自动跳转。Windows 主程序改名为 `Meowse.exe`，升级会迁移设置，并更新已启用的开机自启动。
- 压缩动作资源并改用流式解码，减少解码时的临时内存。Windows 下载包从约 3.2 MiB 缩小到约 2.3 MiB。
- 优化实时绘制和转向时的位图复用，减少重复计算和分配。低功耗模式会跳过重复的缓存压缩和写入。
- 安装、更新或重新下载覆盖时会清空动画缓存。使用低功耗模式时，常用动作会按需重新生成。
- 扩充 Windows 自动检查，覆盖动作资源、缓存恢复和位图复用。

[历次更新](CHANGELOG.md)

## 从源码构建

使用 PowerShell 7、Python 3 和 [LLVM-MinGW x64 UCRT 工具链](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215)。Python 只用于构建时压缩动作资源。运行构建脚本会生成 Windows ZIP。加 `-Test` 运行回归测试。

```powershell
.\Windows\build.ps1 -Toolchain 'C:\Tools\llvm-mingw-20261215-ucrt-x86_64'
```

构建结果在 `dist/native-realtime-full`。[构建和发布说明](Windows/native/RELEASING.md)

项目源自 [CatCursor](https://github.com/SpaceX-Vision/CatCursor)，采用 [MIT 许可](LICENSE)。

如果你在自己的项目里用了这里的 Windows 渲染、动画或性能优化，欢迎开个 Issue 打个招呼，留个项目链接，或者说说你用到了哪部分。留言是自愿的，代码的使用和分发按 MIT 许可执行。[开个 Issue](https://github.com/ICLiuLi/Meowse/issues/new)
