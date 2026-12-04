# 操控、战斗与伤害迁移：第一批验收

在 BuiltToBreak 当前 checkout、UE 5.9.0 / CL 60738873 验证。Unity 固定基线的 HoverFlightController 用 Q 升、E 降，每 0.02 s 移动目标 0.2 m，释放时按当前位置锁高。

| 核对项 | 实测 |
|---|---|
| `./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'` | Editor 构建、60 项自动化通过，含主推进器目录、爆炸断边拓扑、体素材料硬度及边界累积测试。日志 `Saved/Logs/CI-17ba3f56-9e20-4b64-8144-c95a20b758df.log`。 |
| `./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render` | DX12：42 次守卫命中、2 次驾驶舱爆裂、2 个残骸刚体及一次返航结算。日志 `Saved/Logs/P3Siege-89ae2be2-8726-4df1-a742-6e73c43c0816.log`。 |
| `node Tools/Migration/export-design-parts.mjs D:/git_projects/Unity/HY-Sandbox --check` | 20 种部件与固定 Prefab 一致，装配测试核对驾驶舱 1000 N·s、100 地形能量、1000 cm、0.375 和主推进器 500/4000 N。 |

| `./Tools/Migration/run-p2-trial-smoke.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'` | 真实游戏世界试炼 smoke 通过：实际命中点、胜利/失败、暂停和两种重开。日志 `Saved/Logs/P2Trial-5449c3ed-a10b-49a6-8022-3dd35eaf2a3a.log`。 |
| `RunUAT BuildCookRun ... -archive Saved/FlightCombatPackage` | Win64 Development 包构建成功；包内含 `BuiltToBreak.exe`、IoStore 容器和五张地图的 UFS 清单。打包版 `-BTBMenuSmoke` 通过 Finch 菜单，探索/Outpost 流送/Meridian 往返与工坊 `-BTBBuildSmoke` 均通过。 |

爆炸断边、冲量和体素地形链已由 BTB.World.VoxelBlast、BTB.Sim.Fracture 及正式攻城链覆盖；试炼射线现在以实际命中点归属部件。仍需 DX12 手工核对旋转大部件边缘命中与键鼠手感，建筑坍塌依赖 W01。
## 地图资源核对

正式地图包为 L_FinchPreview、L_Exploration、L_ExplorationOutpost、L_MeridianSiege、L_BuildWorkshop。DefaultEngine.ini 将 Finch 设为默认/编辑器入口，DefaultGame.ini 五张地图均在 MapsToCook；L_ExplorationOutpost 由探索 Host 流送，Meridian 同时支持正式探索流送和独立入口。
