# 悬浮飞行核心归档 · 2026-12-03

UE 5.9.0 / CL 60738873，BuiltToBreakEditor Win64 Development，编辑器自动化。源实现为 Unity 固定提交 `a07efb538dd96963cad2bf084ca840326cdeeade` 的 `Flight/HoverFlightController.cs` 与 `Flight/Thruster.cs`。

`ThrusterAllocator.cs` 在该提交中没有调用者，本次不移植；源修正见 [D-09](../../DecisionLog.md)。

## 命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

## 结果

| 检查 | 结果 |
|---|---|
| 编译 | Editor Development 通过，无新增 Error/Warning |
| 自动化 | `BTB.Flight.HoverControl`、`BTB.Flight.HoverThrust` 通过；完整 `BTB` 套件 8 项全部 Success |

`BTB.Flight.HoverControl` 用可手算的输入核对移植数学：

| 断言 | 参考值 |
|---|---|
| 高度 PID 三步（误差 5→3→0，dt 0.02，P/I/D = 100/10/1） | 751.0 / 201.6 / −148.4 |
| 重力补偿（质量 1000，重力 981，容差 10 cm） | 0 / 490500 / 981000 |
| 倾斜 30°（限幅 15°，P/D = 8/2，角速度 2 rad/s） | 力 8.18879，方向沿倾斜轴 |
| 20° 倾斜单步稳定（平滑 5，dt 0.02，效率 0.8） | −1.39626 rad/s |
| 航向捕获与纠偏（响应 5，dt 0.02） | 0.452419 → 0.419205 |
| 航向跨越 ±170° | 取最短路径，−0.066436 |

`BTB.Flight.HoverThrust` 覆盖：按最大推力比例分配、升降需求夹紧、停用推进器份额不重分配、倾斜助力随力臂与投影加权、共心推进器无倾斜项、供电缩放、最大值夹紧、变化率上下限与零/负增量保护。

## 判据对照

| ParityMatrix 验收点 | 状态 |
|---|---|
| F01 悬浮、升降、横移与失电退出 | ⚠️ 控制数学已实现并测；刚体、输入与退出路径待载具集成 |
| F02 推力限幅、方向、失电后可用推力 | ⚠️ 分配与限幅已实现并测；六向推力预算与 Unity 运行时对照待做 |

## 未覆盖

- 载具刚体、COM 与世界位姿的接入；Q/E/WASD 输入。
- 失电退出、所有权切换、模式切换时的清理。
- 与 Unity 运行时同一场景的逐帧数值对照。
- 六向推力预算（技术路线 `FThrustModel`）与 AI 航迹控制（`FlightControlMath.StepCourse`）。

## 源文件编码备注

固定提交中 `ThrusterAllocator.cs` 为 GB18030，其余 Flight 源文件为 UTF-8。比对源码时按文件逐个判定编码，不要整目录按一种编码读取。

## 补充：六向推力预算与航迹步进（2026-12-03）

`FThrustModel::AvailableAcceleration` 移植 `FlightPropulsionControl.AvailableAcceleration`：按方向汇总主推进器的余弦投影、固定通用推进器的喷口投影、可转向通用推进器的全向推力，并乘已确认供电效率；悬浮推进器不计入巡航预算。`FFlightControlMath` 提供 `ResponseBlend` 与水平面 `StepCourse`（限制转向速率与加速度，Z 轴向上）。

`BTB.Flight.ThrustModel` 覆盖：主推进器正向/背向/45°、固定与可转向通用推进器、悬浮排除、停用与外部推进器、供电效率、负推力、0.01 质量下限与多源累加。`BTB.Flight.Course` 覆盖：每步 1.8° 转向、制动、静止起步、整窗转向、零转向率、忽略垂直分量与响应混合。

未覆盖：`FlightPropulsionControl` 的油门/制动迟滞状态机与刚体集成。

## 补充：推进控制与生产载具（2026-12-03）

`FPropulsionControl` 移植 `FlightPropulsionControl`：参考速度转朝向与比例油门、制动迟滞（超速 75 cm/s 进入、20 cm/s 退出）、转向 25°/8°、阻尼前馈与 0.08 s 能力缓存；阈值按 1 m/s = 100 cm/s 换算，能力查询由调用方用 `FThrustModel` 提供。`BTB.Flight.Propulsion` 覆盖上述分支。

生产载具 `ABTBVehicle` + `UBTBHullBody` 已把 Finch 装配为单一 Chaos 复合刚体（95 盒、592 kg），注册 38 个供电节点与 13 个悬浮推进器，在固定步内经 `IUnitBody` 施力，按六向预算与推进控制对通用推进器施力。`BTB.Sim.Vehicle` 验证施力、失电停推、恢复与高度指令；细节与未覆盖项见 [装配与载具归档](../2026-12-03-assembly/index.md)。

未覆盖：玩家按键映射、AI 巡航闭环、与 Unity 运行时的推力/高度数值对照。