# 舰队水平会车避让（`03ac9ecc` / `fbdb05a2`）

按 [功能顺序](../Feature-Chronology.md) 迁移 `03ac9ecc Trial RVO2 for horizontal autonomous fleet passing` 与 `fbdb05a2 Enable RVO2 by default`。源行为见 [移植准备](2026-12-06-lane-avoidance-plan.md)。

## 源行为

`FleetReciprocalAvoidance` 每 `0.1 s` 用上一物理步的完整快照对全舰队求解一次：`Horizon = 2.5 s`、每舰最多 `8` 个邻居。只处理同场景、水平威胁对；高度区间按双方垂直速度推测的升降重叠 `0.25 m`，水平最近距离不超过 `1.44 × (半径和)²`。对头（航向点积 `< -0.6`）两舰各向自身右舷偏 `0.35` 倍横向单位，再交给 ORCA。求解结果与期望速度的差作为 `Correction` 缓存；只有新期望与上次求解方向点积 `> 0.8 × |a||b|` 且修正量 `² > 0.0025` 时才应用。期望速度接近零、玩家驾驶、无驾驶舱或仿真实效的舰退出求解。`-no-fleet-rvo` 关闭，默认开启。

## UE 实现

- `BTB::Nav::FFleetAvoidance`（`Source/BTBRuntime/{Public,Private}/Navigation/FleetAvoidance.*`）：快照表、`0.1 s` 节拍、`2.5 s` 水平/高度过滤、`8` 邻居、对头右舷偏置、修正门控、零速/过期样本清理均按源逻辑。单位改为厘米和双精度，平面为 UE 世界 X/Y，右舷为 `(-Y, +X)`；阈值按米到厘米换算（`0.04 m²/s² → 400 cm²/s²`、`0.0025 → 25 cm²/s²`、`0.25 m → 25 cm`）。
- `BTB::Nav::FFleetOrcaAgent`：只移植 RVO2 `Agent` 的 ORCA 部分（速度障碍线、线性规划 1/2/3），不引入 KdTree、线程池与静态障碍线；`radius = max(hull.extents.x, hull.extents.y)`、`maxSpeed = |desired|`、`timeHorizon = 2.5 s`、碰撞分支用 `1/0.1 s`。
- `UBTBFleetAvoidanceSubsystem`（`Navigation/FleetAvoidanceSubsystem.*`）：每世界一份求解器，车辆每帧提交一个样本。`BTB.FleetRVO`（默认 1）和命令行的 `-no-fleet-rvo` 均可关闭，二者等价于源开关。
- 接入点 `ABTBVehicle::ApplyAutonomousFlight`：在 `ChooseFlightVelocity` 之后、写入输入帧之前修正水平速度，垂直由既有悬浮逻辑保持。只有自治飞控路径提交样本，玩家驾驶舰与手操舰不进入舰队；过期样本按 `2 × 1/60 s` 清理。
- 修正结果在写入前用现有 `Clear()` 复核，修正方向被静态几何挡住时保留原航向，避免 ORCA 侧移把人带进障碍。

## 与源的差异

1. 只移植 ORCA Agent 层，静态障碍、路径搜索和高度保持仍由现有 `FlightPerception` / `LocalFlightPath` 负责。源用 ORCA 只接管水平速度，这一点保持一致。
2. 源在局部避障之前应用会车修正，UE 在 `ChooseFlightVelocity` 之后应用并追加一次净空复核；两者都不改变垂直通道。
3. 场景过滤字段保留但当前单世界固定为 0。RVO2 的 KdTree、障碍物与 ThreadPool 未移植，舰队规模小，线性插入已足够。
4. 源用 Unity `Time.fixedTime`；UE 用调用方传入的世界时间。求解节拍与过期判断仍以固定步长 `1/60 s` 为基准。

## 自动化与验收

构建：`BuiltToBreakEditor Win64 Development` 成功（2026-12-06）。

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' (Resolve-Path BuiltToBreak.uproject).Path `
  -dx12 -unattended '-ExecCmds=Automation RunTests BTB.Nav.FleetAvoidance+BTB.Editor.FleetAvoidance' `
  '-TestExit=Automation Test Queue Empty' '-log=Chronology-FleetAvoidance.log'
```

- `BTB.Nav.FleetAvoidance`：**Success**。覆盖对头双舰各自向右舷分离且不反向、速度不超过期望、错层不配对、新航向丢弃旧修正、关闭后直通、邻居上限 8。
- `BTB.Editor.FleetAvoidance`：**Success**。在 `L_Exploration` PIE 中生成两艘 Finch（半径 895 cm、间距 2,685 cm），按固定步进调用正式 `ApplyAutonomousFlight` 1.5 s：`pairs=15`、`corrections=170`、`solves=16`，双方命令分别向 `+Y` / `-Y` 分离并保持前向；关闭 `BTB.FleetRVO` 后配对与修正停止。校验值取自 `Saved/Logs/Chronology-FleetAvoidance.log`。

这段夹具只证明正式调用链会提交样本、应用修正并在开关关闭时停止；没有让两舰在物理推进下实际穿越，也没有与 Unity 录像逐帧对照。

## 求解耗时

`BTB.Nav.FleetAvoidance` 追加了一个 20 舰收敛夹具：20 个样本沿半径 4,000 cm 圆周向心飞行，半径 1,500 cm、期望速度 600 cm/s，连续 1 秒按 1/60 s 提交。11 次求解共记录 1,000 个配对与 1,100 次修正，单次求解平均 **0.007 ms**（`Saved/Logs/Chronology-FullSuite.log`）。这是纯规则层 CPU 时间，不含战斗帧的物理与渲染；满编攻城帧时仍待采样。

全量 `BTB` 套件在 `WorldEntry` 稳定化后跑出 90/90（新增 `BTB.Editor.CargoSpill` 前）与 91/91（含该测试与上面的 20 舰求解断言）两次全绿；`BTB.Editor.WorldEntry` 与 `BTB.Editor.SiegeInterwaveSweep` 均通过。见 `Saved/Logs/Chronology-FullSuite.log`。

## 物理穿越夹具

`BTB.Editor.FleetAvoidancePass` 在 `L_Exploration` PIE 中生成两艘 Finch（半径 895 cm、间距 2,685 cm），每帧用正式 `ApplyAutonomousFlight` 驱动，直到两舰交换 X 顺序。实测 3.7 s 完成穿越，最小中心距 **1,986.1 cm**（半径和 1,790 cm，约 11% 余量），配对 29、修正 338（`Saved/Logs/FleetPass.log`）。

这是悬浮、推进器、Chaos 与 ORCA 一起参与的物理穿越，不是纯命令链；仍不是 Unity 录像的逐帧对照，也不覆盖据点守军与攻城攻击舰的自然波次。

## 固定基线 Unity 同航线

本机用固定基线的 `Builds/RvoDefaultOn/HY-Sandbox.exe`（`-batchmode -nographics`、Null 设备）复跑 `head-on` 航线：

| 指标 | `-no-fleet-rvo` 关闭 | 默认开启 |
|---|---:|---:|
| 航线完成 | 是 | 是 |
| 最小中心距 | 26.89 m | 27.70 m |
| 各舰右舷偏移 | 0.00 m | 14.17 m |
| RVO 配对 / 修正 | 0 / 0 | 2 / 20 |
| 损坏模块 | 0 | 0 |

报告：`Saved/Logs/unity-head-on.json`、`unity-head-on-off.json`。UE 物理夹具：两舰交换位置、最小中心距 19.86 m（半径和 17.90 m）、29 配对/338 修正、无驾驶舱损失。两套飞船的包围盒、速度和采样时长不同，数值不可直接相减；可对照的是"开启后向右舷分流、均完成穿越、无损坏"。

## 其余固定航线

同一构建、同一 Null 设备：

| 航线 | 结果 |
|---|---|
| `stacked`（18 m 错层对向） | 完成；最小中心距 18.00 m；右舷偏移 0.005 / 0 m；配对/修正 0；无损坏。与 UE 规则夹具"错层不配对、期望速度不变"一致。 |
| `wall`（越过 28 m 墙） | 完成；舰心峰值 34.70 m、越过墙厚时舰底 30.22 m、结束 28.91 m；配对/修正 0；无损坏。墙体由高度/静态避障通道处理，RVO 只接管水平会车，和 UE 的分工一致。 |

报告：`Saved/Logs/unity-stacked.json`、`unity-wall.json`。

## 正式入口调用链

`BTB.Editor.WorldEntry` 在正式 Meridian 攻城入口记录到求解器调用：`solves=31`、`samples=1`、`pairs=0`、`corrections=0`（`Saved/Logs/WorldEntryRvo.log`）。这说明正式攻城确实通过 `ApplyAutonomousFlight` 提交样本；但该夹具在攻方出现后立即击杀，守方大部分时间处于机库引导，没有形成自然的两舰威胁对。正式波次的自然会车仍需专门场景（让攻守双方同时巡航）验证。

这仍不是录像逐帧对照，也不是自然波次实航。

## 20 舰交火帧时

用 `BTBFleetEngagementGameMode` 在同一编辑器构建的 `-game` 模式跑 20 舰（每队 10）、1280×720 DX12、6 s 暖机 + 30 s 采样，开/关 RVO 各两轮：

| 轮次 | RVO | P95 | P99 | max | 开火/命中 |
|---|---:|---:|---:|---:|---:|
| 1 | 开 | 11.31 ms | 11.81 ms | 32.16 ms | 5475 |
| 1 | 关 | 11.02 ms | 11.31 ms | 33.28 ms | 5459 |
| 2 | 开 | 11.01 ms | 11.40 ms | 32.12 ms | 5439 |
| 2 | 关 | 10.86 ms | 11.20 ms | 33.78 ms | 5485 |

两轮平均：开启 P95 11.16 / P99 11.61 ms，关闭 10.94 / 11.26 ms，差值约 **+0.22 ms P95（约 2%）**，都在 12 ms 的 P2 预算内；开火与命中数接近，交战强度可比。报告：`Saved/BTBBench/engagement-20-rvo-{on,off}[-2].json`。

限制：编辑器 `-game` 而非打包 Present 帧时；每档仅两轮，尾部峰值受编辑器 GC 影响（L1 归档已记录），因此只作开销量级参考，不作门禁结论。

## 尚未完成

- 正式探索据点守军与 Meridian 攻击舰在自然波次中的对头遭遇：记录最小水平间距、修正次数、是否绕圈或抖动。当前正式入口只观察到求解调用（`WorldEntry` 的 30 次求解），没有自然的两舰威胁对。
- Unity 同航线数值已复跑；录像逐帧对照与固定基线版本回归仍待做。
