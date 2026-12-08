# `WorldEntry` 攻城交互断言稳定化

`BTB.Editor.WorldEntry` 在 2026-12-05/06 的全量套件和单独运行中都失败两条断言：“Two allied clicks transfer flight and camera control”和“Recovery starts a fresh countdown before the income settles”。本轮定位到测试自身的时序假设，没有改动玩家可见行为。

## 原因

1. **双击友舰发生在出库完成之前。** `ABTBSiegeStage::RegisterHullClick` 只接受 `Bay.RouteLeg == 2`（已到达集结点）且仍存活的守方舰。测试在攻方一出现时立即双击，此时守方通常还在引导航线上（`RouteLeg < 2`），两次点击都被忽略。同一分支随后马上调用 `DestroyAttackers`，波次在守方变得可驾驶之前就被清空，点击与“击毁焦点后回到总览”都无法再发生。
2. **返航倒计时断言写死了 60 秒。** 关卡把 `ClockSettings.ReturnSeconds` 设为 `RecoveryTimeoutSeconds`（默认 120 秒），测试却要求 `Remaining < 59`，因此永远不成立。
3. **焦点回退标签依赖第 1 条。** `EnemyViewRestored` 只在双击接管后销毁焦点敌舰时才会被观测，随第 1 条一起失败。

## 改动

- 新增 `ABTBSiegeStage::IsDefenderPilotable` 与 `HasPilotableDefender`，把现有的 `Phase == Battle && !IsCockpitDestroyed && Bay.Defender == Ship && RouteLeg == 2` 判据收成一处；`RegisterHullClick` 改用该判据，行为不变。
- `BTBWorldEntryTest` 的点击分支以 `HasPilotableDefender()` 为门槛；攻方压制改为在点击序列完成后才执行（第 2 波不受影响），避免测试在等待出库时提前清波。
- 返航倒计时改为对照 `Clock.GetSettings().ReturnSeconds`：要求 `Observed == Returning`、`Remaining` 在配置上限以内且距上限不超过 10 秒，证明倒计时是新一轮而不是战斗剩余时间。

## 证据

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' (Resolve-Path BuiltToBreak.uproject).Path `
  -dx12 -unattended '-ExecCmds=Automation RunTests BTB.Editor.WorldEntry' `
  '-TestExit=Automation Test Queue Empty' '-log=WorldEntryAlone.log'
```

- 单独运行：`BTB.Editor.WorldEntry` **Success**（`Saved/Logs/WorldEntryAlone.log`）。
- 全量 `BTB` 套件：**90/90 通过**（`Saved/Logs/Chronology-FullSuite.log`），其中 `BTB.Editor.WorldEntry` 与之前顺序不稳定的 `BTB.Editor.SiegeInterwaveSweep` 均通过。此前记录的 `WorldEntry` 两条断言失败不再出现。
- 加入 `BTB.Editor.CargoSpill` 与 20 舰求解断言后，全量套件再次 **91/91 通过**（同一条日志路径）；在继续修复基地被攻方打穿与天气闸门窗口后，最近一次 91/91 仍然全绿，`WorldEntry` 与 `SiegeInterwaveSweep` 均通过。改 60 s 波次预算后的最终全量同样 **91/91**。

## 连续复跑（2026-12-07）

同一二进制连续两次全量 `BTB`（92 项）：

| 运行 | 结果 | 日志 |
|---|---|---|
| A | **92/92 通过** | `Saved/Logs/Chronology-FullSuite-A.log` |
| B | **92/92 通过** | `Saved/Logs/Chronology-FullSuite-B.log` |

两次都包含 `WorldEntry`、`SiegeInterwaveSweep`、`FleetAvoidancePass` 与 `CargoSpill`，未再出现此前的连锁失败或天气闸门窗口失败。

## 残余不稳定

2026-12-06 再次复现并定位：一次 91 项全量运行中，Wave 1 没有结算，失败消息显示 `status=Base core destroyed.`、余额 `5525`（只有一次部署，没有修缮或回收）、`GetMatch().GetWave()` 仍为 `1`。原因是双击门控让测试在守方出库期间保留攻方；若航母在出库航线上损失或出库耗时过长，攻方持续射击核心会把基地打进 `Defeat`，后续整备断言随之连锁失败。

修复：等待可驾驶守方期间把 `BaseWeaponDamage` 置 0，只让夹具的基地保持存活；修理、失败与结构伤害仍分别由 `ApplyBaseDamage`、注入伤害和地形编辑等显式入口覆盖，不依赖攻方 DPS。

2026-12-07 又一次全量运行失败在探索座舱爆炸的地形断言：从攻城返回探索后，出生列地形尚未流送完成，爆炸半径内的实体格采样为空。检查现在会先等出生点下方 750 cm 处成为实体体素（15 s 上限）再执行爆炸；修复后单独运行与全量套件均通过（全量 **92/92**）。

同轮另一次失败只剩“The test observed the weather gate with no attackers”：双击门控把击杀攻方推迟到守方出库之后，而夹具的龙卷风只持续 18 s；出库较慢时天气在击杀前结束，天气闸门窗口消失。现在波次 1 的龙卷风时长改为 30 s，返航仍能在波次预算内结算；该断言的失败消息会带出 `t/phase/banner`。

延长龙卷风后又暴露预算口径问题：latent command 的 `StartTime` 在命令构造时就开始计时，包含地图加载、菜单导航、部署与出库等待。原来的 45 s 对 30 s 天气加返航偏紧，现改为 60 s，仍由 120 s 的总超时兜底。

失败消息现在还携带判定时的 `deployed`、`coins`、`preview`、`status`、`can0`、`can2`、`stored`、`expected` 与是否已写盘。

## 说明

原注释里的“等待 `GetLaunchedCount() > 0` 会让 45 s 预算耗尽”问题已避开：等待只阻塞点击分支，攻方压制仍在同一循环里按需执行；测试在守方到达集结点后立即接管，不再提前清波。

## 2026-12-07 95 项复跑

同一二进制连续两次全量 `BTB` 均 **95/95**（`Saved/Logs/Chronology-FullSuite-A.log`、`Chronology-FullSuite-B.log`）。两次都包含新增的 `PauseMenu`、`StructureBudget`、`FragmentCleanup`，以及 `WorldEntry`、`SiegeInterwaveSweep`、`FleetAvoidancePass`、`CargoSpill`；没有出现顺序依赖或此前的地形流送/天气闸门失败。

2026-12-07 另观察到 `SiegeFleetRefit` 一次偶发失败：refit quote 期望 5、实际 6（`BTBSiegeFleetRefitTest`）。单独运行与紧接着的全量复跑均通过，疑与回收阶段额外部件损失或 fracture 后部件计数有关，待专项复现。
