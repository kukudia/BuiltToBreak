# 舰队会车避让移植准备

排期 `03ac9ecc`（2026-12-02 `Trial RVO2 for horizontal autonomous fleet passing`），`fbdb05a2` 默认启用。本条只做源码核对和接入方案，未改 UE 代码。

## 源行为

`Assets/Scripts/Features/Navigation/Vessels/FleetReciprocalAvoidance.cs` 是每艘自治舰共享的静态求解器：

- 每 `0.1 s` 对全舰队求解一次，使用上一物理步的快照；`Horizon = 2.5 s`，每舰最多 `8` 个邻居。
- 只处理同场景、水平威胁对；`Threatens` 用闭合速度估计 `[0, Horizon]` 内的最近距离，要求高度区间（含双方垂直速度造成的升降）重叠 `0.25 m`，水平最近距离不超过 `1.44 × (半径和)²`。
- 头对头判定为航向点积 `< -0.6`；两侧各向自己的右舷偏 `0.35` 倍横向单位，再交给 ORCA。
- 实际求解用第三方 RVO2：`HullOrcaSolver` 直接调用 `Agent.computeNewVelocity()`，`Simulator` 只做单步；每个 Agent 的 `radius = max(hull.extents.x, hull.extents.z)`，`maxSpeed = 期望速度大小`，`timeHorizon = 2.5`。
- 求解结果与期望速度的差作为 `Correction` 缓存；只有新期望与上次求解方向点积 `> 0.8 × |a||b|` 且修正量 `² > 0.0025` 时才应用，避免新航向继承旧机动。
- 当期望速度平方 `< 0.04` 时移除该舰；过期、玩家驾驶、无驾驶舱、仿真未激活的舰不参与。
- 启动参数 `-no-fleet-rvo` 可整体关闭；默认开启。

接入点在 `VesselNavigation.ConstrainVelocity`：先 `Evaluate(unit, hull, velocity, desired)`，再交给本地避障与速度约束。即会车修正只改水平期望速度，垂直由现有升降逻辑保持。

## UE 现状

- `BTB::Nav::ChooseFlightVelocity`（`FlightPerception.h`）已做远近场减速、横穿预判与任务目标过滤，没有舰队两两互惠求解。
- 自治输入在 `BTBAutonomousFlight.cpp` 取 `Selected` 后写 `Frame.MoveX/MoveY`；这里是插入会车修正的最低风险位置，修正后仍走现有 `ApplyInputFrame`。
- 舰体半径可由 `GetComponentsBoundingBox` 或 `UBTBHullBody` 的现有包围盒取得；高度过滤可直接用同一 `FBox`。

## 两种可选路线

1. **移入 ORCA 子集**：只带 `Agent`／`Simulator` 单步所需代码，去掉 KdTree 与线程、障碍物，保留 `computeNewVelocity` 与线性规划。工作量大，但最接近源行为，能用源的 `PairCount`／`CorrectionCount` 做对照。
2. **等价简化规则**：保留快照、`0.1 s`、`2.5 s`、`8` 邻居、高度过滤与头对头右舷偏置，把 ORCA 换成“对威胁邻居施加侧向修正并按最近距离限速”。实现小，但会车轨迹不会与源逐值一致，必须把差异写进验收。

建议先用方案 2 接通玩法，再用方案 1 替换求解器；两种都保持 `-no-fleet-rvo` 等价开关，默认开启。

## 验收夹具

- 规则层：两舰正对、交叉、同向快慢、上下分层、玩家驾驶排除、8 邻居上限、0.1 s 求解节拍、修正衰减与 `-no-fleet-rvo` 关闭。
- 正式入口：探索据点守军与攻城攻击舰各一组对头航线，记录最小水平间距、修正次数、是否绕圈或抖动；与固定基线 Unity 的会车录像对照。
- 性能：满编攻城时求解耗时单列，不能把 `0.1 s` 求解摊进每帧；现有 `BTB.Editor.FlightPerception` 夹具继续通过。

## 风险

- 会车修正与现有远场让行可能叠加，需要限制修正量不超过期望速度大小，并保留现有碰撞保护。
- 编队部署与攻城波次都用同一飞控；接入点若放在 `BTBAutonomousFlight`，必须确认玩家接管舰不进入求解集合。
- 源用 `Time.fixedTime` 与物理步；UE 需用固定步累积时间，不能用渲染帧时间。
