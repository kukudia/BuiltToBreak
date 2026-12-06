# 货舱摧毁掉落（C01-8）

`C01-8 爆炸释放货物与残骸` 的货舱部分已通过生产路径验证。Unity 在 `DestroyManager.cs` 的耐久归零流程里先调用 `WreckSalvage.ReleaseContents`，把该块的货舱内容原样掉出；UE 的对应实现是 `UBTBSalvageSession::BindCarrier` 订阅 `ABTBVehicle::OnPartDestroyed`，在 `FractureDestroyedParts` 广播时调用 `ReleaseCarrierHold`，按 `FCargoHold::ReleaseContents` 生成 `ABTBLootDrop`。

## 自动化

新增 `BTB.Editor.CargoSpill`（`Source/BuiltToBreak/Private/Salvage/Tests/CargoSpillTest.cpp`）：

- 读取 `SalvageFinch.design.json`，把金币仓内容设为 7 枚金币，用生产 `InitializeFromDesign` 装配。
- 新建 `UBTBSalvageSession` 并 `BindCarrier`，确认 `CountRetainedCargo(Coins) == 7`。
- 对金币仓施加致死武器伤害并执行 `FractureDestroyedParts`，断言只生成一个掉落、数量为 7、释放后货舱计数归零。
- 再次执行断裂（无新毁伤）不产生第二个掉落。

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' (Resolve-Path BuiltToBreak.uproject).Path `
  -dx12 -unattended '-ExecCmds=Automation RunTests BTB.Editor.CargoSpill' `
  '-TestExit=Automation Test Queue Empty' '-log=CargoSpill.log'
```

结果：**Success**（`Saved/Logs/CargoSpill.log`）。武器致死与爆炸共用同一条 `Damage → FractureDestroyedParts → OnPartDestroyed` 路径，因此该夹具同时覆盖爆炸毁货舱。

## 残骸寿命

`ABTBVehicle::FragmentLifeSeconds` 已从 30 s 改为 10 s，与 Unity `SalvageSettings.minimumFragmentLifetime` / `cleanupDelay` 一致。`ABTBFragment::LifeSpanExpired` 先广播 `OnFragmentExpired`，回收会话在销毁前完成概率转换，因此不存在“先销毁后丢失掉落”的顺序问题。

相关回归：`BTB.Editor.CargoSpill`、`BTB.Editor.WorldEntry`、`BTB.Editor.SiegeInterwaveSweep` 与四个 `BTB.Salvage` 测试均通过（`Saved/Logs/FragmentLifetime.log`）。

## 尚未对齐

- Unity 每 1 s 检查一次、对玩家 200 m 外的无驾驶舱组在远离 10 s 后回收，并在回收前复查距离。UE 当前让所有碎片在 10 s 统一过期，远处残骸不会滞留，但该距离规则没有单独实现。
- Unity 用 `maxUselessControlUnitGroups = 32` 限制无用组数量；UE 没有对应的组数量上限。
- 双端残骸清理时序的录像对照仍待做。
