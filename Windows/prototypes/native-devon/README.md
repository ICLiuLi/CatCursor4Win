# 三花德文 · 原生实时 2D 试用版

**[五猫完整版 · 纯 CPU 四档性能与功耗](full/cpu-modes/README.md)** · [GPU 对照实验](full/gpu120/README.md) · [此前的三档实测](full/modes/README.md)。完整版使用 `-Full` 构建。以下保留单猫试用版的说明。

[桌面实测与画面对照](results/README.md) · [动作表](motion.inc) · [上一版材质实验](../full-render/results/devon-cpu/README.md)

沿用 Windows 主程序的跟随、待机、睡眠、紧密跟随和托盘设置。试用包只提供三花德文，设置保存在 `%LOCALAPPDATA%\CatCursor-Devon-Native-Trial`。试用期间隐藏开机自启和更新入口。与正式版共用单实例保护，试用前请从托盘退出正在运行的猫猫光标。

## 构建与验证

在 Windows x64 上用 PowerShell 7 和 LLVM-MinGW，从项目根目录执行。脚本默认使用本地已有的工具链，也可用 `-Toolchain` 指定包含 bin 目录的路径。

```powershell
# 编译 EXE 并打包
./Windows/prototypes/native-devon/build.ps1

# 编译后验证动作、缩放、像素、朝向、缓存和 Windows 动作切换
./Windows/prototypes/native-devon/build.ps1 -Test

# 先运行以上验证，再测真实桌面和混合场景
./Windows/prototypes/native-devon/build.ps1 -Measure
```

输出在 `dist/native-devon`。桌面测试需保持主屏解锁，会短暂显示测试猫。采样器只记录指定区域的帧号和时间，不保存桌面图像。混合场景独立运行打包的 EXE，避免把采样器的 Direct3D 设备计入应用内存。测试过程中不改变系统缩放或系统指针。

可选 `-Preview` 会额外写出约 150 MiB 的 `preview.bin`，供画面对照。每条记录依次为 16 字节的 Request、28 字节的 Reply 和裁切后的预乘 BGRA 像素，结构见 [live_frames.h](../../native/live_frames.h)。该文件不进入 ZIP。

## 实现

- [model.h](model.h) 读取 37 组动作的关节和表情数据。1,873 个骨骼关键姿势包括拍爪时的多组重心参数。沿用原有动作时序，跑动朝向按实时角度投影，固定姿势使用原有朝向。
- [contour.h](contour.h) 计算九个部位的距离场，合并轮廓，并依据遮挡关系画短弧线。[coat.h](coat.h) 处理毛色、花纹、卷毛、粉耳和表情，复用上一版的 [C++ 材质计算](../full-render/devon-cpu.h)。
- [raster.h](raster.h) 负责抗锯齿和透明混合。[effects.h](effects.h) 包含跳板、问号、星星、拍爪特效、睡眠符号和 32 帧毛线球。[renderer.h](renderer.h) 输出透明位图，由 Windows 分层窗口提交给 DWM。
- 连续转向时只保留最近一张转向图。朝向稳定后可以复用动作周期。固定姿势和毛线球沿用有上限的位图缓存，透明度变化由窗口层处理。
- 构建、运行和上述测试使用仓库内的 `devon.motion`、`motion.inc` 和 `clips.h`，无需 Node.js 或 Skia。动作文件只包含骨骼、表情和道具参数。旧工具目录的 [一次性转换脚本](../full-render/export-devon-motion.cjs) 保留数据来源，修改旧版动作后才需要重新转换和核对编号。
- 单猫试用版使用 `CATCURSOR_NATIVE_DEVON`，五猫完整版使用 `CATCURSOR_NATIVE_FULL`。两者输出在不同目录。
