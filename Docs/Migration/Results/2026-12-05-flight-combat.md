# 操控、战斗与伤害迁移：第一批验收

在 BuiltToBreak 当前 checkout、UE 5.9.0 / CL 60738873 验证。Unity 固定基线的 HoverFlightController 用 Q 升、E 降，每 0.02 s 移动目标 0.2 m，释放时按当前位置锁高。

| 核对项 | 实测 |
|---|---|
| `./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'` | 在 `614d9af` 重新构建 Editor，`BTB` 自动化 60/60 通过。覆盖主菜单至正式探索和攻城入口、推进控制、供电、碰撞伤害、断裂和体素球伤害。日志 `Saved/Logs/CI-5d44434e-87f8-4319-a1ab-967c23b7e707.log`。 |
| `./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render` | DX12 LiveCombat 通过：4 座机库、2 座可部署、部署 2 艘、生成并击毁 2 艘敌舰、返航结算 1 次、金币 2640、基地生命归零。日志 `Saved/Logs/P3Siege-eb6536fa-b35c-44b7-ba0d-4c33d74e3265.log`，报告和两张截图在 `Saved/BTBSiege/`。 |
| `node Tools/Migration/export-design-parts.mjs D:/git_projects/Unity/HY-Sandbox --check` | 20 种部件与固定 Prefab 一致，装配测试核对驾驶舱 1000 N·s、100 地形能量、1000 cm、0.375 和主推进器 500/4000 N。 |
| `./Tools/Migration/run-p2-trial-smoke.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Rendered` | DX12 Editor 试炼通过：实际射线命中、胜利/失败、暂停和两种重开；日志记录 Fire、Hit、Explosion。`Saved/Logs/P2Trial-4d485617-1111-4473-99ff-d75e8053e00a.log`。旧脚本曾因随机流程未出现 Explosion 而误报失败，已改为只断言试炼稳定的 Fire/Hit，爆炸由 Meridian LiveCombat 验收。 |
| `RunUAT BuildCookRun ... -archive Saved/FlightCombatPackage` | 本轮重建 Win64 Development：编译、全量 Cook 464 packages、Stage/Pak/Archive 成功，IoStore 收录 558 packages，归档 `Saved/FlightCombatPackage/Windows`。从新归档 EXE 启动 DX12 `-BTBTrialSmoke`，D3D12 初始化并通过暂停/胜利/重开/失败/重开；无 fatal/ensure/assert。日志 `Saved/Logs/PackagedTrial-rerun-20261205.log`。 |
| 归档 EXE `L_MeridianSiege -BTBSiegeSmoke -BTBSiegeLiveCombat -dx12` | 包级 DX12 LiveCombat 通过：4 座机库、2 座可用并部署、42 次守卫命中、2 艘敌舰击毁、2 次驾驶舱爆炸、2 艘残骸流程、返航结算 1 次后基地判负；`passed=true`，无 fatal/ensure/assert。报告 `Saved/PackagedMeridianCore.json`，日志 `Saved/Logs/PackagedMeridianCore.log`。 |
| 归档 EXE `L_Exploration -BTBModeSmoke -dx12` | 包级 DX12 探索/攻城切换通过：探索流送至 Meridian 后返回探索；报告 `passed=true`、结束状态 `Exploring`、探索 Stage 和玩家载具有效，攻城 Stage 和流送关卡已卸载。报告 `Saved/PackagedMode-837265cbad8649ebba307792ada53047.json`，日志 `Saved/Logs/PackagedMode-837265cbad8649ebba307792ada53047.log`。 |
| `BTB.Sim.Fracture` | 自动化通过：正式驾驶舱爆炸链对相对位置刚体施加非零冲量，速度保持在 5000 cm/s 上限内；0.5 s 内碰撞伤害被 ExplosionProtection 阻断，1.1 s 后恢复。 |
| `BTB.Editor.WorldEntry` | 自动化通过：从正式探索 Stage 触发驾驶舱致命命中和 `ReleaseDestroyedHull()`，确认爆点内实体地形格被 `ABTBWorldStage::DamageTerrainSphere` 移除。 |
| `BTB.Design.Topology` | 新增生产共用爆炸候选规则的确定性注入测试：概率 0 不取样且不切边；概率 1 包含半径边界但不作用半径外；样本等于概率时不切；确定样本选择应用到连接图后双向边被移除且稳定索引的组件正确分开。 |
| 最新 Win64 包 DX12 复测 | C++ 断边判定改动后重建 Cook/Stage/Pak 成功。新包再次通过 Meridian LiveCombat（42 命中、2 驾驶舱爆炸、2 敌舰击毁、1 返航结算）和 `BTBTrialSmoke`；日志 `Saved/Logs/Separation-Meridian.log`、`Saved/Logs/Separation-Trial.log`。 |

本轮验证了固定步悬浮/升降自动化、武器射线实际命中、断裂后刚体运动继承、生产驾驶舱爆炸冲量与保护窗口、探索地形破坏、DX12 试炼和包级 Meridian 实战。C01-2 已覆盖共用候选规则的确定性阈值和半径边界，但完整多部件注入断边集与 Unity 对照、随机分布统计仍未完成；C01-3 的角速度继承由自动化验证，Unity 数值/实机碎片旋转对照仍待；C01-4 的建筑支撑刷新依赖 W01。真实键鼠操控手感和旋转大部件边缘命中仍需人工验证。

## 地图资源核对

在归档包的 `BuiltToBreak-Windows.utoc` 中逐项确认 `L_FinchPreview`、`L_Exploration`、`L_ExplorationOutpost`、`L_MeridianSiege` 和 `L_BuildWorkshop` 五张 `.umap` 均有 `ExportBundleData` 条目。复现时从项目根目录执行：

```powershell
$toc = (Resolve-Path 'Saved/FlightCombatPackage/Windows/BuiltToBreak/Content/Paks/BuiltToBreak-Windows.utoc').Path
$csv = Join-Path (Resolve-Path 'Saved').Path 'FlightCombat-IoStore.csv'
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealPak.exe' IoStore "-ListContainer=$toc" "-Csv=$csv"
rg '/Maps/L_(FinchPreview|Exploration|ExplorationOutpost|MeridianSiege|BuildWorkshop)\.umap' $csv
```

使用同一归档 EXE 以 `/Game/BTB/Maps/L_Exploration -BTBModeSmoke -dx12 -RenderOffscreen -windowed -ResX=1280 -ResY=720 -unattended -nosplash` 启动。D3D12 SM6 初始化成功，脚本验证探索流送至 Meridian 再返回探索。报告为 `passed=true`，结束状态为 `Exploring`，探索 Stage 和玩家载具有效，攻城 Stage 和流送关卡已卸载。报告和日志分别在 `Saved/PackagedMode-837265cbad8649ebba307792ada53047.json` 和 `Saved/Logs/PackagedMode-837265cbad8649ebba307792ada53047.log`。工坊的运行证据来自 Editor `BTB.Editor.WorkshopEntry`，本次包级复测覆盖试炼和探索至攻城的切换。
