# P3 音频预算验收（2026-12-03）

本页保存 `BTBAudioAudit` 的 60 秒持续交火事件负载与复现命令。机器为 RTX 3070 621.01、32 GB；引擎 UE 5.9.0 / CL 60738873。

## 命令

```powershell
./Tools/Migration/run-p3-audio.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

## 负载

| 项 | 值 |
|---|---|
| 事件率 | 炮塔 160/s、命中 160/s、爆炸 4/s，持续 60 s |
| 位置 | 监听器周围 4–30 m 的 3D 声源 |
| 限流 | 默认分类上限 + 总 64、虚拟化、优先级抢占 |
| 混音 | CombatIntensity 0.8 |
| 采样 | `PlaySfx` 的 game-thread 提交耗时、voice/虚拟/丢弃/清权计数；音频线程 CPU 时间与 mixer 回调次数 |

## 结果

| 项 | 实测 | 门槛 |
|---|---:|---:|
| 请求 | 19,437 | — |
| 活跃 voice 峰值 | 24 | ≤64 |
| 虚拟 voice 峰值 | 471 | 记录 |
| 硬丢弃率 | 0.00% | <5% |
| 抢占 | 0 | — |
| game-thread 提交最大 | 0.927 ms | ≤1.5 ms |
| **音频渲染线程** | **0.383 ms/回调** | **≤1.5 ms** |
| 音频线程 CPU | 1.078 s / 60 s（1.8%） | 记录 |
| mixer 回调 | 2,813（48 kHz / 1024 帧） | — |

原始报告见 [audio-audit.json](audio-audit.json)。voice 峰值 24 来自默认分类上限（炮塔 8 + 命中 12 + 爆炸 4），大多数超额请求进入虚拟态而不是被硬丢弃。

## 音频线程测量方法

`BTBAudioAudit` 用 `CreateToolhelp32Snapshot` 枚举本进程线程，按线程描述选中 `AudioMixerRenderThread(1)`，每轮用 `GetThreadTimes` 取 kernel+user 时间差；回调次数按 `时长 × 采样率 / 回调缓冲帧` 计算，得到每次 mixer 渲染回调的 CPU 耗时。该值把线程调度与等待排除在外，只计实际执行时间。

- 60 s 内音频线程 CPU 1.078 s、2,813 次回调，平均 **0.383 ms/回调**，低于 1.5 ms。
- 使用真实 WASAPI 设备（Minifuse 2，48 kHz / 1024 帧）而非 Null 设备；脚本会校验线程名并拒绝 Null/ServiceWatcher。
- 合成 SFX 全部为单声道 48 kHz、无外部资产；资产清权不适用。

## 剩余边界

- 统计的是音频渲染线程**每回调平均 CPU 时间**，不是 P99；单个回调的尖峰未单独记录。
- 真实设备上的 3D 衰减、遮挡与混响参数会改变 DSP 成本；本轮所有声源都在 4–30 m 内。
- 合成 SFX 没有外部音频资产的采样率/声道差异。

## 工具改动

- `FVoiceLimiter` 新增 `Virtualized`/`Preempted` 与 `GetHardDropCount`/`GetHardDropRate`，把 LOD 虚拟化与真正的丢弃分开；自动化测试覆盖三类计数。
- `UBTBAudioSubsystem` 新增可选审计：voice 峰值、虚拟峰值、清权数、`PlaySfx` 调用数/总耗时/最大耗时；默认关闭，正常游玩无额外计时代价。
- `ABTBAudioAuditGameMode` 以 160/160/4 事件率驱动 60 s，输出 `audio-audit.json`。
- 新增音频线程采样：Windows 线程枚举 + `GetThreadTimes` + mixer 回调计数；脚本校验真实 `AudioMixerRenderThread`，拒绝 Null 设备。
