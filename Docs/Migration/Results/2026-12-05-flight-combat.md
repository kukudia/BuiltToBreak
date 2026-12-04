# 操控、战斗与伤害迁移：第一批验收

在 BuiltToBreak 当前 checkout、UE 5.9.0 / CL 60738873 验证。Unity 固定基线的 HoverFlightController 用 Q 升、E 降，每 0.02 s 移动目标 0.2 m，释放时按当前位置锁高。

| 核对项 | 实测 |
|---|---|
| `./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'` | Editor 构建、59 项自动化通过，含正式菜单入口及 Vehicle 的双步追赶和松键回归。日志 `Saved/Logs/CI-01028fea-66a7-41bb-8f83-561b72929de9.log`。 |
| `./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render` | DX12：42 次守卫命中、2 次驾驶舱爆裂、2 个残骸刚体及一次返航结算。日志 `Saved/Logs/P3Siege-89ae2be2-8726-4df1-a742-6e73c43c0816.log`。 |
| `node Tools/Migration/export-design-parts.mjs D:/git_projects/Unity/HY-Sandbox --check` | 18 种部件与固定 Prefab 一致，装配测试核对驾驶舱 1000 N·s、100 地形能量、1000 cm、0.375。 |

仍需验证旋转大部件边缘的独立命中样本、爆炸断边/冲量/地形效果，以及两端实际键鼠手感。