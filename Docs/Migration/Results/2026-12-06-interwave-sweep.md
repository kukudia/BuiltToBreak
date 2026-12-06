# 战间残骸回收

排期 `34725ef3`；行为依据固定基线 `a07efb53` 的 `SiegeCleanupSweep`、`EnemyWreckRetirement`、`FragmentLifetime` 与 `WreckSalvage`。正式入口为主菜单 → 攻城 → Meridian Airworks：打完一波后退回整备期时，场地上的敌方残骸会被扫描带分批回收。

## 源行为

扫描带在整备期从场地一侧扫到另一侧：历时 4 s，每 0.25 s 扫描一次，每次最多回收 6 组。候选是同一场景内、无驾驶舱、非建筑、所有模块仍属敌方的残骸组；友军残骸、建筑和存活驾驶舱保留。每组要满足共享碎片最短展示期（`FragmentLifetime`，默认 10 s）且扫描带已到达才回收。回收按既有 `WreckSalvage` 转掉落一次后销毁；扫描期间其它残骸退场计时让位；带扫完且无待处理时收尾，HUD 显示波次、进度、已回收与保留组数。

## UE 实现

核心规则 `BTB::Salvage::FInterwaveSweep` 与场景接线：

- 规则：`Begin(completedWave, time, area)` 只接受更大的波次；扫描带按 `Progress = clamp(elapsed / max(0.5, sweepSeconds))` 从 `Area.Min.Y` 走到 `Area.Max.Y`（源的横向 Z 轴在 UE 对到 Y）。候选过滤、最短展示期、带前方跳过、每组预算、按 Y 升序回收、`PendingGroups` 与完成条件都按源。
- 世界层：攻方驾驶舱被击毁时，`ABTBSiegeStage` 在 `FinalizeDestroyedShip` 之后把该舰的碎片登记为候选（记录捕获时间），并把碎片寿命抬到 `SweepWreckHoldSeconds`（默认 120 s），避免返航较久时残骸先被自身寿命清掉——这是源「扫描期间暂停旧退场计时」在 UE 的等价做法。进入 `Returning` 或 `Intermission` 且波次增加时开启一次扫描，扫描期间每帧喂候选并把 `RetireIds` 对应碎片销毁；舞台结束时统一销毁仍持有的残骸。碎片展示期按「捕获时间 + 最短展示期」计算，和源的 `FragmentLifetime.Remaining` 同义。
- 掉落：UE 在击毁时已经由 `SpawnWreckLoot` 完成一次投放，回收阶段只销毁残骸，不再产生掉落，避免重复。
- 表现：`SweepMinimumFragmentLifetimeSeconds` 与共享碎片期一致（默认 10 s），可在调试或测试中调小；HUD 在扫描期显示 `SALVAGE SCAN · WAVE n · 进度` 与已回收／保留组数，结束后显示 `SALVAGE COMPLETE`；3D 层用调试线画扫描带，并常驻场地周界，玻璃青绿色，和源的线与文字配色接近。回收粒子未做。

## 验证

UE 5.9 CL 60738873 在用户 checkout 的 Win64 Development Editor 构建通过。

- `BTB.Salvage.InterwaveSweep` 1/1：纯规则，覆盖开启条件、带位置（t=0.5 s 带在 −500 cm，带后回收、带前保留）、5 组三次扫描 2/2/1、10 s 展示期与候选自带剩余期、友军／建筑／空组保护、带扫完且无待处理才完成、空场一次完成并释放 `OwnsRetirement`。
- `BTB.Editor.SiegeInterwaveSweep` 1/1：从正式 Meridian 入口部署 Finch、开启正式波次，用正式伤害路径击毁攻方（残骸真实生成），等到整备期后确认扫描开始、回收了敌方模块、不再有待处理并自行结束。测试把最短展示期调为 0.5 s 以缩短等待，未改生产默认。
- 既有 `BTB.Editor.SiegeIslandBoundary` 与 `BTB.Siege.DefenderTurretSearch` 本轮前已通过；本轮未重跑。

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' (Resolve-Path BuiltToBreak.uproject).Path -dx12 -unattended '-ExecCmds=Automation RunTests BTB.Editor.SiegeInterwaveSweep' '-TestExit=Automation Test Queue Empty' '-log=Chronology-SiegeInterwaveSweep.log'
```

## 未验与差异

- 全量套件里曾报 `The wave never cleared`：夹具未关闭天气，天气闸门会把 `Returning` 推迟到 60 s 观察窗口之外。现在测试在 `BeginWave` 前把 `WaveWeatherChance` 置 0，只测回收扫描本身。
- 扫描带与周界用调试线，HUD 用引擎小字体两行文本，均为灰盒；未截图对照源的线宽、颜色、字体位置，也未在打包版确认调试线可见性（Shipping 会剔除 `DrawDebugLine`）。
- 未验证扫描与修缮、返航、天气的并发及长时间战斗的残骸压力；残骸寿命抬高到 120 s 会让未被回收的残骸在场时间比原先长，未做画面对照。
- 友军残骸在 UE 未登记，因此不会被回收；与源一致，但未测友军被击毁的场景。
- 未做实际画面与手感对照，也未测打包版。
