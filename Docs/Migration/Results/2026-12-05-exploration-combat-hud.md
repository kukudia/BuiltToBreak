# 探索战斗 HUD（U01）

对应 Unity `0a4707c7`、`3f144c31`，以固定基线 `a07efb53` 中的 `Assets/Art/CombatHud/Theme.asset` 和 `StatusIcon.cs` 为依据。探索与攻城共用名牌和击杀提示的显示。名牌最多 24 个，范围 220 米，每 0.1 秒刷新耐久，每 0.15 秒检查遮挡，淡入 0.18 秒，淡出 0.3 秒。探索按 F2 显示当前载具的受损、断连和供电图标，遮挡时按每秒 7 的速率改变透明度。

玩家武器命中使敌方驾驶舱从存活转为摧毁时计一次击杀，提示使用敌舰构型名。碰撞损毁和重复命中不会增加玩家计数。活跃据点守卫和已恢复模拟的远处巡逻提供名牌，停泊模型和抽象舰队不进入名牌列表。

从正式主菜单启动探索，接近部署中的据点守卫，确认舰体和驾驶舱耐久分别变化。让地形遮住目标后再露出，核对两次淡出和淡入。受损后按 F2，检查状态图标遮挡变化。击杀后观察名牌退出与计数，并切换攻城或返回菜单检查提示清理。

```mermaid
flowchart LR
    A["ABTBWorldPlayerController::PlayerTick"] --> B["ABTBWorldStage::FireExplorationTurrets"]
    B --> C["ApplyPlayerWeaponHit"]
    C --> D["FBTBPlayerKillNotices::Publish"]
    E["ABTBSiegeHUD::DrawHUD"] --> F["DrawNameplates"]
    F --> G["ABTBWorldStage::GatherNameplateTargets"]
    F --> H["ABTBSiegeStage::GatherNameplateTargets"]
    E --> I["DrawPlayerKillNotice"]
    I --> D
    E --> J["DrawDiagnosticPartStatus"]
```

源码入口见 [探索武器与守卫](../../../Source/BuiltToBreak/Private/World/BTBWorldOutposts.cpp)、[共用 HUD 绘制](../../../Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp)和[状态图标](../../../Source/BuiltToBreak/Private/Siege/UI/BTBSiegeDiagnostics.cpp)。

UE 5.9 Editor 编译和 DX12 离屏 PIE 通过。 `BTB.Editor.WorldEntry` 通过正式菜单进入探索，验证活跃守卫进入名牌数据源、受击摧毁驾驶舱后移除、重复命中只计一次击杀，以及探索和攻城往返。测试向生产命中入口注入伤害。 `BTB.UI.CombatHudState` 覆盖提示计数、出队顺序、溢出合并与显示时长。实机鼠标瞄准、F2 按键及遮挡淡出画面待人工对照。

```powershell
$project = (Resolve-Path BuiltToBreak.uproject).Path
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' $project `
    '-ExecCmds=Automation RunTests BTB.Editor.WorldEntry+BTB.UI.CombatHudState' `
    '-TestExit=Automation Test Queue Empty' -d3d12 -RenderOffscreen -unattended -nosound `
    "-abslog=$PWD/Saved/Logs/ExplorationCombatHud-DX12.log"
```
