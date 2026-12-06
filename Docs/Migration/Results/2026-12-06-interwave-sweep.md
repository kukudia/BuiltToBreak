# 战间残骸回收（规则核心）

排期 `34725ef3`；行为依据固定基线 `a07efb53` 的 `SiegeCleanupSweep`、`EnemyWreckRetirement`、`FragmentLifetime` 与 `WreckSalvage`。正式入口仍是主菜单 → 攻城，波次之间整备期；本轮只落地可自动化的核心规则，入口与表现未接。

## 源行为

`SiegeCleanupSweep` 在整备期把扫描带从场地最小 Z 扫到最大 Z：历时 4 s，每 0.25 s 扫描一次，每次最多回收 6 组。候选是同一场景内、无驾驶舱、非建筑、所有模块仍属敌方的残骸组；友军残骸、建筑和存活驾驶舱一律保留。每组在碎片最短展示期（`FragmentLifetime`，默认 10 s）内不回收，且扫描带未到达时也不回收带前方目标。回收时按既有 `WreckSalvage` 转掉落一次，随后销毁该组。扫描在进行中时，其它残骸退场计时让位（`OwnsRetirement`）；带扫完且无待处理组时收尾，HUD 显示波次、进度、已回收与保留组数。

## 本轮落地

`BTB::Salvage::FInterwaveSweep` 只保留规则，世界层负责提供候选、执行销毁和表现：

- `Begin(completedWave, time, area)`：只有更大的波次号能开启新一轮，重复或更旧的波次忽略（同源 `if (completedWave <= wave) return`）。
- 扫描带按 `Progress = clamp(elapsed / max(0.5, sweepSeconds))` 从 `Area.Min.Y` 走到 `Area.Max.Y`；源的横向 Z 轴在 UE 对到 Y。扫描间隔与每组预算独立可配。
- 候选过滤：非敌、受保护、模块数为 0 的组不进入待处理集合。
- 每组第一次被看到时开始计时；`MinimumFragmentLifetimeSeconds`（默认 10 s，与共享碎片期一致）和候选自带的剩余展示期都必须为零才可回收。
- 带前方（`y > bandY` 且进度未满）的组跳过；带扫完后不再限制位置。
- 每次扫描最多回收 `GroupsPerScan` 组，回收顺序按 Y 升序，保证结果确定；`PendingGroups` 等于本次可处理组数减本次回收数。
- 只在进度已满且待处理为 0 时结束；`OwnsRetirement()` 在活动期间为真，供世界层暂停其它退场计时。

## 验证

UE 5.9 CL 60738873 在用户 checkout 的 Win64 Development Editor 构建通过。`BTB.Salvage.InterwaveSweep` 1/1 通过（无渲染、纯规则自动化）：

- 开启条件：同波次与旧波次都不重开，新波次重置完成状态。
- 扫描带：t=0.5 s 时带位置 −500 cm，带后 −900 cm 的组回收、带前 +900 cm 的组保留。
- 预算：5 组、每组 2 组预算，连续三次扫描依次 2/2/1，待处理数 3→1→0。
- 最短展示期：1 s 设置在 0.5 s 与 1.0 s 时不回收，1.6 s 后回收；候选自带剩余展示期内跳过，清零后回收。
- 保护：友军、建筑与空组既不回收也不计入待处理。
- 收尾：带未扫完且有待处理时不完成；扫完后回收最后一组并置为完成；空场一次扫完即完成并释放 `OwnsRetirement`。

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' (Resolve-Path BuiltToBreak.uproject).Path -unattended '-ExecCmds=Automation RunTests BTB.Salvage.InterwaveSweep' '-TestExit=Automation Test Queue Empty' '-log=Chronology-InterwaveSweep.log'
```

## 未接与待确认

- 未接正式入口：`ABTBSiegeStage` 还没有在整备期枚举残骸组、构造候选、把 `RetireIds` 转成销毁与掉落，也没有让既有碎片计时在扫描期间让位。因此本条仍算部分完成，不能从主菜单验收。
- 未做表现：扫描带、场地周界、HUD 三行文案与回收粒子都未移植；UE 需要先定用 DrawDebug／UMG 还是 Niagara 复刻。
- 需要确认的源细节：`OwnsRetirement` 对旧退场计时的压制范围；`WreckSalvage.ConvertGroup` 在 UE 是否已由击毁时的 `SpawnWreckLoot` 等价完成（若已等价，回收阶段只需销毁，不再生成掉落，避免重复）；HUD 文案的换行与颜色（源为青色 16 px）。
- 未测：真实波次节奏下扫描与修缮、返航、天气的并发；长时间战斗的残骸数量与预算压力。
