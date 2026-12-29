# Windows 性能报告

## 总结

**v1.4.3 对比 v1.4.2**。0 项改善，17 项在常规波动范围内，3 项退步。
构建来源不同，差值包含构建工具可能带来的影响。

60 FPS 档实测 58.8 FPS，120 FPS 档实测 115.7–115.8 FPS。

## 指标对比

每格从左到右为上一版、本次和变化量。差值按原始精度计算，表中保留一位小数。CPU 变化以百分点计。`—` 表示该次测试无此数据。

<sub><img src="Windows/tests/performance-colors/improved-strong.svg" width="10" height="10" alt="">&nbsp;明显改善&emsp;&emsp;<img src="Windows/tests/performance-colors/improved.svg" width="10" height="10" alt="">&nbsp;改善&emsp;&emsp;<img src="Windows/tests/performance-colors/normal.svg" width="10" height="10" alt="">&nbsp;常规波动&emsp;&emsp;<img src="Windows/tests/performance-colors/regressed.svg" width="10" height="10" alt="">&nbsp;退步&emsp;&emsp;<img src="Windows/tests/performance-colors/regressed-strong.svg" width="10" height="10" alt="">&nbsp;明显退步</sub>

| 包型 | 档位 | 平均 FPS | P95 帧间隔（ms） | 最长帧间隔（ms） | CPU（%） | 私有内存（MiB） | 工作集（MiB） | EXE（MiB） |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 精简版 | 60 FPS | 58.8 → 58.8<br>![常规波动](Windows/tests/performance-colors/normal.svg) 0.0 | — → 17.3 | — → 18.3 | 6.6 → 8.0<br>![退步](Windows/tests/performance-colors/regressed.svg) +1.4 | 5.8 → 5.8<br>![常规波动](Windows/tests/performance-colors/normal.svg) 0.0 | 23.8 → 23.7<br>![常规波动](Windows/tests/performance-colors/normal.svg) -0.1 | 109.7 → 110.0<br>![常规波动](Windows/tests/performance-colors/normal.svg) +0.3 |
| 精简版 | 120 FPS | 115.7 → 115.7<br>![常规波动](Windows/tests/performance-colors/normal.svg) 0.0 | — → 9.0 | — → 10.5 | 10.9 → 13.3<br>![明显退步](Windows/tests/performance-colors/regressed-strong.svg) +2.3 | 8.8 → 8.9<br>![常规波动](Windows/tests/performance-colors/normal.svg) +0.1 | 26.7 → 26.6<br>![常规波动](Windows/tests/performance-colors/normal.svg) -0.1 | 109.7 → 110.0<br>![常规波动](Windows/tests/performance-colors/normal.svg) +0.3 |
| 扩展版 | 60 FPS | 58.8 → 58.8<br>![常规波动](Windows/tests/performance-colors/normal.svg) 0.0 | — → 17.4 | — → 18.1 | 6.6 → 6.4<br>![常规波动](Windows/tests/performance-colors/normal.svg) -0.2 | 6.3 → 6.4<br>![常规波动](Windows/tests/performance-colors/normal.svg) +0.1 | 23.6 → 23.7<br>![常规波动](Windows/tests/performance-colors/normal.svg) +0.1 | 363.9 → 364.2<br>![常规波动](Windows/tests/performance-colors/normal.svg) +0.3 |
| 扩展版 | 120 FPS | 115.7 → 115.8<br>![常规波动](Windows/tests/performance-colors/normal.svg) 0.0 | — → 8.9 | — → 9.5 | 10.5 → 12.2<br>![退步](Windows/tests/performance-colors/regressed.svg) +1.7 | 9.4 → 9.4<br>![常规波动](Windows/tests/performance-colors/normal.svg) 0.0 | 26.6 → 26.6<br>![常规波动](Windows/tests/performance-colors/normal.svg) 0.0 | 363.9 → 364.2<br>![常规波动](Windows/tests/performance-colors/normal.svg) +0.3 |

## 测试口径

每档模拟约 10 秒的移动、拖动和翻滚。CPU 以一个逻辑核心为 100%，内存为峰值。P95 表示 95% 的活跃帧间隔在此值以内，休息时的刷新行为由回归测试覆盖。

常规波动取绝对值和相对值中较宽的一档。FPS 为 0.5 帧或 1%，P95 为 0.5 ms 或 5%，最长帧间隔为 2 ms 或 15%，CPU 为 1 个百分点或 10%，两项内存均为 1 MiB 或 5%，EXE 体积为 1 MiB。超过两倍阈值使用深色。

| 版本 | 测试日期（UTC） | CPU | Windows | 构建来源 | EXE 版本 |
| --- | --- | --- | --- | --- | --- |
| v1.4.3 | 2026-12-29 | AMD Ryzen 9 9950X 16-Core Processor | 10.0.26200 | LLVM-MinGW | 1.4.3 |
| v1.4.2 | 2026-12-29 | AMD Ryzen 9 9950X 16-Core Processor | 10.0.26200 | GitHub Release | v1.4.2 |

[各版本原始测试数据](Windows/tests/performance-history.json)
