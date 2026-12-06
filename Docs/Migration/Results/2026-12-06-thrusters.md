# Thruster 迁移与验收

本轮检查了 DX12 中 UE 导入骨架的 LOD0 顶点。两个排气口沿网格 −Y 开口，旧实现误用 −X。运行时只给喷口子骨加入姿态补偿，双喷焰锚取自开口截面。探索 F1 打开时释放指针，关闭时恢复瞄准，仍可用 Alt 临时释放指针。

主推和通用推进共用 2.5/s 的油门变化率，取自 Unity 基线 `EnemyController.movementResponseRate` 与序列化的 `BlocksParent.prefab`。Unity 键盘输入本身是直接赋值，本轮按需求将原版共享速率用于 UE 玩家松键，沿最后输入方向衰减，归零后撤销负载。满油门约 0.4 秒降至零。悬浮沿用自己的部件变化率，失电仍立即停止输出。

本轮 UE 5.9 Editor 构建通过。DX12 载具测试验证已供电的通用推进器双喷焰位置和方向、松键衰减及断电停止，推进控制、炮塔骨架和攻城机库回归通过（`Saved/Logs/Thruster-Alignment-Final.log`）。正式探索 PIE 通过坐标定位和模拟左键切换 Main → Universal → Hover，验证 F1 关闭后恢复瞄准，以及 W/D/S/A 持续转向（`Saved/Logs/Thruster-Alignment-Delivery.log`）。Standalone 画面和实际键鼠留作手动对照。

最新复测：正式探索中模拟 W → D → S → A，每次新方向首次进入物理命令时，已供电的通用推进器仍有推力。玩家飞行方向取相机相对输入，制动按原规则；AI 保留速度误差导引。对照 Unity 固定基线确认其转向速率为 300°/s，并且原版有喷口对准门槛；UE 按切键不断推的要求去掉该门槛，动画继续按每帧增量转向，双喷焰跟随骨骼。下面的对准门槛记录是早期验收历史。

UE 5.9 Editor 增量构建通过。DX12 通过 `BTB.Editor.ExplorationThrusters`、`BTB.Flight.Propulsion`、`BTB.Sim.Fracture`、`BTB.Sim.Vehicle` 和 `BTB.Sim.VehicleTurretRig`；载具测试覆盖方向切换、断电恢复，以及 120 Hz 下没有新物理步时喷口和喷焰实例仍在转动。记录：`Saved/Logs/Thruster-Input-Final.log`。未做 Standalone 的实际键鼠和画面对照。

主推进器在 Unity 主线 `ffd6dc00` 进入，通用和悬浮推进器在 `3c1e6eca` 加入；UE 时间线将其并入 F02。固定基线 `a07efb538dd96963cad2bf084ca840326cdeeade` 的 `Assets/Scenes/Build.unity` 在部件栏引用了两种尺寸的悬浮推进器。UE 已有主推、通用和悬浮运行逻辑、攻城 F1 读数与喷焰；核对后补齐小型悬浮推进器、通用喷口对准以及主推/通用推进负载。

- 小型悬浮使用原版 GUID `29eb1bce55e48f44d806a223863d6e14`、1 kg、上侧单连接点、200 N、75 N/s，供电门槛和额定功率为 50/100。它由工坊现有部件目录发现，沿用通用方块美术回退。
- 通用推进器的两个 Prefab 都配置 `alignVisual: 1` 和 `rotationSpeed: 5`，源脚本按 60 Hz 换算为 300°/s。喷口与目标方向的点积达到 0.995 后才出力。主推仍按固定朝向投影，两类共用舰船油门，仅在分配能满足功率门槛后输出实际力。HUD 和喷焰读取实际推力。

正式入口：主菜单 → 工坊 → 飞行部件，核对小型悬浮件可选、只能以支持的连接面安装；保存测试副本后重新打开确认部件保留。主菜单选择 Finch → 探索：从静止给前进再反向，核对转向期间无侧向喷焰，对准后才有反推。松键且停止后推进功率请求应清除。攻城可从 F1 查看同一份实际推力与功率。验收不覆盖返航导引、可见喷口模型转动或 Unity 画面及手感对照。

在 `D:/git_projects/UE/BuiltToBreak` 使用 UE 5.9 CL 60738873：`./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'`。关键断言位于 [Finch 载具测试](../../../Source/BuiltToBreak/Private/Sim/Tests/VehicleTest.cpp) 与 [部件目录测试](../../../Source/BTBRuntime/Private/Power/Tests/PowerNetworkTest.cpp)。

- 固定基线导出检查：37 个部件定义一致。Editor 构建通过。
- NullRHI：78 项，77 项通过，包括 `BTB.Sim.Vehicle` 的反向转向、停用、恢复和松键，`BTB.Power.Catalog` 的小型悬浮部件数据，以及正式菜单 PIE 的 `BTB.Editor.ExplorationPointer` 和 `BTB.Editor.WorldEntry`。唯一失败是 `BTB.Editor.SiegeSceneHangar` 等不到可见机库标记。
- DX12 PIE：`BTB.Editor.SiegeSceneHangar` 通过。同一轮 `BTB.Editor.ExplorationPointer` 的 Alt 捕获断言失败，因此实际键鼠焦点仍需复测。未做推进器画面、工坊手动装配和 Unity 运行时对照。

后续表现修复：探索和攻城共享 F1 面板，按 Hover、Main、Universal 排列；探索右侧常驻按钮，按住 Alt 后可点击。通用推进器的原骨架保留底座，喷口子骨和两股喷焰随实际喷口方向转动。两种 Hover 复用同一个模型，尺寸 1:2。DX12 素材预览确认圆形开口位于导入网格 +Y 面；装配、图标和喷焰共用将该面旋至局部 -Z 的变换。[资产来源、设置和烘焙命令](../PartArt.md)

通用喷口按 Unity 的方向和世界上轴构造目标姿态，整个姿态以 300°/s 转向。这样反向或舰体倾斜时，喷口不会在朝向变化中额外瞬间翻转。两个喷焰锚从喷口当前骨骼姿态计算，施力方向使用同一姿态的前轴。

本轮 Editor 构建通过。DX12 下 `BTB.Editor.ExplorationThrusters`、`BTB.Editor.SiegeSceneHangar`、`BTB.Sim.Vehicle`、`BTB.Sim.Fracture` 和 `BTB.Sim.VehicleTurretRig` 五项通过。探索测试验证关闭状态的入口按钮、F1 开关和页签切换；载具测试验证反向转向时喷口每步最多转动 5°、底座固定、未对准不出力。从模型下方取景的 `Saved/HoverNozzle.png` 可见喷口，两个工坊图标已重烘焙，独立验证读取 37 个图标和 81 个资产包。Standalone 飞行的实际键鼠和喷焰画面留作手动复核。
