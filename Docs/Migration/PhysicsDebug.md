# 探索、Siege 镜头和物理调试

在 UE Content Browser 打开 `/Game/BTB/Physics/DA_PhysicsDebug`。勾选 **Override Gravity** 后可改重力的 Z 分量（cm/s²，0 为失重）；**Linear / Angular Damping Scale** 按比例调整载具和脱落舰体的阻尼。勾选 **Override Solver Iterations** 后可指定这些刚体的 Chaos 位置与速度迭代次数。提高迭代会增加物理开销；这两个值不改变 60 Hz 的玩法仿真步长。地图重力对仍启用重力的刚体生效；停泊状态和提供独立飞行的机器人保留各自的重力开关及阻尼。

在 Details 保存参数，停止并重新开始 PIE。开局读取一份配置，本局后续生成的舰体和碎片使用同一份参数。两个 override 默认关闭，阻尼比例默认均为 1。用 `UnrealEditor-Cmd.exe BuiltToBreak.uproject -run=BTBBakePhysicsDebug -unattended -nullrhi` 可生成缺失资产；已有资产会原样保留。

以下函数图按源码推导：

```mermaid
flowchart LR
    G["UWorld::BeginPlay"] --> D["UBTBPhysicsDebugSubsystem::OnWorldBeginPlay"]
    D --> A["读取并复制 DA_PhysicsDebug"]
    A --> W["WorldSettings 地图重力 → Chaos / 飞控"]
    V["ABTBVehicle::InitializeFromDesign / ABTBFragment::InitializeFragment"] --> H["ConfigureHull → 阻尼与 Chaos 迭代"]
    A --> H

    U["UndeployDefender → 清预览模型 / 打开腾空机库"] --> K["RemoveDockedDefender"]
    K --> C["HUD Close → CancelHangarPreview → 原镜头"]
    T["Tab / 驾驶舱失效 / 返航"] --> R["ReleasePilot → 清飞行输入"]
    R --> S["StartFreeCameraAtCurrentView → 保存当前视角和 FOV"]
    F["观战焦点失效 → HoldViewIfFocusLost"] --> S
```

物理入口：[世界子系统](../../Source/BuiltToBreak/Private/Sim/Physics/BTBPhysicsDebugSubsystem.cpp) · [资产字段](../../Source/BuiltToBreak/Public/Sim/Physics/BTBPhysicsDebugProfile.h)；机库及驾驶镜头：[Siege Stage](../../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)；地形和建筑：[探索场景](Exploration.md)。

使用 `Tools/CI/verify.ps1 -Engine <Engine目录>` 运行 UE Editor 自动化；受影响的用例是 `BTB.Editor.WorldEntry`、`BTB.Editor.SiegeShipPicker`、`BTB.Editor.SiegeSceneHangar`、`BTB.Editor.SiegePilotDeathCamera` 和 `BTB.Sim.PhysicsDebugProfile`。探索独立运行另用 `Tools/Migration/run-p3-world.ps1 -Engine <Engine目录> -Render`。


2026-12-10：UE 5.9 CL 60738873 Development Editor 构建通过。离屏 DX12 全量 101 项通过（CI-8d7fed3d-c246-4b65-8974-31affdb2e0b9.log）；最终镜头朝向保护重新构建并复跑 4 项镜头/物理用例通过（Final-Camera-Physics.log）。探索独立 DX12 烟测确认 49 列、挖掘碰撞更新及卸载回访；未重打包或进行人工键鼠验收。
