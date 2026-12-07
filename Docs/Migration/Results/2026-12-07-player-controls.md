# 工坊、攻城交互与通用推进器

UE 5.9.0 CL 60738873，正式入口为主菜单的 Workshop 和 Meridian Siege。独立 Meridian 关卡使用同一套攻城按键策略。

Unity 基线 `a07efb538` 的普通和大型 UniversalThruster 预制件均设 `rotationSpeed: 5`；固定步乘以时间和 60，等效 300°/s，喷口方向点积达到 0.995 才输出推力。

下图为源码推导：[工坊控制器](../../../Source/BuiltToBreak/Private/Build/BTBBuildPlayerController.cpp)、[攻城输入](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeInput.h)、[HUD](../../../Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp)、[机库状态](../../../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)、[喷口步进](../../../Source/BuiltToBreak/Private/Sim/Presentation/BTBUniversalThrusterVisual.cpp)。

```mermaid
flowchart TD
    A["SceneViewport::OnMouseButtonDown"] --> B["InputKey → BeginNavigate / SetBTBSiegeMouseLook"]
    B --> C["隐藏光标并捕获相对移动"]
    C -.->|松键或清空按键| D["恢复光标"]
    E["NotifyHitBoxClick → PreviewHangarDesign"] --> F["机库镜头；空库仅显示列表"]
    F --> G["SetHangarDesign：选中后生成预览"]
    G --> H["ConfirmHangarPreview：检查泊位与余额"]
    F -.->|关闭| J["CancelHangarPreview：恢复视角"]
    G -.->|关闭| J
    K["玩家输入 / 舰队 AI / 机库导引"] --> L["StepPropulsion / StepHangarGuidance"]
    L --> M["StepUniversalNozzle：按模拟时间限速"]
    M --> N["对准且有电 → 实际施力；模型与喷焰读取物理姿态"]
```

手动验收：分别进入工坊和攻城，在空白场景按住右键移动鼠标，再松键单击界面；切出窗口确认光标恢复。单击青色 Deploy，确认空库且未扣费；单击列表中第一个适配构型，确认模型出现，再取消及重开。部署后单击琥珀色 Manage，确认实际舰体和管理操作仍然可用。

验证：Editor Win64 Development 构建通过。最终 DX12 `PlayerControls-Final-DX12.log` 通过 6/6（工坊、机库、载具、炮塔、探索光标和暂停）。此前 DX12 的 AI 飞行及舰队返航通过。全量 NullRHI（`CI-f2ce73c1-7ba1-4b6f-9971-c8b12e2bc230.log`）93/97，正式入口 WorldEntry 通过；失败项为 CargoSpill、SiegeSceneHangar、WorkshopEntry 和 WorkshopLoadOrbit。随后为 NullRHI 的右键用例补了控制器注入路径，未重跑全量。实际键鼠手感、颜色观感和新打包版未验收。
