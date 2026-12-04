# 操控、战斗与伤害迁移：第一批验收

在 BuiltToBreak 当前 checkout、UE 5.9.0 / CL 60738873 验证。Unity 固定基线的 HoverFlightController 用 Q 升、E 降，每 0.02 s 移动目标 0.2 m，释放时按当前位置锁高。

| 核对项 | 实测 |
|---|---|
| `./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'` | 本轮 Editor 构建和 `BTB` 自动化通过；涵盖推进控制、供电、碰撞伤害、断裂、体素球伤害。 |
| `./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render` | DX12 LiveCombat 通过：4 座机库、2 座可部署、部署 2 艘、生成并击毁 2 艘敌舰、返航结算 1 次、金币 2640、基地生命归零。日志 `Saved/Logs/P3Siege-eb6536fa-b35c-44b7-ba0d-4c33d74e3265.log`，报告和两张截图在 `Saved/BTBSiege/`。 |
| `node Tools/Migration/export-design-parts.mjs D:/git_projects/Unity/HY-Sandbox --check` | 20 种部件与固定 Prefab 一致，装配测试核对驾驶舱 1000 N·s、100 地形能量、1000 cm、0.375 和主推进器 500/4000 N。 |

| `./Tools/Migration/run-p2-trial-smoke.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Rendered` | DX12 Editor 试炼通过：实际射线命中、胜利/失败、暂停和两种重开；日志记录 Fire、Hit、Explosion。`Saved/Logs/P2Trial-4d485617-1111-4473-99ff-d75e8053e00a.log`。旧脚本曾因随机流程未出现 Explosion 而误报失败，已改为只断言试炼稳定的 Fire/Hit，爆炸由 Meridian LiveCombat 验收。 |
| `RunUAT BuildCookRun ... -archive Saved/FlightCombatPackage` | 本轮重建 Win64 Development：编译、全量 Cook 464 packages、Stage/Pak/Archive 成功，IoStore 收录 558 packages，归档 `Saved/FlightCombatPackage/Windows`。从新归档 EXE 启动 DX12 `-BTBTrialSmoke`，D3D12 初始化并通过暂停/胜利/重开/失败/重开；无 fatal/ensure/assert。日志 `Saved/Logs/PackagedTrial-rerun-20261205.log`。 |
| `BTB.Sim.Fracture` | 自动化通过：正式驾驶舱爆炸链对相对位置刚体施加非零冲量，速度保持在 5000 cm/s 上限内；0.5 s 内碰撞伤害被 ExplosionProtection 阻断，1.1 s 后恢复。 |
| `BTB.Editor.WorldEntry` | 自动化通过：从正式探索 Stage 触发驾驶舱致命命中和 `ReleaseDestroyedHull()`，确认爆点内实体地形格被 `ABTBWorldStage::DamageTerrainSphere` 移除。 |

本轮验证了固定步悬浮/升降、真实武器射线和实际命中点、断裂后刚体重建、生产驾驶舱爆炸冲量与碰撞保护、正式探索地形球形破坏、DX12 试炼结果流、Meridian 炮火/驾驶舱爆炸/返航，以及打包版 DX12 试炼。C01-2 的确定性概率抽样、半径边界和概率 0/1 仍未完成；C01-3 的碎片角速度与 Unity 手感对照仍需人工/跨引擎验证；C01-4 的建筑支撑刷新依赖 W01，尚未验收。键鼠真实手感、旋转大部件边缘命中及 Unity 运行时数值对照仍需人工验证。
## 地图资源核对

正式地图包为 L_FinchPreview、L_Exploration、L_ExplorationOutpost、L_MeridianSiege、L_BuildWorkshop。DefaultEngine.ini 将 Finch 设为默认/编辑器入口，DefaultGame.ini 五张地图均在 MapsToCook；L_ExplorationOutpost 由探索 Host 流送，Meridian 同时支持正式探索流送和独立入口。本轮 Cook/Stage/Pak 完成，但未另行从 IoStore 清单逐图列举检查；包级 `BTBTrialSmoke` 实际打开试炼地图并完成状态流。
