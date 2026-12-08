# Meridian 受供电返航

源提交 `58d539b5`，行为取自固定基线 `a07efb53` 的 `SiegeReturnFlight` 与正式 `SiegeGameplay.unity` 实配：最高 12 m/s、加速上限 12 m/s²、姿态速度上限 60°/s、5 s 失能宽限和 120 s 超时。前门对准需要 5 cm 以内、15 cm/s 以下、0.5° 以内；最终泊位为 15 cm、30 cm/s 和 0.5°。

从主菜单进入 **Meridian Airworks**，选择能供电、推进和悬浮的构型，部署并开波。清场后观察舰艇通过入口对准点，减速后进入原泊位；停泊后才发放奖励、保存货舱并自动修缮。持续缺电的舰艇应退出编成，不能被当作已停泊修缮。

```mermaid
flowchart LR
    A["ABTBSiegeStage::Tick · Battle / Returning"] --> B["UpdateHangarRoutes → AdvanceHangarFlight"]
    B --> C["ABTBVehicle::SetHangarGuidance"]
    C --> D["UBTBSimulationSubsystem::RefreshHoverRequests · 实际电网"]
    D --> E["ABTBVehicle::StepHangarGuidance · Chaos 推力和姿态"]
    E -->|下一帧读取位置与速度| B
    B -->|停稳或判定无法返航| F["FSiegeMatch::CompleteReturn → 货舱与修缮"]
```

入口和职责：[攻城阶段](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)、[机库返航](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeRecovery.cpp)、[车辆导引](../../../Source/BuiltToBreak/Private/Sim/BTBVehicleHangarGuidance.cpp)。

Win64 Development Editor 增量构建和 `BTB.Editor.SiegeFleetRefit` DX12 PIE 通过（`Saved/Logs/SiegePoweredRecovery-DX12-2.log`）。SalvageFinch 带电、在 Chaos 模拟中返航，约 14 秒后入原泊位。返航新增 15 次接触，报价由 5 币变成 7 币；按泊位实际报价扣费一次，恢复原船货舱并写入隔离构型。第一次运行按返航前报价断言失败，保留在 `Saved/Logs/SiegePoweredRecovery-DX12.log`。接触位置和进场平顺性、屋顶入口、受阻与失电，以及旧的运动学出库路径仍待收尾。

随后将出库改为同一供电导引，屋顶出口沿竖直方向离库；偏离入口轴的返航先上升到净空高度，再平移并进库。增量构建及新增出库断言通过（`Saved/Logs/SiegePoweredLaunch-DX12.log`）：前门舰带电离开泊位超过 1 m，随后夹具清场触发返航，最终停泊和结算成功。该轮没有命中完全出库后的普通飞控交接，也未实测屋顶泊位；进出库接触仍需定位。
