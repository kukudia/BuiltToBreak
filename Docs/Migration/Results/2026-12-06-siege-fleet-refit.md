# Meridian 舰队战间修缮

固定 Unity 基线 `a07efb53` 从 `SiegeGameplayStage` 进入。返航完成后自动修缮舰队，基地通过独立手动指令维修。舰队以玩家驾驶的泊位为起点依次修理。修缮报价包括耐久差和缺件价值，仍存在的同源碎片可回收。

UE 在 Meridian 的返航结算后执行自动修缮。若余款不足或泊位被挡，战间 HUD 中对应舰位保留报价和重试入口。舰体、部件 ID 和存活货舱对象原位保留，重建货舱以空舱恢复。

```mermaid
flowchart LR
    A["BTBSiegeStage::Tick · Returning"] --> B["FSiegeMatch::CompleteReturn"]
    B --> C["SaveReturnCargoNow"]
    C --> D["RepairFleetBetweenWaves"]
    M["BTBSiegeHUD::NotifyHitBoxClick"] --> E["RepairDefender"]
    D --> E
    E --> F["ABTBVehicle::RefitAtDock · 净空、重建、耐久"]
    F --> G["TrySpend · RestoreRefittedHolds"]
```

相关入口见 [攻城阶段](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)、[舰队修缮](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeFleetRefit.cpp) 和 [舰体](../../../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)。

Win64 Development Editor 构建和 `BTB.Editor.SiegeFleetRefit` DX12 PIE 通过。测试通过正式菜单进入 Meridian，部署隔离的 SalvageFinch 构型，确认泊位堵塞拒绝、清障后扣 1 币、返航结算后补回金币舱并扣 5 币、原舰存活及归队写盘成功。日志 `Saved/Logs/SiegeFleetRefit-DX12-2.log`。手动 HUD 点击、多个受损舰的余额分配、非空存活货舱和同源活碎片回收的运行时对照仍待验证。
