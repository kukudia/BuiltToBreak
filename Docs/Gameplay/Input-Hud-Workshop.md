# 输入、击杀列表与工坊诊断

当前目标版本为 UE 5.9.0 正式版 CL 61469031。旧验收报告中的 CL 和性能结果保留为历史证据。

## 操作与可编辑入口

- 所有默认移动统一 Q 向上、E 向下。WASD 与方向键提供前后左右输入。
- 工坊必须按住右键才能移动镜头；松开右键停止。选中零件后的键盘编辑仍保留，Q/E 同样对应上下。
- 工坊 F3 和原 DEBUG GRID 复选框继续控制已有网格、占格、范围、连接点和预览显示。DEBUG OPTIONS / F2 打开独立诊断面板，包括电力覆盖、电力连接、连接状态、耐久和供电状态；不提供飞行路线。
- 工坊是未受损构型的设计预览。耐久按部件材质与尺寸计算；电力按全部负载请求工作计算，使用正式无线网络规则。编辑后重算一次，不生成运行时载具或改变构型。状态文字最多显示 512 个部件，距离限制 220 米。
- 探索与攻城右侧共用最近五条击杀信息，显示击杀者、目标名，五秒后淡出；攻城同时显示待结算奖励。保留原来的玩家击杀计数与中央提示。低分辨率会将列表下移以避开既有面板。
- 基地损坏或地面有坑时，回合间在 START NEXT WAVE 上方显示 REPAIR BASE / 金额；余额不足禁用。按钮复用 `ABTBSiegeStage::RepairBase`：核心存活、回合间、空间无阻挡才可维修，恢复缺失模块与连接并修复地面；仅地面受损时免费，重复点击不会扣款。行为对照 HY-Sandbox 的 `SiegeCombatHud.Update`、`SiegeGameplayStage.Repair`。
- 收集 Bot 停泊点改为容器局部上方 10 cm，与修理 Bot 一致，移除原来 200 cm 的悬空偏移。共享网格的 -10 cm 视觉偏移保持不变。

第一版 Enhanced Input 资产在 `/Game/BTB/Input/IMC_Default` 和同目录的 `IA_Forward`、`IA_Right`、`IA_Lift`、`IA_Hover`、`IA_Brake`。各场景共用这些动作；修改映射后重新开始游戏生效。相反方向相加后限制到 [-1,1]，Q/E 同按为零。`IA_Navigate`、`IA_Fire` 是预留动作；鼠标捕获、开火和菜单快捷键当前仍沿用既有按键事件，尚不提供完整重绑定界面。

生成入口：`UnrealEditor-Cmd.exe <project> -run=BTBBakeInput -unattended -nullrhi`。默认保留已有资产；显式 `-Replace` 才重建映射，因此不会在普通启动时覆盖手工修改。输入目录已加入 Cook 配置。

## 源码导航

```text
Source/BuiltToBreak/
├── Public/
│   ├── Gameplay/Input/BTBInputProfile.h
│   ├── Build/{BTBWorkshopPawn.h,BTBBuildStage.h}
│   └── UI/BTBCombatHudState.h
└── Private/
    ├── Gameplay/Input/
    │   ├── BTBInputProfile.cpp
    │   └── Editor/BTBBakeInputCommandlet.{h,cpp}
    ├── Build/
    │   ├── BTBWorkshopPawn.cpp
    │   ├── BTBBuildDiagnostics.cpp
    │   ├── BTBBuildPlayerController.cpp
    │   └── Editor/BTBWorkshopEntryTest.cpp
    ├── UI/BTBBuildWidget.cpp
    ├── Siege/UI/BTBSiegeHUD.cpp
    ├── World/BTBWorldOutposts.cpp
    └── Salvage/BTBSalvageSession.cpp
```

以下为源码推导图，不表示采样轨迹。

```mermaid
flowchart TD
    C["Controller::BeginPlay"] --> I["UBTBInputProfile::Install → IMC_Default"]
    I -.->|引擎输入处理| A["UEnhancedPlayerInput"]
    A --> R["UBTBInputProfile::ReadMovement"]
    R --> F["ReadBTBFlightInput → ABTBVehicle::ApplyInputFrame"]
    R --> W["ABTBBuildPlayerController::UpdateNavigation"]
    W -->|按住右键| M["UpdateCamera → AddActorWorldOffset"]
    R --> S["ReadBTBSiegeActions → MoveFreeSpectator"]
    U["UBTBBuildWidget::HandleCommandEntryClicked"] --> D["ABTBBuildStage::SetDiagnosticEnabled"]
    D -.->|Tick，编辑后缓存失效| B["RebuildDiagnostics → FBlockGraph::Build / FPowerNetwork::Rebuild"]
    B --> V["DrawDiagnostics"]
    H["ABTBSiegeHUD::NotifyHitBoxClick SiegeRepairBase"] --> P["ABTBSiegeStage::RepairBase"]
    P -->|验证通过| T["TrySpend → RestoreModules / RepairGround"]
    P -->|拒绝| N["CommandStatus：原因，保留余额与损伤"]
    E["ABTBWorldStage::ApplyPlayerWeaponHit"] --> K["CombatNotices"]
    G["ABTBSiegeStage::PublishCombatNotice"] --> K
    K --> L["ABTBSiegeHUD::DrawNameplates → DrawCombatFeed"]
```

[输入入口](../../Source/BuiltToBreak/Private/Gameplay/Input/BTBInputProfile.cpp) · [工坊诊断](../../Source/BuiltToBreak/Private/Build/BTBBuildDiagnostics.cpp) · [共用 HUD](../../Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp) · [基地维修](../../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)

## 验证

输入资产通过正式版 Editor commandlet 创建并保存，0 错误、0 警告。C++/UHT 已构建通过。新增 WorkshopEntry 按键回归覆盖真实 PIE 输入、Q/E 抵消、右键释放及方向键门控；WorldEntry 增加击杀去重和 HUD 修理按钮回归，SiegeSceneHangar 独立覆盖 HUD 修理扣费与重复点击。具体通过项与综合测试剩余失败见 [本次验收记录](Input-Hud-Workshop-Validation.md)。
