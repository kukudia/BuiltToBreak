# Thruster 迁移与验收

主推进器在 Unity 主线 `ffd6dc00` 进入，通用和悬浮推进器在 `3c1e6eca` 加入；UE 时间线将其并入 F02。固定基线 `a07efb538dd96963cad2bf084ca840326cdeeade` 的 `Assets/Scenes/Build.unity` 在部件栏引用了两种尺寸的悬浮推进器。UE 已有主推、通用和悬浮运行逻辑、攻城 F1 读数与喷焰；核对后补齐小型悬浮推进器、通用喷口对准以及主推/通用推进负载。

- 小型悬浮使用原版 GUID `29eb1bce55e48f44d806a223863d6e14`、1 kg、上侧单连接点、200 N、75 N/s，供电门槛和额定功率为 50/100。它由工坊现有部件目录发现，沿用通用方块美术回退。
- 通用推进器的两个 Prefab 都配置 `alignVisual: 1` 和 `rotationSpeed: 5`，源脚本按 60 Hz 换算为 300°/s。喷口与目标方向的点积达到 0.995 后才出力。主推仍按固定朝向投影，两类共用舰船油门，仅在分配能满足功率门槛后输出实际力。HUD 和喷焰读取实际推力。

正式入口：主菜单 → 工坊 → 飞行部件，核对小型悬浮件可选、只能以支持的连接面安装；保存测试副本后重新打开确认部件保留。主菜单选择 Finch → 探索：从静止给前进再反向，核对转向期间无侧向喷焰，对准后才有反推。松键且停止后推进功率请求应清除。攻城可从 F1 查看同一份实际推力与功率。验收不覆盖返航导引、可见喷口模型转动或 Unity 画面及手感对照。

在 `D:/git_projects/UE/BuiltToBreak` 使用 UE 5.9 CL 60738873：`./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'`。关键断言位于 [Finch 载具测试](../../../Source/BuiltToBreak/Private/Sim/Tests/VehicleTest.cpp) 与 [部件目录测试](../../../Source/BTBRuntime/Private/Power/Tests/PowerNetworkTest.cpp)。

- 固定基线导出检查：37 个部件定义一致。Editor 构建通过。
- NullRHI：78 项，77 项通过，包括 `BTB.Sim.Vehicle` 的反向转向、停用、恢复和松键，`BTB.Power.Catalog` 的小型悬浮部件数据，以及正式菜单 PIE 的 `BTB.Editor.ExplorationPointer` 和 `BTB.Editor.WorldEntry`。唯一失败是 `BTB.Editor.SiegeSceneHangar` 等不到可见机库标记。
- DX12 PIE：`BTB.Editor.SiegeSceneHangar` 通过。同一轮 `BTB.Editor.ExplorationPointer` 的 Alt 捕获断言失败，因此实际键鼠焦点仍需复测。未做推进器画面、工坊手动装配和 Unity 运行时对照。
