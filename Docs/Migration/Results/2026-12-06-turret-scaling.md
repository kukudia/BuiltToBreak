# 炮塔与开火性能

Unity HY-Sandbox 的 `Docs/Validation/2026-11-05-profiler-performance.md` 记录了 `Turret.FixedUpdate` 平均每录制帧 22.865 ms。这个采样包含索敌、开火和同步伤害引起的连接视觉重建，不能把全部时间归到索敌。

正式攻城的 `ABTBSiegeStage::UpdateDefenderAI` 原先每舰每 0.2 秒让全部炮塔同帧遍历敌舰。现在每门炮塔保留 0.2 秒重搜间隔，全场每帧最多授予 16 个完整扫描名额，用轮转让剩余炮塔在后续帧得到机会。已锁定目标仍在当前帧检查射程与遮挡；瞄准和发射按原炮塔顺序处理，以保留同帧伤害对后续炮塔视线的影响。对默认最多 4 艘敌舰，原同步扫描帧至多有 `4T` 条索敌射线；现在至多有 `T + 3 × min(T,16)`，其中 `T` 是当帧处于交战航段的炮塔数。这里不含激光命中和实弹碰撞，也不是帧时数据。

共享发射跳过冷却中的炮口列表构建，两炮口使用内联存储，弹丸发射时缓存恒定速度和方向，仍按原次序扫掠碰撞。探索没有可攻击表面时清除开火供电请求并跳过炮口取样。守卫的单目标视线检查、连续弹丸扫掠、炮塔骨骼更新和命中引发的损伤与断裂仍会随负载增长。

## 验证方式

```powershell
$project = (Resolve-Path BuiltToBreak.uproject).Path
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' $project `
    '-ExecCmds=Automation RunTests BTB.Siege.DefenderTurretSearch+BTB.Sim.TurretFire+BTB.Sim.VehicleTurretRig+BTB.Sim.ProjectileLeadIntegration+BTB.Editor.ExplorationTerrainFire' `
    '-TestExit=Automation Test Queue Empty' -d3d12 -RenderOffscreen -unattended -nosound `
    "-abslog=$PWD/Saved/Logs/TurretScaling-Final-Automation.log"
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render
```

UE 5.9 Win64 Development Editor 构建和上述五项 DX12 自动化通过。索敌测试验证 160 门炮塔同时持续请求扫描时，每帧恰好授予 16 次，10 帧覆盖全部炮塔；也覆盖名册缩小时的轮转。

同一 checkout 的 DX12 实战烟测使用两艘 Finch 对两艘 Manta。基线 `37250e9` 有 44 次命中，轮转版有 43 次命中；两次均记录 1 次驾驶舱爆炸，并在战斗阶段于 90 秒超时，未完成返航结算。基线可复现此超时，实战结算仍未通过。见[基线报告](2026-12-06-turret-scaling/baseline-live-combat.json)和[轮转版报告](2026-12-06-turret-scaling/bounded-live-combat.json)。

## 正式玩法帧时仍待测

P2/P3 的 80/160 炮塔数据来自独立的 `BTBFleetEngagementGameMode` 夹具，并未执行正式攻城和探索的炮塔入口。建议在同一地图、敌舰配置、画质和固定视角下，按 40/80/160 门布置正式守军，分别采集平稳交火及集中命中/断裂的 P95、P99 和最大 Game Thread 帧时。采集时加 `-trace=cpu,frame,bookmark -tracefile=<路径>`；在 Unreal Insights 中检查 `BTB_SiegeDefenderTurrets`、`BTB_SiegeTurretSearch`、`BTB_OutpostGuardTurrets`、`BTB_ExplorationPlayerTurrets`、`BTB_TurretVolley`、`BTB_TurretShells` 和车辆断裂事件。记录活跃炮塔、在途弹丸和同帧破坏数量，才能区分索敌、弹丸碰撞与伤害副作用。
