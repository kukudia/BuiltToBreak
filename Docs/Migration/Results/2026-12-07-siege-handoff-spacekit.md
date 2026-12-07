# Siege 操控交接、取消部署和 SpaceKit 朝向

清波进入 Returning 时，以已接管舰为优先修缮对象，移交飞行输入并恢复观战和 HUD。F1/F2 面板只处理自身按钮。打开 Ship Actions 时，当前泊位的维修与取消部署点击区域由该卡片注册。

```mermaid
flowchart LR
    A["ABTBSiegeStage::Tick 进入 Returning"] --> B["ReleasePilot → FlushPressedKeys → CancelLook"]
    A --> C["ABTBSiegeHUD::CloseTools"]
    D["ABTBSiegeHUD::DrawShipActionsCard"] --> E["NotifyHitBoxClick → UndeployDefender"]
    E --> F["GetUndeployRefund → TryExchange → RemoveDockedDefender"]
```

SpaceKit 共享模型朝向由 [PartArt](../../../Source/BuiltToBreak/Private/Build/PartArt.cpp) 应用。现有网格保留材质、LOD、骨骼和供应商坐标。装配前先矫正朝向并按旋转后的边界适配网格。固定底座应用同一坐标变换，转动骨骼及喷口锚按游戏坐标换算。[图标烘焙入口](../PartArt.md)

UE 5.9 Editor 构建通过。DX12 的 SiegeShipPicker 验证在工具面板打开时进入 Manage、找到卡片上的 Undeploy 区域并派发 HUD 点击，舰船移出泊位并退回 475 币。Vehicle 和 VehicleTurretRig 通过。DX12 图标烘焙命令处理了 17 个匹配部件，完整目录为 37 张图标。

WorldEntry 中，模拟在人工接管且仍按住右键时清波，恢复光标、点击与关闭工具面板的断言通过。该用例仍有场址、敌舰名单和金币断言失败。SiegeSceneHangar 仍有场景标记与机库恢复断言失败。真实硬件鼠标和非对称部件近景未人工验收。原始日志在 `Saved/Logs/SiegeWaveArt.log`、`Saved/Logs/SiegeUndeployVerified.log` 与 `Saved/Logs/SpaceKitBake.log`。
