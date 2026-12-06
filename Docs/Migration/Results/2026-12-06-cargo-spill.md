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

## 尚未对齐

- 碎片/残骸寿命：UE `ABTBVehicle::FragmentLifeSeconds` 固定 30 s；Unity `SalvageSettings.minimumFragmentLifetime` 与 `cleanupDelay` 均为 10 s，且预算压力下可以更久。
- Unity 在单位清理时才对残骸做 `WreckSalvage.ConvertGroup`（概率掉落），UE 对已毁部件即时转换、对脱离碎片在过期时转换；时序与距离清理规则尚未逐项对照。
