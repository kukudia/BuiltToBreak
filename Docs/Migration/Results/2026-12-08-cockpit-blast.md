# 驾驶舱爆炸影响验收（2026-12-08）

在用户使用的 BuiltToBreak checkout（基线 `6961916` 加本次测试）构建 UE 5.9 Preview 2 Development Editor，使用离屏 DX12、独立 `-UserDir`。探索和 Meridian 走正式菜单与 PIE；测试以致命武器命中触发真实驾驶舱爆炸，并执行生产断裂流程。无玩法代码改动。

| 目标 | 观察结果 |
| --- | --- |
| 邻舰 | Finch 位于爆点约 5 m 处，速度变化 765.1 cm/s；同帧检查的 95 个部件均未扣耐久。碰撞伤害在 1 s 保护期内被抑制，期满后恢复。 |
| 探索建筑 | 流送建筑货舱耐久 100 → 97；半径外的下层模块保持 133。地面在这次探针的半径之外，排除失撑导致的变化。此结果与 D-39 的目标行为不符。 |
| Meridian 基地 | 在实际基地岛屿的地坪上放置使用生产连接器和支撑逻辑的两模块测试柱。爆炸同帧两模块各保持 400 耐久；地面射线量到 400 cm 坑深。刷新支撑后两模块一起成为一个 Chaos 刚体。未逐块检查正式基地和机库。 |
| 探索体素 | 10 m 半径内原有 100 个实心格，爆炸后 41 个变为空气。 |

复跑：使用 `UnrealEditor-Cmd.exe BuiltToBreak.uproject -UserDir=<新的独立目录> -d3d12 -RenderOffscreen -unattended -nosplash -nosound -ExecCmds="Automation RunTests BTB.Sim.Fracture+BTB.Editor.WorldEntry+BTB.World.VoxelBlast" -TestExit="Automation Test Queue Empty" -abslog=<绝对日志路径>`。队列执行 3 项；Fracture、VoxelBlast 通过，WorldEntry 的爆炸断言均未报错，但整体在波次结算、换舰和货物检查失败。未改测试前运行同一组，WorldEntry 也在换舰和货物检查失败。原始日志目录为本机临时目录下的 `BTB-Blast-Probe-d19e52e47c304d4ebb5d9837a3a84cf1` 和 `BTB-Blast-5ded52caf5dd4afcab3a9f863ba9a52a`。
