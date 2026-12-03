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
| 采样 | `PlaySfx` 的 game-thread 提交耗时、voice/虚拟/丢弃/清权计数 |

## 结果

| 项 | 实测 | 门槛 |
|---|---:|---:|
| 请求 | 19,437 | — |
| 活跃 voice 峰值 | 24 | ≤64 |
| 虚拟 voice 峰值 | 871 | 记录 |
| 硬丢弃率 | 0.00% | <5% |
| 抢占 | 记录于报告 | — |
| game-thread 提交最大 | 0.657 ms | ≤1.5 ms（代理指标） |
| game-thread 提交平均 | 见报告 | — |

原始报告见 [audio-audit.json](audio-audit.json)。voice 峰值 24 来自默认分类上限（炮塔 8 + 命中 12 + 爆炸 4），大多数超额请求进入虚拟态而不是被硬丢弃。

## 判定边界

- **音频渲染线程耗时没有被直接采样**。UE 的 mixer 在独立音频线程渲染，当前工具只测量了 `PlaySfx` 的 game-thread 提交路径、voice/虚拟/丢弃计数。因此本页只能证明“voice ≤64、硬丢弃 <5%、提交路径 ≤1.5 ms”，不能替代音频线程 ≤1.5 ms 的引擎级测量。
- 该缺口是 P3 音频门禁的剩余项；下一步需要在 AudioMixer 回调或 Insights `audio` 通道上取实际渲染耗时。
- 合成 SFX 全部为单声道 48 kHz、无外部资产；资产清权不适用。

## 工具改动

- `FVoiceLimiter` 新增 `Virtualized`/`Preempted` 与 `GetHardDropCount`/`GetHardDropRate`，把 LOD 虚拟化与真正的丢弃分开；自动化测试覆盖三类计数。
- `UBTBAudioSubsystem` 新增可选审计：voice 峰值、虚拟峰值、清权数、`PlaySfx` 调用数/总耗时/最大耗时；默认关闭，正常游玩无额外计时代价。
- `ABTBAudioAuditGameMode` 以 160/160/4 事件率驱动 60 s，输出 `audio-audit.json`。
