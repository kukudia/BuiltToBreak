# P3 M9 世界层验收（2026-12-04）

本页保存探索世界真实远端巡逻队切换到统计模式、再回场恢复的运行时证据。

## 命令

```powershell
./Tools/Migration/run-p3-m9.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

## 场景

- `ABTBWorldStage` 在世界初始化时生成 4 艘 Finch 巡逻舰，位于出生点西侧 **350 m**，朝向远离玩家；它们不是纯数据，而是真实 `ABTBVehicle`。
- M9 配置：进入 300 m、退出 150 m、5 Hz 步长。
- 玩家出生时距离 350 m、巡逻队位于相机后方，满足“远 + 离屏 + 无交互”，立即关闭 Actor tick/物理，改用统计路径。
- 2 s 后统计路径推进 **802 cm**（400 cm/s × 2 s，10 个 0.2 s 步），随后把玩家传送到巡逻队东侧 120 m；距离低于 150 m，巡逻队恢复 tick/物理并回到逐帧仿真。

## 结果

| 项 | 实测 |
|---|---:|
| 巡逻舰 | 4 |
| 起始已抽象 | true |
| 抽象 2 s 位移 | 801.9 cm |
| 统计步数 | 10（5 Hz） |
| 靠近后恢复 | true |
| 结论 | `passed=true` |

原始报告见 [m9-world.json](m9-world.json)。

## 实现要点

- `ABTBWorldStage::SpawnFarPatrol` 用 `EnsureSurfaceZAt` 在地形上生成 4 艘真实舰，关闭 tick/物理。
- `TickFarPatrol` 用 `FFleetAbstraction` 的滞回与 5 Hz 积分推进位置，再写回 Actor；回场时恢复 tick/物理与悬浮。
- `-BTBM9Smoke` 校验数量、起始抽象、2 s 位移、接近后恢复；`run-p3-m9.ps1` 检查报告与日志。
- 已加入 `ue-perf.yml`，产物随性能 workflow 上传。

## 边界

- 巡逻队不参与战斗，世界层只演示“远/离屏/无交互 → 统计 → 回场”的距离切换；伤害交换/资源消耗公式由 `BTB.Sim.FleetAbstraction` 的全步进对照覆盖。
- 滞回阈值在探索世界配置为 300/150 m，不是全局 600/300 m；600/300 的组合已由核心测试覆盖。
- 没有在 40 舰 L1 中启用 M9（L1 要求全舰可见满编）。
