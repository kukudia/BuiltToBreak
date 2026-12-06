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
- 加入 `BTB.Editor.CargoSpill` 与 20 舰求解断言后，全量套件再次 **91/91 通过**（同一条日志路径）。

## 残余不稳定

在 91 项的一次全量运行里，`WorldEntry` 曾在第 2 波整备段失败：部署、航母保护、备用舰交换、残骸金币与存档回读断言连续失败。下一次全量运行未复现，单独运行也未复现。该段失败与地形/残骸遮挡、航母在波次中损失或天气末段命中都有关，暂未锁定单一原因。

失败消息现在携带判定时的 `deployed`、`coins`、`preview`、`status`、`can0`、`can2`、`stored`、`expected` 与是否已写盘，下一次复现可直接定位是时相、余额、遮挡还是航母损失。

## 说明

原注释里的“等待 `GetLaunchedCount() > 0` 会让 45 s 预算耗尽”问题已避开：等待只阻塞点击分支，攻方压制仍在同一循环里按需执行；测试在守方到达集结点后立即接管，不再提前清波。
