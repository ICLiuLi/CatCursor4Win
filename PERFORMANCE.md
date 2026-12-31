# Windows 性能报告

**v1.5.0 对比 v1.4.3**。五猫 ZIP 从约 **360 MiB 缩到 3.21 MiB**，EXE 从 **364.2 MiB 缩到 4.47 MiB**。普通档和高帧率档的程序帧率接近上一版，实时绘制增加了应用 CPU 用量。低功耗模式复用动作缓存，在本次正式包实测中，60 帧档比普通档少用约 48% 的应用 CPU 时间。

## 五猫包对照

![图例：明显改善、改善、常规波动、退步、明显退步](Windows/tests/performance-colors/legend.svg)

| 模式 | 程序 FPS | 活跃帧间隔 P95（ms） | 应用 CPU（%） | 私有内存（MiB） | 峰值工作集（MiB） |
| --- | ---: | ---: | ---: | ---: | ---: |
| 低功耗 30 帧 | 29.7 | 33.9 | 3.0 | 13.5 | 26.3 |
| 低功耗 60 帧 | 59.0 | 17.3 | 5.1 | 12.9 | 27.3 |
| 普通 60 帧 | 58.8 → 59.0<br>![常规波动](Windows/tests/performance-colors/normal.svg) +0.2 | 17.4 → 17.2<br>![常规波动](Windows/tests/performance-colors/normal.svg) -0.2 | 6.4 → 9.8<br>![明显退步](Windows/tests/performance-colors/regressed-strong.svg) +3.4 | 6.4 → 8.9<br>![明显退步](Windows/tests/performance-colors/regressed-strong.svg) +2.5 | 23.7 → 21.6<br>![改善](Windows/tests/performance-colors/improved.svg) -2.1 |
| 高帧率 120 帧 | 115.8 → 116.3<br>![常规波动](Windows/tests/performance-colors/normal.svg) +0.5 | 8.9 → 8.9<br>![常规波动](Windows/tests/performance-colors/normal.svg) 0.0 | 12.2 → 18.7<br>![明显退步](Windows/tests/performance-colors/regressed-strong.svg) +6.5 | 9.4 → 8.7<br>![常规波动](Windows/tests/performance-colors/normal.svg) -0.7 | 26.6 → 21.6<br>![明显改善](Windows/tests/performance-colors/improved-strong.svg) -5.0 |

每格按 v1.4.3、v1.5.0、差值排列。CPU 以一个逻辑核为 100%，变化以百分点计。两版都模拟约 10 秒的移动、拖动和打滚。旧版用预渲染图集，新版使用实时绘制，并在一轮内轮换五只猫。新版四档各测两轮并取均值。两项内存的测试口径中，私有内存取结束值，工作集取峰值。旧版数据按历史报告口径留存。

常规波动取绝对值与相对值中较宽的一档。FPS 为 0.5 帧或 1%，P95 为 0.5 ms 或 5%，CPU 为 1 个百分点或 10%，两项内存均为 1 MiB 或 5%。超过两倍阈值使用深色。

## 桌面与功耗

同一 CPU 渲染器的发布前构建已完成四档桌面采集和 250 次功耗采样。在 60 Hz 桌面上，普通档的桌面可见延迟 P95 为 19.70 ms，强制以 120 帧上限提交时为 12.22 ms。功耗读数包含整个 CPU 封装、显卡和其他程序的负载。[桌面与功耗实测](Windows/prototypes/native-devon/full/cpu-modes/README.md)

本次正式包完成程序计时和逐帧像素回归。复测时 Windows 拒绝桌面复制采集，因此桌面延迟与功耗沿用发布前构建的报告，正式包只记录本次重新测得的指标。

## 原始数据

- [v1.5.0 正式包摘要与校验值](Windows/tests/results/v1.5.0/summary.json) · [逐轮计数器与回归日志](Windows/tests/results/v1.5.0/)
- [v1.4.3 及以前的原始测试数据](Windows/tests/performance-history.json)
- [CPU 渲染优化前后的逐帧校验值](Windows/prototypes/native-devon/full/cpu-modes/pixels-sha256.txt)
