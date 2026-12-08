# 自主舰局部路径回退

排期 `8305d23c`；行为依据 `a07efb53` 的 `EnemyController`、`VesselNavigation` 与 `NavigationLocalPath`，以及 EnemyAvoidanceLab 的 6 m 网格、96 m 搜索半径、1,024 节点和 2 s 重试。正式入口为主菜单 → Exploration 的据点守军与 Siege → Meridian 的波次攻击舰。接敌方向受阻时先尝试净空足够的垂直绕行，否则搜索三维航点。失败时制动并限频重试，期间保持武器目标逻辑。

在用户 checkout 的 UE 5.9 CL 60738873 上，Win64 Development Editor 构建成功；DX12 只运行 `BTB.Editor.AutonomousFlight`，1/1 通过（`Saved/Logs/Chronology-AutonomousFlight.log`）。用例直接打开正式探索地图，从独立 Finch 和仅存在于 PIE 的带顶棚 U 形夹具起步。实船通过侧面之后超过后墙位置，碰撞事件数未增加。夹具调用与正式 AI 相同的航线及飞控入口，未单独驱动自然生成的守军或攻城波次，也未验证移动障碍、实际画面或规模性能。

复跑：在 Unreal Editor 的 Session Frontend → Automation 中搜索并运行 `BTB.Editor.AutonomousFlight`；命令行可用 `UnrealEditor-Cmd.exe BuiltToBreak.uproject -dx12 -unattended -ExecCmds="Automation RunTests BTB.Editor.AutonomousFlight" -TestExit="Automation Test Queue Empty"`。 [源码流程](../../../DEVELOPMENT-UE.md#自主舰局部航线)。
