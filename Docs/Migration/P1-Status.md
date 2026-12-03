# P1 出口状态（2026-12-03）

本页把迁移纲领 §7 的 P1 出口逐项落到证据与剩余项。所有代码验证可通过 `./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'` 复跑：编译通过，**38 项 `BTB.*` 自动化全部 Success**（P1 收口时为 21 项，P2 验收轮新增输入/AI/索敌/避障/断裂/碰撞/簇/音频/UI/工具测试）。

## 1. §2.5 前 6 步

| 步骤 | 状态 | 证据 |
|---|---|---|
| 1. 模块骨架 | 完成 | `BTBRuntime`（纯逻辑）+ `BuiltToBreak`（Chaos/Actor），P0 基准工具独立 |
| 2. 数据与拓扑 | 完成 | [DesignFormat](DesignFormat.md)；`BTB.Design.Store/Topology`；Finch 95 部件/125 边/单连通分量 |
| 3. 刚体/断裂与原生实例化 | 完成（运行时切分属 C01） | [FShipBody](../../Source/BTBRuntime/Public/Assembly/ShipAssembly.h) 质量/质心/惯量/断裂计划；[UBTBHullBody](../../Source/BuiltToBreak/Public/Sim/BTBHullBody.h) 95 盒复合刚体 592 kg；P0 Chaos 切分探针 |
| 4. 激活集和供电 | 完成 | `BTB.Sim.Activation/WakeAudit/World`；`BTB.Power.*`（局部坐标覆盖、8000/3090） |
| 5. 损伤、飞行 | 完成（数值对照待 Unity） | [FDamageModel](../../Source/BTBRuntime/Public/Combat/DamageModel.h)；`BTB.Flight.*`、`BTB.Sim.Vehicle` |
| 6. Siege/天气 | 调度核心完成，场景属 P3 | [FPhaseClock](../../Source/BTBRuntime/Public/Siege/PhaseClock.h)、[FWeatherDirector](../../Source/BTBRuntime/Public/Weather/WeatherDirector.h)；`BTB.Siege.PhaseClock`、`BTB.Weather.Director` |

## 2. 工具链

| 工具 | 状态 | 证据 |
|---|---|---|
| `BTBBench` | 可跑 | P0 四路径/查询/Chaos/装配报告与其他 JSON |
| `BTBBudgetGuard` | 可跑 | `FGuard` 严格退出码与预算 CSV |
| `BTBWakeAudit` | 可跑 | 世界每 10 帧独立审计，违规写 `wake.csv` 并 ensure |
| Insights 通道 | 可跑 | 9 个 `BTB.*` 计数器；trace 中可检出全部名称（见[装配归档](Results/2026-12-03-assembly/index.md#insights-通道实测)） |

## 3. §5.5 原生路径决策

已记录 [D-19](DecisionLog.md)：原生 ISM/HISM 路径在 P0 实测预算内，不引入自定义 Compute；列出触发与反转条件。

## 4. 2/10/20/40 舰空转曲线

已补齐各 3 次 DX12 打包采样，见 [曲线归档](Results/2026-12-03-curve/index.md)。**注意**：本会话的 60 Hz 虚拟显示器把帧间隔压在 16.5 ms，用 P0 旧包复跑得到同一组数字，因此本轮只用于相对曲线；绝对门槛需在 P0 显示配置下重跑。

## 5. ParityMatrix P1 行

| 行 | 当前状态 | 还差 |
|---|---|---|
| B01 | 吸附/占用/驾驶舱/撤销/导出、Ghost/建造距离、选择/移动/旋转/删除、HUD/DrawDebug/音效已实现并测 | 连接器精确配对/自动朝向、鼠标轴拖拽手柄；Unity 运行时对照 |
| B02 | 正式部件目录、四类目标目录/CRUD/空构型、存读与会话往返已测 | Unity 运行时重读、正式 UI 美术 |
| B05 | 静态图与装配共用碰撞盒尺寸，95/125/1 已测 | Unity 运行时边集逐边比对 |
| P01 | 局部坐标电网、失电/重连、世界串联已测 | Unity 运行时分配值对照（需固定姿态） |
| F01 | 生产载具（Chaos 刚体、Q/E、失电退出）已测 | 玩家按键映射；Unity 运行时数值对照 |
| F02 | 分配/限幅/供电缩放/六向预算/推进控制已测 | Unity 运行时数值对照；巡航模式 |

P1 行的核心代码侧已补齐；B01 的连接器精确配对/自动朝向与鼠标轴拖拽仍可在仓库内补，其余剩余项依赖 Unity 运行时采样或 P2 的输入/断裂集成。

## 6. 明确不在本阶段

- 运行时断裂（碎片刚体、速度继承、供电重注册）→ C01 / P2。
- 碰撞事件到伤害的接线、销毁表现、攻城阶段门控 → C03 / P2。
- 玩家设备输入、HUD、主菜单 → U01/U02 / P2。
- Siege/天气的场景、表现与 Unity 对照 → S01/T01 / P3。
- Present 间隔（ETW/PresentMon 权限）与绝对帧时复核 → P2 起持续采集。
