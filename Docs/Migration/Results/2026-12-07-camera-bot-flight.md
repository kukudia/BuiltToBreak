# Siege 镜头和 Bot 飞行

F1/F2 面板允许按住右键取景，松开恢复光标。Siege 人工接管和探索共用舰船环绕及鼠标灵敏度。Ship Actions 的部署与换购完成后继续显示机库，Close 恢复之前的视角。

维修和采集 Bot 共用 Chaos 飞行组件。刚体在起飞时继承宿主停靠点速度，再用转向扭矩、受限推力和阻尼飞行。接近时以停靠点为参考减速，距离、相对速度及姿态均达标后贴合船体。飞行碰撞限于静态场景，避免小型 Bot 推挤舰船或掉落物。网格沿用 Unity 原版无人机，来源和本地烘焙见 [PartArt](../PartArt.md)。

```mermaid
flowchart LR
    M["BTBRepairBot / BTBCollectionBot::Tick"] --> L["BTBBotFlightBody::Launch → Chaos"]
    M --> S["FlyTo / ApproachDock → Steer"]
    S --> F["AddForce / AddTorqueInRadians"]
    S --> D["距离、相对速度与朝向达标 → HoldAtDock"]
```

[BTBRepairBot](../../../Source/BuiltToBreak/Private/Bots/BTBRepairBot.cpp) · [BTBCollectionBot](../../../Source/BuiltToBreak/Private/Bots/BTBCollectionBot.cpp) · [BTBBotFlightBody](../../../Source/BuiltToBreak/Private/Bots/BTBBotFlightBody.cpp)

UE 5.9 Editor Win64 Development 构建通过。DX12 PIE 的 SiegeShipPicker、ExplorationPointer、RepairSortie 和 MeridianRepairSortie 通过，Bot 规则的 CollectionMission 和 Navigation 通过。机器上有原版无人机网格。真实键鼠操作与近景飞行手感仍需人工观察。

完整 `BTB.Editor.WorldEntry` 运行到了两波结算。接管后的鼠标横移、上移和 Tab 交还断言通过，探索采集记录了 1 次交付及 1 件特殊部件入库。该用例整体仍失败，实配敌舰表为 14 艘而夹具预期 3 艘，建筑夹具未找到固定场址，沿途金币为 19 而预期为 42，后续入场及结算的金币断言也失败。原始日志为 `Saved/Logs/CameraBotFinal.log`。
