
# BuiltToBreak UE 开发说明

## 试玩版 V4

[主菜单](Source/BuiltToBreak/Private/UI/BTBMainMenuWidget.cpp) 切换模式时复用一个[预览场景](Source/BuiltToBreak/Private/UI/BTBMenuDesignPreview.cpp)。探索选择载具，攻城选择基地并保留上次载具。工坊预览不运镜。[设置](Source/BuiltToBreak/Private/UI/Settings/BTBSettingsWidget.cpp) 可从暂停页进入，画质在显示分类。验证 BilingualMenu、PauseMenu、WorkshopEntry、SettingsTransaction 时使用隔离目录。

[回收](Source/BuiltToBreak/Private/Salvage/BTBSalvageSession.cpp) 按容器生命周期释放预约。残骸转换只合并 6.5 米内同类、同资源且可用的掉落；货舱溢出仍独立处理。CoinHold 按 5×5×4 显示库存，CargoHold 按 2×2×2 展示实物。固定设施回收沿用牵引服务。六座建筑各 7–8 个 Turret、7 个维修舱和 7 个回收舱；三座基地各为 32、28、28。DemoServices 验证九份示例全部负载同时申请供电。

[推力控制](Source/BTBRuntime/Private/Flight/PropulsionControl.cpp) 在玩家持续给出方向时请求满推力，保留变化率、供电、对齐、制动与 AI 速度控制。DemoFleet 同时前进和上升 6.5 秒检查每台推进器实际输出。探索允许转动镜头时开火，Alt 操作界面后需释放左键。V4 构建在 `DA_GameVFX` 关闭 `bShowMuzzleEffects`（枪口爆闪）与 `bShowHitEffects`（接触光斑和火花），光束、实弹尾迹、维修束与爆炸保持显示；两者在代码中都已改为跟随真实炮口/命中表面，测试可临时打开开关验证。

```mermaid
flowchart LR
    SelectSiege --> DesignPreview
    DesignPreview --> Assemble
    NativeTick --> SetViewLocation
    ConvertModule --> TryStack
    TryStack -->|没有匹配| SpawnDrop
    UpdateCollection --> UpdateCargoVisuals
    ApplyInputFrame --> SetReferenceVelocityCmPerSec
    Evaluate --> ScaleThrustByPower --> StepThrustRateLimit
```

## 试玩版 V3

[故障复盘与验收步骤](Docs/DemoV3-Foundation.md) 记录随包载具、建筑模型和语言表的验证范围。中文界面保留 Design。

[探索流送](Source/BuiltToBreak/Private/World/BTBWorldBuildings.cpp) 和 [基地部署](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp) 在 [结构 Actor](Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp) 汇合，模型和尺寸由 [PartArt](Source/BuiltToBreak/Private/Build/PartArt.cpp) 解析。

```mermaid
flowchart LR
    Building --> AddDesignModule
    Base --> AddDesignModule
    AddDesignModule --> LoadMesh
    AddDesignModule --> AddModule
    LoadMesh --> AuthoredMeshes
    AddModule --> OrderedModules
    AuthoredMeshes --> VisualPose
    OrderedModules --> VisualPose
    VisualPose --> FitMesh
    BuildModuleVisualBatches --> VisualPose
    SetModulePresent --> VisualPose
    SpawnDebris --> VisualPose
```

[DemoFleet](Source/BuiltToBreak/Private/Sim/Tests/DemoFleetTest.cpp) 用真实样本分别验证 [电网](Source/BTBRuntime/Private/Power/PowerNetwork.cpp) 与 [飞行](Source/BTBRuntime/Private/Sim/BTBSimulationSubsystem.cpp)。[语言子系统](Source/BTBRuntime/Private/UI/BTBLanguage.cpp) 持有 [DT_Localization](Content/BTB/Data/UI/DT_Localization.uasset)，按[双语行结构](Source/BTBRuntime/Public/UI/BTBLocalizationSubsystem.h) 查表，[设置](Source/BuiltToBreak/Private/UI/Settings/BTBSettingsWidget.cpp) 保存语言代码。

```mermaid
flowchart LR
    InitializeVehicle --> GetPowerNodes --> Rebuild --> GetState
    SetLiftHeld --> SubmitSimulationInput --> ScaleThrustByPower --> StepThrustRateLimit
    NativeName --> FindRow
    SavePreferences --> ApplyLanguage --> SetLanguage --> NormalizeLanguage --> Languages
    Label --> FindLabel --> FindRow
    FindRow -->|首次查询| LoadObject
    FindLabel --> Translation
    NativeName --> Translation
```

[InitializeResolvedDesign](Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp) 在创建物理舰体前检查 Connector 图。断连时记录未连接驾驶舱的部件数和分组数，允许旧 Design 加载，并保留首次损毁时的完整连通检查。使用 BTB.Sim.Vehicle 验证。

```mermaid
flowchart LR
    A["InitializeVehicle / InitializeFromDesign"] --> B["FDesignStore / supplied design"]
    B --> C["FShipBody::Build + FBlockGraph::Build"]
    C --> D["FindComponents：定位驾驶舱分组"]
    D -->|连通| E["创建 Chaos 舰体 → RegisterSimulationUnit"]
    D -->|断连| G["记录断连部件和组数"] --> E
    D -->|无驾驶舱| F["返回错误"]
```

## 试玩版 V2

Harbor、Citadel、Crown 的非机库模块分别为 1307、1898、2457。主机库向左右开放，四库增加前后出口，六库再增加两处顶开机库。塔顶服务站需要发电和输电，维修机器人按需用电，回收将未认领的掉落送向载具，最终入库仍由载具负责。

[建筑服务](Source/BuiltToBreak/Private/Siege/BTBStructureServices.cpp) 和 [飞控](Source/BTBRuntime/Private/Sim/BTBSimulationSubsystem.cpp) 的主要调用：

```mermaid
flowchart LR
    TickOutposts --> ServiceModules
    ServiceModules --> RefreshGrid --> Rebuild
    SubmitSimulationInput --> ManualLift --> ScaleThrustByPower --> StepThrustRateLimit
    UpdateDefenderShipAI --> ApplyAutonomousFlight
```

推进器最大推力在 Data/Parts/Definitions 编辑。手动升降释放时以当前高度重新定高。Connector 数组只保存有效连接点，比较 Unity 时仅统计 canConnect 为真的项。

随包构型源文件在 [Content/Demo](Content/Demo)，由 BuiltToBreak.Build.cs 作为 NonUFS 文件发布。Vehicles 为 Swift、Vanguard（默认）、Atlas，Bases 为 Harbor、Citadel、Crown（2/4/6 机库），Buildings 提供六份建筑，其中三份带驻军。工坊有有效建筑时优先使用玩家库。旧迁移夹具不作为主菜单示例。新建结构块使用部件默认属性，旧存档保留原属性。

从 [主菜单](Source/BuiltToBreak/Private/UI/BTBMainMenuWidget.cpp) 进入探索，[据点状态](Source/BuiltToBreak/Private/World/BTBWorldOutposts.cpp) 提供船头相对方位。P 返航，Esc 暂停，首次按 M 默认进入 Harbor。验证入口：BTB.Editor.OutpostExamples、StructuralMaterials、HotbarMaterials、WorldEntry、ExplorationPointer。

```mermaid
flowchart LR
    SetDesignLibrary --> OpenFromMenu --> CreateExplorationWorld
    CreateExplorationWorld --> FWorldBuildingSites::Select
    FWorldBuildingSites::Select --> GetNearestOutpostStatus --> DrawHUD
    CreateExplorationWorld --> SettleExplorationCargo --> DeployBaseDesign
```

当前输入、工坊 Debug、两种模式的击杀列表及回合间基地修理入口见 [输入与 HUD](Docs/Gameplay/Input-Hud-Workshop.md)。默认所有场景 Q 向上、E 向下；工坊镜头移动必须按住右键。正式版引擎为 UE 5.9.0 CL 61469031。

Unity → UE 移植阶段已结项。打开 BuiltToBreak.uproject，从正式主菜单进入工坊、探索或 Meridian 攻城。使用 UE 5.9.0 正式版 CL 61469031；在项目根目录运行 ./Tools/CI/verify.ps1 -Engine <Engine目录>，构建 Editor 并用独立用户目录执行 BTB 自动化。移植结项后已停用 GitHub Actions 的自托管 UE 检查；按需在本地运行 [性能回归脚本](Docs/Migration/Tools.md)。历史对照及待验范围见 [移植结项](Docs/Migration/README.md)。

Meridian 舰队的正式返航由 [机库返航](Source/BuiltToBreak/Private/Siege/BTBSiegeRecovery.cpp) 设置目标，车辆在固定仿真步上按电力分配施力和对准。源码函数图、Unity 场景实配、PIE 结果和缺口见 [受供电返航](Docs/Migration/Results/2026-12-06-powered-recovery.md)。

## 2026-12-04 夜班检查点

- 探索前哨新增三座出生点导引航标，使用三个 ISM 批次且不增加碰撞；烘焙入口和资产预算见 [探索场景说明](Docs/Migration/Exploration.md) 与 [前哨资产规格](Docs/Migration/AssetSpec-Outpost.md)。
- UE 5.9 CL 60738873 Editor 构建通过。`run-p3-world.ps1 -Render` 在 DX12 验证 49 列加载、挖掘与重载后保留改动，开局截图可见航标。重复烘焙确认地图哈希不变。报告：`Saved/BTBWorld/world-smoke-b5cb2e3e-8a28-4153-b065-fa94e748a842.json`。
- 40 舰/160 炮塔 L1 DX12 的初始复测发现约 19 ms 全量 GC。L1 夹具现用 `-ForceDPCVars=gc.PauseGCTimeLimitSeconds=0` 并报告生效值，三轮正式复测全部通过：P95 10.628–12.715 ms、P99 13.990–14.156 ms、最大帧 16.913–17.563 ms、显存 559.4–561.5 MB。证据在 `Saved/BTBBench/L1-effective-gc/`；该结论限于当前机器/RHI 与固定夹具。
- 当前尚未完成手动键鼠、Unity 同负载对照和外部模型授权核查。
- Win64 Development 打包版已通过 DX12 探索与工坊烟测。工坊改用运行时可用的灯光组件访问器，探索中非模拟载具从装配结果读取质量，复测的质量警告为 0。Editor 全量自动化 58 项通过。
- 打包版 L1 使用默认 30 秒 GC 暂停上限，三轮 60 秒全部通过。P95 5.134–5.872 ms，P99 5.466–6.935 ms，最大帧 10.434–14.385 ms，超 16.67 ms 的帧为 0，显存 567.8–569.4 MB。报告位于 `Saved/NightPackagedL1/`。
- 三座航标已使用项目原创的八角信号壳静态网格。升级后的正式探索地图通过 DX12 烟测，开局截图位于 `Saved/BTBWorld/world-smoke-ec69793e-1209-4826-a4ca-7d3246ceceb6.opening.png`。

2026-12-03 开始 P0 移植。在空白 UE 场景使用 Finch 构型驱动原生实例化、确定性查询和 Chaos 刚体探针。用 UE 内置立方体代表部件，正式资源、连接图和供电随玩法迁移进入。入口、参数、结果与未验收项见 [P0 运行说明](Docs/Migration/P0-Runbook.md)。

在 Content Browser 打开 [DA_PhysicsDebug](Content/BTB/Data/Physics/DA_PhysicsDebug.uasset) 调整世界重力、舰体和碎片阻尼，以及 Chaos 的位置/速度迭代。修改并保存后重新开始 PIE。适用范围、复现和函数图见 [探索、Siege 镜头和物理调试](Docs/Migration/PhysicsDebug.md)。

在 Content Browser 打开 [DA_GameVFX](Content/BTB/Art/VFX/DA_GameVFX.uasset) 调整枪口火光、激光、弹迹、维修束、爆炸、残骸烟迹以及枪口/命中光开关。资产来源、烘焙和验证见 [游戏特效](Docs/GameVFX.md)。

## 建造工坊（BuildManager / SaveManager）

部件数值在 Content/BTB/Data/Parts/DT_PartStats 批量维护，模型、图标、连接点及功能参数在每种部件对应的 Data Asset 编辑。制作入口、可编辑字段、数据流与验证见 [部件表制作](Docs/Migration/PartCatalogAuthoring.md)。

主菜单 **BUILD WORKSHOP** 打开 `/Game/BTB/Maps/L_BuildWorkshop`。工坊以 Select 工具开始，按住右键立即进入自由飞行，松开恢复编辑。选部件后可用 Shift+1–8 绑定热栏，用 1–8 取用。构型库按需打开，编辑和撤销、重做自动写盘。Esc 关闭库或切换暂停菜单，选 Back to Menu 返回。

Move 普通移动按网格单位吸附；按住 Shift 拖轴时，每次按旋转后的实际占格复制一份，遇到障碍停止。选中部件时保留模型轮廓并高亮。在 **Base** 构型的零件栏中可放置机库和一枚 **Base Core**。选中机库后可按 2 m 调整宽、深、高，**DOOR** 切换前门和顶门；前门朝向由机库的水平旋转决定。基地以放置的独立 Core 为目标，旧基地构型继续读取原核心记录。

工坊、探索、飞行试炼和 Siege 自由镜头共用 [ReadBTBMouseLook](Source/BuiltToBreak/Private/Gameplay/BTBMouseLook.h)。水平和垂直使用设置里同一个乘数，向上移动鼠标增加俯仰角。

探索和 Siege 共用右键捕获、光标和舰船环绕逻辑。F1/F2 打开后仍可按住右键取景，松开恢复面板光标。机库固定镜头由 Siege Stage 管理，部署、换购或 Undeploy 后保持原位，点 Close 恢复之前的视角。[FBTBPlayerCamera](Source/BuiltToBreak/Private/Gameplay/Camera/BTBPlayerCamera.cpp) · [BTBSiegeStage](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)

```mermaid
flowchart LR
    I["World / Siege Controller::InputKey"] --> P["FBTBPlayerCamera::HandleMouseButton"]
    P --> L["ReadLook"]
    L --> F["ABTBSiegeStage::MoveFreeSpectator"]
    L --> O["UpdateOrbit → ABTBVehicle::SetCameraOrbit"]
    H["Ship Actions"] --> D["DeployDefender / ConfirmHangarPreview"]
    D --> M["ClearHangarPreviewModel"]
    H -->|Undeploy| U["UndeployDefender → 清模型并保留机库相机"]
    H -->|Close| C["CancelHangarPreview → 恢复之前的视角"]
```

清波后 [Siege Stage](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp) 释放人工接管并关闭工具面板。`ReleasePilot → FlushPressedKeys → CancelLook` 结束正在进行的右键取景，恢复 HUD 光标和点击。

基地页选中可破坏模块后可按 **SET BASE CORE**，将其构型实例 ID 写入草稿。建筑和基地的几何编辑会按旋转模块范围重算地基尺寸与偏移，打开旧档保留原文件。`BTBMigrateDesign -Base` 调用 [ValidateBaseDesign](Source/BTBRuntime/Private/Siege/BaseDesign.cpp)，检查核心、机库和地基。占地与战间退款的流程和验证见 [自由建造与取消部署](Docs/Migration/Results/2026-12-06-free-building-and-undeploy.md)。

```text
Source/
├── BTBRuntime/Public/Build/{BuildTypes.h,BuildLibrary.h,BuildWorkshop.h,BuildGrid.h}
├── BTBRuntime/Private/Build/{BuildLibrary.cpp,BuildWorkshop.cpp,BuildGrid.cpp}
├── BuiltToBreak/Public/Build/{BTBBuildGameMode.h,BTBBuildPlayerController.h,BTBBuildStage.h}
├── BuiltToBreak/Public/UI/{BTBBuildWidget.h,BTBBuildEntryButton.h}
└── BuiltToBreak/Private/Build/Editor/BTBBakeWorkshopCommandlet.{h,cpp}
```

```mermaid
flowchart TD
    A["主菜单 BUILD WORKSHOP"] --> B["OpenLevel L_BuildWorkshop"]
    B --> C["ABTBBuildGameMode::StartPlay"]
    C --> D["FBuildWorkshop::Initialize → FBuildLibrary"]
    D --> E["SwitchTargetKind PlayerDesign"]
    E --> F["ABTBBuildStage::InitializeStage → ISM/Floor/Ghost"]
    C --> G["ABTBBuildPlayerController::EnsureWidget → UBTBBuildWidget"]
    G -->|目标页签| H["SwitchTargetKind: Designs/EnemyDesigns/BuildingDesigns/BaseDesigns"]
    G -->|部件或热栏 1–8 / 工具| I["SetPendingPart / SetTool"]
    G -->|右键按下 / 松开| R["UpdateCamera → ReadBTBMouseLook / 恢复编辑"]
    G -->|Esc → Back to Menu| T["ReturnToWorkshopEntry"]
    I --> J["PreviewAt → ValidatePlacement → FBuildGeometry::GetBounds"]
    G -->|选中方块| X["ABTBBuildStage::UpdateSelection → 原网格套 Preview 材质"]
    J -->|LMB| K["PlacePreview → FBuildSession::Place"]
    G -->|Delete/Ctrl+Z/Y| L["Delete/Undo/Redo"]
    K --> M["Autosave → FDesignStore::Save"]
    L --> M
    H --> N["SwitchTarget → FDesignStore::Load → ImportDesign"]
    K --> O["OnAction → ABTBBuildStage::PlayBuildFeedback → SFX + 线框脉冲"]
    G -->|T| U["ToggleAutoOrient → PreviewAt"]
    G -->|LMB on handle| V["BeginAxisDrag → UpdateAxisDrag"]
    V -->|普通拖动| Y["PreviewAxisEdit → ABTBBuildStage::SetGhost"]
    Y -->|LMB release| P["MoveSelected / RotateSelected"]
    V -->|Shift 拖动移动轴| CP["DuplicateTowardAxisTarget → MoveSelected → SaveInternal"]
    V -->|Esc / navigation / UI takeover| W["CancelAxisDrag"]
    G -->|W/A/S/D Q升/E降，编辑选中部件| P
    P --> M
    F --> Q["DrawDebugScene: 网格/范围/连接点"]
    F --> X["DrawAxisHandles: 移动箭头 / 旋转环"]
```

建造工具中按 **T** 切换自动朝向（默认关闭，保存在本机设置），**R** 可手动转动预览。Move 和 Rotate 工具选中部件后可拖箭头或环，分别按一格和四分之一圈预览；松手提交一次，Esc 取消。拖拽入口见 [BTBBuildAxisDrag](Source/BuiltToBreak/Private/Build/BTBBuildAxisDrag.cpp)，渲染与拾取共用 [手柄几何](Source/BuiltToBreak/Private/Build/BTBBuildAxisHandles.h)。

按住 **Shift** 拖移动箭头时，工坊朝指针按部件在轴上的宽度连续复制。每次成功放置都会选中新副本、写盘，并记录一次可单独撤销的操作。松开 Shift 暂停复制，松开鼠标结束拖拽。

主要文件位于 [输入控制器](Source/BuiltToBreak/Private/Build/BTBBuildPlayerController.cpp)、[工坊 HUD](Source/BuiltToBreak/Private/UI/BTBBuildWidget.cpp)、[构型会话](Source/BTBRuntime/Private/Build/BuildWorkshop.cpp) 和 [构型库](Source/BTBRuntime/Private/Build/BuildLibrary.cpp)。验证范围与 Unity 对照见 [验收记录](Docs/Migration/Results/2026-12-04-build-workshop/acceptance.md)。

构型库常驻左侧，悬停预览，单击直接打开。读取失败可继续浏览；Esc 优先关闭驻防编辑或取消全选，再切换暂停。切换目标与显式保存立即刷新，连续编辑在停手 0.35 秒后合并刷新。绘制复用[主菜单模型组件](Source/BuiltToBreak/Private/UI/BTBMenuDesignPreview.cpp)。

```mermaid
flowchart LR
    A["悬停 · SelectLibraryDesign"] --> B["FBuildLibrary::Load"]
    B -->|可读| C["SetDesign · 装配模型"]
    B -->|失败| D["清除预览并说明原因"]
    E["单击 · HandleDesignEntryClicked"] --> F["控制器 · LoadDesign"]
    F --> G["FBuildWorkshop::SwitchTarget"]
    G -->|成功| H["HandleWorkshopAction → RefreshLibrary"]
```

## 界面审查与工坊交互

主菜单右上角「图文教程」由 [ToggleGuide](Source/BuiltToBreak/Private/UI/BTBMainMenuWidget.cpp) 打开，返回时保留 Design。文本使用 DT_Localization 的 Guide.*。配图为项目 Docs/Migration/Results/2026-12-16-ui-polish/Workshop-1280x720.png、Docs/Media/Exploration.png、Siege.png 缩放至 1280×720 后分别从 (192,72)、(192,216)、(384,100) 裁剪 896×504，导入 /Game/BTB/UI/Guide，sRGB、UI 纹理组。

[IMC_Default](Content/BTB/Input/IMC_Default.uasset) → [Keys::Mapping](Source/BuiltToBreak/Private/Gameplay/Input/BTBInputProfile.cpp) → [Prompt::Set / Draw](Source/BuiltToBreak/Private/UI/BTBPrompt.cpp) → UMG 与 Canvas 键帽。语言表用 <Undo> 等动作名，组合修饰键从映射的 ChordAction 读取，轴负向用 Negate。飞行 `IA_Roll` 用 Shift chord 组合 A/D；运行 `-run=BTBBakeInput -Shortcuts` 仅补缺项，不覆盖既有映射。修改资产后重新启动 PIE。

IA_Ctrl → IA_Undo / IA_Redo / IA_Save / IA_SelectAll 的 Started → [RunShortcut → HandleIntent](Source/BuiltToBreak/Private/Build/BTBBuildPlayerController.cpp)。其他原生按键事件读取首选映射。用独立 UserDir 和 -RenderOffscreen 运行 BTB.Editor.WorkshopLoadOrbit、BTB.Editor.BilingualMenu（可附加 -BTBGuideShot）、BTB.Editor.LocalizationTable、BTB.Editor.SettingsTransaction、BTB.UI.HudViewModel。

取自 [Impeccable](https://github.com/pbakaus/impeccable) 的 critique / audit 工作流：先在真实游戏画面确定主体和高频任务，逐项排查重复边框、遮挡、状态辨识和操作步数，再对照同一场景复拍。参考 [osu! OsuButton](https://github.com/ppy/osu/blob/master/osu.Game/Graphics/UserInterface/OsuButton.cs) 的状态反馈分层，使用 UE 自有实现，未引入外部运行库。主菜单把背景、构型和输入分层，可交互项使用半透明底色和细边框，静态标题不加框，焦点与悬停使用相同位移反馈。工坊优先看清拼接位置，诊断信息按需展开。

2026-12-16 的主菜单、设置、暂停和工坊视觉整理及 1280×720 截图见 [UI 视觉整理](Docs/Migration/Results/2026-12-16-ui-polish/README.md)。主菜单的选择器和出击区各用一张卡片，主操作使用实心强调色；设置与暂停共用卡片样式，工坊标题保持单行。

## 爆炸特效与断裂采样

[方块耐久和击碎](Docs/GameVFX.md#方块耐久和击碎)：载具与建筑共用表面裂纹和世界碎块批次。直接击毁播放视觉碎块，连接断裂仍交给独立物理残骸。

[世界特效](Source/BuiltToBreak/Private/VFX/BTBWorldVfx.cpp)在探索、攻城世界启动或试飞创建载具时预热，每个不同的爆炸系统只激活一次并立即停止。首次初始化费用移至场景准备阶段。限时组件独占至到期，关池时直接销毁。D3D12 PIE 用例 `BTB.Editor.BurstLifetime` 检查预热、回收及再次播放。Insights 中分别查看 BTB_WarmExplosions、BTB_SpawnBurst 和 [BTB_FractureSpawnFragments](Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)，后者只覆盖碎片生成。

```mermaid
flowchart LR
    A["OnWorldBeginPlay / SpawnMissionActors"] --> B["WarmExplosions"] --> C["FinishBurst"]
    D["PlayExplosion"] --> E["SpawnBurst · ManualRelease"] -->|到期| C
```

检查 1280×720 下的菜单、设置及实际工坊。工坊使用全新测试用户目录，传入 `-BTBBuildSmoke -BTBBuildScreenshot=<绝对路径>.png`，确认构型不被快捷栏覆盖、浅色地面上的文字可读、白色连接提示没有穿透或残留。检查 BTB.Build.Workshop 与 BTB.Editor.WorkshopLoadOrbit，验证范围拒绝、四次旋转、核心保护及一次撤销。

**Ctrl+A** 或 **Select All** 全选当前构型。选择 Move / Rotate 后拖动轴或使用 WASD、Q、E。Esc 先取消拖动，再取消全选。Delete 保留驾驶舱、基地核心及显式核心引用。每次整组操作只产生一条历史并自动保存，Shift 复制仍限单件。组内每件的中心都必须在建造范围内。

[输入](Source/BuiltToBreak/Private/Build/BTBBuildPlayerController.cpp) → [会话](Source/BTBRuntime/Private/Build/BuildWorkshop.cpp) → [历史](Source/BTBRuntime/Private/Build/BuildGrid.cpp)。[连接面绘制](Source/BuiltToBreak/Private/Build/BTBBuildPortHints.cpp) 与吸附共用空闲面查询，参考 HY-Sandbox 的 ConnectorPlacementHints，使用空间桶筛查占用，按相机距离和朝向更新白色圆角轮廓。

```mermaid
flowchart LR
    A["InputKey / 工具栏"] --> B["HandleIntent → SelectAll"]
    B --> C["UpdateGroupHandle"]
    C --> D["PreviewAxisEdit"]
    D -->|通过| E["CommitGroup → Autosave"]
    D -->|越界或取消| F["保留原构型"]
    B --> G["DeleteSelected → 保留核心"] --> E
    E --> H["Undo / Redo → ApplyState"]
    I["ExposedPorts"] --> J["PreviewAt → SetGhost"]
    I --> K["Tick → DrawPorts"]
```

## 菜单和显示设置

[主菜单](Source/BuiltToBreak/Private/UI/BTBMainMenuWidget.cpp)与工坊使用原生 UMG，[设置页](Source/BuiltToBreak/Private/UI/Settings/BTBSettingsWidget.cpp)和暂停页使用 Slate。主题色在 Project Settings → Game → BTB UI，按钮及下拉框的共用状态见 [BTBUIStyle](Source/BuiltToBreak/Private/UI/BTBUIStyle.cpp)。用独立用户目录运行游戏并指定 `-BTBShot=Menu` 或 `-BTBShot=Settings` 可将截图写入项目的 LocalArtifacts/P2/Screenshots。

全屏、无边框和窗口化由 UE GameUserSettings 应用，无边框以桌面尺寸显示。画质、音量、灵敏度及语言偏好在确认后保存。语言支持 en / zh-Hans。[SavePreferences](Source/BuiltToBreak/Private/UI/Settings/BTBSettingsWidget.cpp) 保存成功后通过 [ApplyLanguage](Source/BTBRuntime/Private/UI/BTBLanguage.cpp) 切换并重建菜单，取消显示预览不提交语言。字体来自 [Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc)，OFL 许可随包附带。使用 fontTools.varLib.instancer 从可变 TTF 生成 450、700 字重，分别保存至 Content/Slate/Fonts/NotoSansSC-{Regular,Bold}.ttf。[玩家偏好](Source/BuiltToBreak/Private/Gameplay/BTBGameSettings.cpp)兼容缺少语言字段的旧存档。

```mermaid
flowchart LR
    A["HandleSettingsClicked"] --> B["Open · 读取当前值"]
    B --> C["ApplyChanges"]
    C -->|显示未变| D["SavePreferences"]
    C -->|显示变更| E["ApplyResolutionSettings · 预览"]
    E -->|15 秒内确认| F["ConfirmChanges"] --> D
    E -->|超时、Esc、撤回或销毁| G["RevertVideo"]
```

## 操控、战斗与伤害迁移

探索和飞行试炼沿用同一 `FInputFrame` 语义：Q 升、E 降，目标高度按已完成的仿真时间以 10 m/s 变化，松键锁定当前高度。Meridian 守卫在可见目标中选择最近命中点，供电确认后扣耐久；武器与碰撞使用相同的旋转部件盒归属。

```mermaid
flowchart LR
    A["PlayerTick → ApplyInputFrame"] --> B["ABTBVehicle::Tick → SubmitSimulationInput"]
    C["ABTBSiegeStage::UpdateDefenderAI"] --> D["ABTBVehicle::ApplyWeaponHit"]
    E["HandleHullHit → RecordContact"] --> F["ResolvePartAtWorldLocation"]
    D --> F
    F --> G["FDamageModel → FractureDestroyedParts"]
    G --> H["radius disconnect → rebuild hulls and fragments"]
    H --> I["WorldSession::DamageSphere → rebuild voxel seams"]
    H --> J["OverlapMulti → nearest collision point → AddImpulseAtLocation"]
    K["DA_Part_MainThruster / DA_Part_MainThrusterBig"] --> L["FThrustModel power-aware fixed axis"]
    L --> M["Chaos force at authored mount"]
```

[载具入口](Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp) · [守卫战斗](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp) · [本轮验收](Docs/Migration/Results/2026-12-05-flight-combat.md)

### 自主舰局部航线

[探索据点守军](Source/BuiltToBreak/Private/World/BTBWorldOutposts.cpp)和[攻城攻击舰](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)共用[舰体航线适配](Source/BuiltToBreak/Private/Sim/BTBAutonomousFlight.cpp)。适配层保存每艘舰的航点并扫掠真实碰撞几何。飞控提交前，[远场感知与预测](Source/BTBRuntime/Private/Navigation/FlightPerception.cpp)读取缓存的障碍和相对运动，必要时提前降速或让行。三维搜索和预测都不拥有刚体；实际施力仍由供电推进控制。下图为源码推导，[本轮验证](Docs/Migration/Results/2026-12-06-flight-perception.md)另记。

```mermaid
flowchart LR
    E["ABTBWorldStage::PilotGuard"] --> A["ABTBVehicle::ApplyAutonomousFlight"]
    S["ABTBSiegeStage::UpdateAttackerAI"] --> A
    A --> B{"舰体扫掠 / 缓存航段"}
    B -->|"无路线且受阻，重试间隔已过"| P["FLocalFlightPath::Find"]
    P -->|"找到：升降优先，其次 3D A*"| V["ApplyFlightIntent：每舰缓存 Chaos 障碍位置与速度"]
    P -->|"无路：制动，稍后重试"| V
    B -->|"可直行或可跟随缓存"| V
    V --> N["ChooseFlightVelocity：远场预读 / 近场相对扫掠"]
    N -->|"继续、减速、让行或停止"| C["SetTargetHeightCm / ApplyInputFrame"]
    C --> D["ABTBVehicle::Tick → SubmitSimulationInput / StepPropulsion"]
```

## P3 Meridian 攻城

波次参数位于 Content Browser 的 `/Game/BTB/Data/Siege/DA_SiegeWaves`。可以编辑敌舰构型、波次规模、奖励、并发、间隔和种子。左上只保留数值，开始波次按钮位于底部中央，部署卡始终显示可选构型。

```mermaid
flowchart LR
    A["飞船或结构中启用 Explosion 的部件被摧毁"] --> W["BTB::Gameplay::ApplyEnvironmentBlast"]
    M["陨石首撞：接触点与冲击范围"] --> W
    W --> B["当前 Stage：DamageBaseSphere / DamageBuildingsSphere"]
    B --> C["ApplyModuleBlast：断开范围内接点并扣除模块耐久"]
    C --> D["RefreshSupport：失去地基支撑的模块变为碎片"]
    C --> E["探索流送保留断裂；基地整修恢复接点"]
```

用 Win64 Development 包验证接点断裂时，分别以 `/Game/BTB/Maps/L_MeridianSiege` 和 `/Game/BTB/Maps/L_Exploration` 启动，并加 `-BTBStructureBlastSmoke -unattended -d3d12 -RenderOffscreen`。默认用武器伤害摧毁探针驾驶舱。加 `-BTBBlastNonCockpit` 改测非驾驶舱可爆部件，加 `-BTBBlastMeteor` 改用真实 Chaos 陨石碰撞。两张地图的 `BTBStructureBlastSmoke` 日志都应记录大于零的 `brokenContacts`，陨石还应记录 `impacted=1 damaged=1`。

验证场景标记时，探索使用 `-BTBStructureBlastSmoke -WorldScreenshot=<绝对路径>`，Siege 使用 `-BTBSiegeSmoke -SiegeScreenshot=<绝对路径>`，两者均可加 `-BTBCaptureStructureStatus`，在截图前启用 F2 状态并施加少量真实伤害。探索图标会锚定已流送建筑，基地盾牌覆盖 Siege 总览距离。状态图标和名牌共用目标来源，状态显示规则见 [部件状态图标](Docs/Migration/Part-Status-Icons.md)。

打开 `/Game/BTB/Maps/L_MeridianSiege` 进入 Meridian 基地。关卡保存源构型的布局和四座可编辑机库，`ABTBSiegeStage` 在运行时读取机库、核心并驱动已有攻城规则。[P3 状态](Docs/Migration/P3-Status.md) 记录操作、验证及待迁移模块。

```text
Source/BuiltToBreak/
├── Public/Siege/
│   ├── BTBSiegeGameMode.h
│   ├── BTBSiegeStage.h
│   └── Hangars/BTBSiegeHangar.h
└── Private/Siege/
    ├── BTBSiegeGameMode.cpp
    ├── BTBSiegeStage.cpp
    ├── Editor/BTBBakeMeridianCommandlet.{h,cpp}
    ├── Editor/MeridianEnvironment.{h,cpp}
    ├── Hangars/BTBSiegeHangar.cpp
    └── UI/BTBSiegeHUD.{h,cpp}
```

下图按源码推导运行次序。地图保存入口是 [BTBBakeMeridianCommandlet::Main](Source/BuiltToBreak/Private/Siege/Editor/BTBBakeMeridianCommandlet.cpp)，运行入口是 [ABTBSiegeGameMode::StartPlay](Source/BuiltToBreak/Private/Siege/BTBSiegeGameMode.cpp)。部署、路线和结算见 [ABTBSiegeStage](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)，门和壳由 [ABTBSiegeHangar](Source/BuiltToBreak/Private/Siege/Hangars/BTBSiegeHangar.cpp) 管理。

地图烘焙与环境刷新共用 `ApplyMeridianEnvironment`。它使用 UE 5.9 自带天空与云素材，保存可编辑的环境 Actor，并生成关卡引用的地平面材质。`-UpdateFinishes` 为已有 Meridian 地图烘焙机库、舱门、停机坪、结构和核心材质。[环境源码](Source/BuiltToBreak/Private/Siege/Editor/MeridianEnvironment.cpp) · [材质规格和复烘焙命令](Docs/Migration/AssetSpec-MeridianFinishes.md)

```mermaid
flowchart TD
    A["ABTBSiegeGameMode::StartPlay"] --> B["InitializeStage → ReadBaseLayout"]
    B --> C["ReadPlayerCommands"]
    C -->|D 或数字键| D["DeployDefender → FindDeploymentSlot"]
    P["ABTBSiegeHUD::NotifyHitBoxClick → ChooseHangarDesign"] -->|空库点选构型| D
    P -->|换购已停泊备用舰| Q["SetHangarDesign → 预览 → ConfirmHangarPreview"]
    D -->|可容且成功生成| E["TrySpend → 记录泊位与航线"]
    D -->|拒绝| F["HUD 显示原因"]
    C -->|Space| G["BeginWave"]
    G -.->|Tick / PrePhysics| H["UpdateHangarRoutes → 开门与出库"]
    H --> I["UpdateDefenderAI → LineTrace → ApplyWeaponHit"]
    I --> J["FWaveDirector::Tick"]
    J -->|清波| K["UpdateHangarRoutes → 泊位"]
    K -->|全部归位| L["FSiegeMatch::CompleteReturn"]
    J -->|核心毁坏或战斗超时| M["ResolveDefeat"]
    M -.->|R| N["OpenLevel"]
```

## P2 可玩循环切片

启动地图 `L_FinchPreview` 后，`ABTBPlayableGameMode` 会生成一艘 Finch 玩家舰和一艘目标舰。玩家控制器把 WASD、Q/E、Space、Shift 转成 `ABTBVehicle` 已有的巡航、升降、悬浮与制动命令；右键旋转跟随视角，左键在射程和无遮挡时攻击目标驾驶舱。击毁三艘目标舰获胜；目标每 4 秒尝试无遮挡回击玩家驾驶舱，玩家驾驶舱失效则失败。胜败后按 R 均可重新开始。玩家和目标以 Finch 部件盒及共享实例材质生成可辨识的灰盒外观，关卡提供简易地面；HUD 显示耐久、目标距离/健康、悬浮状态、锁定提示与控制。

```text
Source/BuiltToBreak/
├── Public/Gameplay/{BTBPlayableGameMode.h,BTBPlayablePlayerController.h,BTBPlayableHUD.h}
├── Private/Gameplay/{BTBPlayableGameMode.cpp,BTBPlayablePlayerController.cpp,BTBPlayableHUD.cpp}
└── Public/Sim/BTBVehicle.h
```

```mermaid
flowchart TD
    A[GameDefaultMap: L_FinchPreview] --> B[ABTBPlayableGameMode::StartPlay]
    B --> C[Spawn player and target ABTBVehicle]
    C --> D[ABTBPlayablePlayerController::PlayerTick]
    D --> E[Vehicle input commands -> BTBSimulationSubsystem -> Chaos]
    F[Left mouse] --> G[Range and visibility lock]
    G --> H[ABTBVehicle::ApplyWeaponHit -> FDamageModel]
    H --> I{Target cockpit health}
    I -->|alive| J[HUD refreshes health]
    I -->|destroyed| K[Count kill -> spawn next target]
    L[4-second return-fire timer] --> M[Damage player hull]
    M --> N{Player cockpit health}
    N -->|alive| J
    N -->|depleted| O[Show ship lost]
    O -->|R| P[RestartMission]
    P --> C
```

这只是 P2 的玩法闭环探针，不代表 P2 出口完成：当前 HUD 仍为临时 Canvas 绘制，操作尚未走统一量化输入帧，回击是定时模拟而非敌舰 AI；炮塔、碰撞伤害接线、真实断裂碎片、UMG ViewModel/路由/样式、音频和 20 舰打包性能验收仍未完成。验证以 UE 编译、自动化、编辑器载图和 PIE 为准，不能用空场景自动化替代实际试玩。

用 UE 5.9 正式版 CL 61469031 重现代码自动化与玩法 smoke：

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-trial-smoke.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

玩法 smoke 在真实地图与 Chaos 游戏世界里自动执行三次目标击毁、胜利重开、驾驶舱失效和失败重开；它验证世界路径和状态转换，不验证渲染画面或键鼠手感。详细阶段差距见 [P2 状态](Docs/Migration/P2-Status.md)。

### 载具表现与高性能批处理

载具和断裂碎片共用 `Source/BuiltToBreak/Private/Sim/Presentation/VehicleVisuals.{h,cpp}`：每个完整载具或碎片只保留一个 `UInstancedStaticMeshComponent`，部件的局部盒变换批量提交，角色/推进器/炮塔/发电机颜色通过 3 个 Per Instance Custom Data 浮点传入共享材质 `/Game/BTB/Vehicles/Materials/M_HullFinish`。断裂只复制源实例的材质与颜色缓冲，不创建部件级 Actor 或材质实例，保持物理部件数与渲染实例数分离。

```mermaid
flowchart TD
    A[ABTBVehicle::InitializeVehicle] --> B[FVehicleVisualBatch::Add]
    B --> C[ISM transforms + RGB custom data]
    C --> D[M_HullFinish]
    E[ABTBVehicle::FractureDestroyedParts] --> F[ABTBFragment::InitializeFragment]
    F --> G[SourceVisual material + PartColors]
    G --> C
```

编辑器命令 `BTBBakeVehicleFinish` 负责生成可编辑材质资产；运行时不生成资源。`BTB.Sim.Vehicle` 断言 95 个 Finch 部件对应一个实例批次、RGB 数据和共享材质，`BTB.Sim.Fracture` 验证碎片继续继承视觉与物理生命周期。正式外部网格、贴图、清权与 cook/PSO 采样仍需单独验收。

P0 专用灰盒台架已退役。持续性能测试使用 [舰队交火台架](Source/BuiltToBreak/Private/Bench/BTBFleetEngagementGameMode.cpp) 和 [RHI 采样器](Source/BuiltToBreak/Private/Bench/BenchGpu.cpp)，复用正式舰船装配与仿真。

P1 的 B02 构型数据层由 `BTBRuntime` 提供，默认目录位于 [DT_PartStats](Content/BTB/Data/Parts/DT_PartStats.uasset)。编辑器校验与运行时构型读写共用交换格式的结构校验与坐标转换。用法和验证见 [构型格式](Docs/Migration/DesignFormat.md#ue-使用与验收)。

```text
Source/
├── BTBRuntime/
│   ├── BTBRuntime.Build.cs
│   ├── Public/Design/DesignStore.h
│   └── Private/
│       ├── BTBRuntime.cpp
│       └── Design/
│           ├── DesignStore.cpp
│           └── Tests/DesignStoreTest.cpp
└── BuiltToBreak/
    ├── Public/Design/BTBDesignPreview.h
    └── Private/Design/
        ├── BTBDesignPreview.cpp
        ├── BTBMigrateDesignCommandlet.{h,cpp}
        └── Tests/DesignPreviewTest.cpp
```

```mermaid
flowchart TD
    A["UBTBMigrateDesignCommandlet::Main"] --> B["LoadPartCatalog"]
    B -->|成功| C["FDesignStore::Load"]
    C --> D["Decode → ReadTransform / ResolvePart"]
    D -->|全部通过| E["发布构型快照"]
    B -->|失败| F["输出错误并退出"]
    D -->|失败| F
    E -->|指定输出| G["FDesignStore::Save → Encode → Decode"]
    G -->|验证通过| H["PublishFile → 临时文件 → 替换"]
    G -->|验证失败| F
    H -->|写入或替换失败| F
    I["LoadBenchDesign → FDesignStore::DecodeFixture"] --> D
    E -->|指定 Topology| J["FBlockGraph::Build"]
    J --> K["PlaceConnections → FindMatch → 双向 CSR"]
    K --> L["FBlockGraph::FindComponents → 输出连通分量"]
    J -->|连接数据缺失| F
```

[命令行入口](Source/BuiltToBreak/Private/Design/BTBMigrateDesignCommandlet.cpp) ·
[构型读写](Source/BTBRuntime/Private/Design/DesignStore.cpp) ·
[自动化案例](Source/BTBRuntime/Private/Design/Tests/DesignStoreTest.cpp)

静态构型拓扑先落在现有 `BTBRuntime` 模块。图索引遵循构型部件顺序，跨快照比较应使用部件 ID。Unity 物理场景的运行时边集、删除后局部重探及 Chaos 断开交由后续阶段验收。[拓扑源码](Source/BTBRuntime/Private/Design/DesignTopology.cpp) · [Finch 拓扑测试](Source/BTBRuntime/Private/Design/Tests/DesignTopologyTest.cpp)

灰盒场景的编辑入口是 [BTBDesignPreview](Source/BuiltToBreak/Public/Design/BTBDesignPreview.h)，由 Editor 按钮或命令行触发。命令行另用 UE 保存 API 写入新关卡。

```mermaid
flowchart TD
    A["RebuildPreview 或 SavePreviewMap"] --> B["ABTBDesignPreview::TryRebuildPreview"]
    B --> C["LoadPartCatalog → Load"]
    C -->|校验通过| D["注册隐藏的候选部件"]
    C -->|失败| E["保留原部件并返回错误"]
    D -->|注册失败| X["销毁候选部件"] --> E
    D -->|全部注册| F["替换原部件并显示"]
    F -->|命令行| G["UPackage::SavePackage"]
    F -->|编辑器| H["标记关卡待保存"]
```

## P1 仿真子系统

[UBTBSimulationSubsystem](Source/BTBRuntime/Public/Sim/BTBSimulationSubsystem.h) 由 Game / PIE 世界创建。C++ 单位所有者调用 `RegisterUnit` 登记局部供电节点和可选悬浮绑定，按帧提交 `FUnitInput`，在退出时调用 `ReleaseUnit`。供电节点索引与悬浮绑定在该次注册期间固定。结构重组需要重新注册。推力、推力变化率和倾斜增益使用 UE 力单位，Unity 的对应参数需要乘 100。

```text
Source/BTBRuntime/
├── Public/Sim/
│   ├── ActivationSet.h
│   ├── BTBSimulationSubsystem.h
│   └── WakeAudit.h
└── Private/Sim/
    ├── ActivationSet.cpp
    ├── BTBSimulationSubsystem.cpp
    ├── WakeAudit.cpp
    └── Tests/SimulationSubsystemTest.cpp
```

源码推导的运行时流程如下。

```mermaid
flowchart TD
    A["单位所有者 RegisterUnit / SubmitInput"] -.-> B["UBTBSimulationSubsystem::Tick"]
    W["QueueWake / EndTimeSkip"] -.-> C["StepFixed → FActivationSet::Step"]
    B -->|60 Hz，每帧最多 2 步| C
    C -->|活动| D["RefreshHoverRequests → 脏时 FPowerNetwork::Rebuild"]
    C -->|离开活动| X["SuspendUnit → 清空供电与悬浮命令"]
    D --> E["StepHover → 高度/姿态求解与逐推进器供电缩放"]
    E --> F["FindOutput / GetPowerStates"]
    B -->|每 10 个运行帧，在固定步之后| G["RunWakeAudit → FWakeAudit::Verify"]
    G -->|存在漏唤醒| H["WriteCsv → wake.csv → ensure"]
    R["ReleaseUnit / Deinitialize"] --> S["释放注册与状态"]
```

[调度与命令生成](Source/BTBRuntime/Private/Sim/BTBSimulationSubsystem.cpp) · [激活规则](Source/BTBRuntime/Private/Sim/ActivationSet.cpp) · [供电分配](Source/BTBRuntime/Private/Power/PowerNetwork.cpp) · [悬浮分配](Source/BTBRuntime/Private/Flight/HoverThrust.cpp) · [独立审计](Source/BTBRuntime/Private/Sim/WakeAudit.cpp) · [世界 Tick 自动化](Source/BTBRuntime/Private/Sim/Tests/SimulationSubsystemTest.cpp)

游戏线程 Tick 读取最近一次提交的快照并发布命令。超过补步上限的整步时间计入 `GetDroppedSeconds()`。睡眠与静态单位跳过分配和飞行，退出活动或控制器失电会清空悬浮命令。审计仅在发现漏唤醒时写入 `Saved/BTBWakeAudit/<会话>/wake.csv` 并触发诊断断言。正式载具已由 `ABTBVehicle` 通过 `IUnitBody` 在固定步内把悬浮力与稳定角速度写入 Chaos；玩家输入与玩法入口仍在后续阶段接入。

验证入口为 `./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'`。其中 `BTB.Sim.World` 通过真实 `UWorld::Tick` 验证调度、失电和恢复、睡眠与排队唤醒、审计频率、补步上限及槽位复用。

## P1 装配、伤害、建造与载具

装配、伤害、建造与计数器留在 `BTBRuntime`（纯逻辑、可自动化），生产刚体与载具在 `BuiltToBreak`（Chaos、Enhanced Input 与 Actor 生命周期）。

```text
Source/BTBRuntime/
├── Public/
│   ├── Assembly/ShipAssembly.h
│   ├── Combat/DamageModel.h
│   ├── Build/BuildGrid.h
│   ├── Diag/StatChannel.h
│   └── Flight/PropulsionControl.h
└── Private/
    ├── Assembly/{ShipAssembly.cpp, Tests/ShipAssemblyTest.cpp}
    ├── Combat/{DamageModel.cpp, Tests/DamageModelTest.cpp}
    ├── Build/{BuildGrid.cpp, Tests/BuildGridTest.cpp}
    ├── Diag/{StatChannel.cpp, Tests/StatChannelTest.cpp}
    └── Flight/{PropulsionControl.cpp, WingAerodynamics.cpp, Tests/PropulsionTest.cpp, Tests/WingAerodynamicsTest.cpp}

Source/BuiltToBreak/
├── Public/Sim/{BTBHullBody.h, BTBVehicle.h}
└── Private/
    ├── Design/Editor/BTBAddFlightSurfacePartsCommandlet.{h,cpp}
    ├── Build/Editor/BoxRecipe.h
    └── Sim/
        ├── BTBHullBody.cpp
        ├── BTBVehicle.cpp
        ├── Presentation/
        │   ├── VehicleVisuals.{h,cpp}
        │   └── Editor/BTBBakeVehicleFinishCommandlet.{h,cpp}
        └── Tests/VehicleTest.cpp
```

```mermaid
flowchart TD
    A["ABTBVehicle::InitializeVehicle"] --> B["LoadPartCatalog / Load"]
    B --> C["FShipBody::Build → 质量、质心、惯量、碰撞盒"]
    C --> D["UBTBHullBody::Initialize → Chaos 复合刚体 + 质量覆盖"]
    C --> E["FPowerNetwork::BuildNodes → 供电节点"]
    C --> F["目录 hover / thrust → FHoverSettings 与推进器绑定"]
    C --> FW["目录 wing / wing controller → 升力面与供电执行器绑定"]
    E --> G["RegisterUnit(..., IUnitBody*)"]
    F --> G
    H["ABTBVehicle::Tick → SubmitInput"] --> G
    G --> I["StepFixed → StepHover → 逐推进器力与稳定角速度"]
    I --> J["IUnitBody::ApplyHoverThrust / SetWorldAngularVelocity"]
    H --> V["ABTBVehicle::StepPropulsion"]
    H --> AERO["StepWingAerodynamics → 控制器供电/差动翼面"]
    AERO --> WING["FWingAerodynamics::Evaluate → 每片机翼的升力、阻力和安装点力矩"]
    WING --> N
    V --> K["FPropulsionControl::Evaluate → FThrustModel::AvailableAcceleration"]
    K --> L["主推固定轴 / 通用沿命令方向"]
    L --> W["SetLoadRequested → 模拟固定步分配功率"]
    W --> M["确认供电 → AddForceAtLocation"]
    M --> X["GatherThrusterReadings → F1 实际推力"]
    M --> P["每帧 UpdateThrusterPresentation → 转动喷口子骨"]
    P --> VFX["UpdateThrusterJets → 按当前喷口姿态绘制两股喷焰"]
    J --> N["Chaos 刚体"]
    M --> N
    O["碰撞队列 / ABTBVehicle::ApplyWeaponHit"] --> T["FDamageModel 记录首次归零的部件"]
    T --> P["ABTBVehicle::Tick (PrePhysics) → FFracturePlan::Plan"]
    P --> Q["ApplyRetainedParts：当前主体重建、质心速度和供电状态，重绑存活翼面与控制器"]
    P --> S["ABTBFragment::InitializeFragment：碎片碰撞、渲染实例和质心速度"]
```

[装配](Source/BTBRuntime/Private/Assembly/ShipAssembly.cpp) · [伤害](Source/BTBRuntime/Private/Combat/DamageModel.cpp) · [建造与撤销](Source/BTBRuntime/Private/Build/BuildGrid.cpp) · [计数器](Source/BTBRuntime/Private/Diag/StatChannel.cpp) · [推进控制](Source/BTBRuntime/Private/Flight/PropulsionControl.cpp) · [生产刚体](Source/BuiltToBreak/Private/Sim/BTBHullBody.cpp) · [载具](Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)

机翼按定义面积和局部空速计算升力、阻力与安装点力矩；同一 Design 中多片机翼分别施力，升力可叠加。翼面控制器是耗电 Load；仅有已供电控制器且前向速度达到 5 m/s 时，Shift+A/D 才会驱动左右翼差动。无控制器不会改变舵面角；断电时舵面锁定当前角，恢复供电后可回中。输入滚转期间 HoverFlightController 仍修正俯仰/偏航，但释放滚转轴，避免姿态稳定器抵消机翼力矩。可用 `-run=BTBAddFlightSurfaceParts` 在 Editor 中重建两个部件和 UI 本地化表；默认保留已有网格调整。验证项为 `BTB.Flight.WingAerodynamics` 与 `BTB.Design.PartCatalog`。

固定步内的悬浮输出经 `IUnitBody` 直接写入刚体。主推和通用推进共享飞控油门。通用喷口按已完成的模拟时间每秒最多转向 300 度，达到对准门槛才施力；玩家、舰队 AI 和机库导引共享这条规则。HUD 和喷焰读取同一份输出，喷焰方向与实际推力相反。断裂仅规划当前刚体持有的部件。对已连通的主体，移除部件后先检查存活邻居之间是否仍连通，必要时重新划分所有存活部件。探索和攻城都接入了这条链路。复现命令与采样见 [断裂处理验收](Docs/Migration/Results/2026-12-04-fracture/index.md)和[本轮交互及推进器验收](Docs/Migration/Results/2026-12-07-player-controls.md)。
## P1 Siege/天气调度核心

纲领 §2.5 第 6 步的两项玩法在 P1 只落调度核心，表现与场景留到 P3：

- [FWeatherDirector](Source/BTBRuntime/Public/Weather/WeatherDirector.h)：探索波次、事件概率、15 s 预警、流星/龙卷时长与生成请求。
- [FPhaseClock](Source/BTBRuntime/Public/Siege/PhaseClock.h)：准备期、战斗/返航时限与逐舰停滞判定。

```mermaid
flowchart TD
    A["FWeatherDirector::StartExploration(now, seed)"] --> B["TickExploration → 波次到期"]
    B --> C["BeginWave → 概率判定 → 事件类型"]
    C --> D["预警期：只倒计时"]
    C -->|流星| E["Tick → 间隔与末段截断 → FMeteorSpawn*"]
    C -->|龙卷| F["Tick → 一次 FTornadoSpawn"]
    E --> G["世界侧实例化与销毁（P3）"]
    F --> G
    H["FPhaseClock::BeginBattle(prep)"] --> I["Tick(phase, dt) → 准备期/战斗/返航时限"]
    I --> J["返航：逐舰停滞与位移阈值 → FPhaseFailure*"]
    J --> K["返航指引与场景失败处理（P3）"]
```

正式探索由菜单进入 `L_Exploration`。天气横幅和操作反馈各有一行。Meridian 开波时独立投掷天气事件，正式 HUD 显示相同的倒计时与 ACTIVE。

```mermaid
flowchart LR
    A["ABTBWorldGameMode::TickWeather"] --> B["FWeatherDirector::TickExploration"]
    B --> C["ProcessWeatherFrame：按秒或阶段更新横幅"]
    C --> D["ABTBSiegeHUD::DrawHUD：探索分支"]
    E["ReleaseExplorationWorld：清除横幅"] --> D
```

[探索天气入口](Source/BuiltToBreak/Private/Gameplay/BTBWorldGameMode.cpp) · [正式 HUD](Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp) · [探索天气横幅验收](Docs/Migration/Results/2026-12-05-weather-banner.md)

探索和 Meridian 各自持有调度器，共用 [FWeatherPresentation](Source/BuiltToBreak/Private/Weather/WeatherPresentation.cpp) 生成、显示和清理 Actor。

```mermaid
flowchart LR
    A["FWeatherDirector::Tick → Finish"] --> B["FWeatherPresentation::Apply"]
    B --> C["RetireEvent(false)：回收在途流星和龙卷"]
    D["ReleaseExplorationWorld"] --> F["FWeatherPresentation::Clear：回收全部天气 Actor"]
    D --> E["FWeatherDirector::Clear"]
    G["ABTBMeteor::HandleHit"] --> H["关灯，刚体保留 5 s"]
    G -->|探索地形| I["下一帧 DamageTerrainSphere"]
```

Meridian 的 [ABTBSiegeStage](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp) 在开波时将天气计入目标，Battle 中更新天气；特殊事件期间若波次配额提前耗尽，[FSiegeMatch](Source/BTBRuntime/Private/Siege/SiegeMatch.cpp) 保留一个敌舰名额并在事件结束时释放，避免事件剩余时间没有敌舰生成。龙卷风从 [FIslandBounds](Source/BTBRuntime/Public/Siege/SiegeIslandBounds.h) 读取空岛边界，沿留有风场余量的椭圆路径环绕；[ABTBTornado](Source/BuiltToBreak/Private/Weather/BTBTornado.cpp) 的风场高度为 110 m，可视漏斗约 90 m。敌舰清空且事件结束才能返回。判负和离场同步清除天气。

```mermaid
flowchart LR
    A["ABTBSiegeStage::BeginWave"] --> B["FWeatherDirector::BeginWave"]
    B --> C["ABTBSiegeStage::TickWeather"]
    C --> D["FWeatherPresentation::Apply → HUD"]
    C --> E["FSiegeMatch::SetWaveObjectivePending"]
    E -->|事件持续且配额耗尽| F["保留一个待生成敌舰"] --> G["事件结束，释放保留名额"]
    E -->|配额、敌舰、天气全清| H["Returning"]
    I["ResolveDefeat / EndPlay"] --> J["ABTBSiegeStage::ClearWeather"]
```

龙卷风路径：`TickWeather` 将空岛中心与安全内缩半径写入生成请求，`FWeatherPresentation` 初始化 Actor；Actor 每帧沿椭圆移动并施加有界风场。

```mermaid
flowchart LR
    A["ABTBSiegeStage::TickWeather"] --> B["FIslandBounds → FTornadoSpawn"]
    B --> C["FWeatherPresentation::Apply"] --> D["ABTBTornado::Initialize"]
    D --> E["ABTBTornado::Tick：椭圆路径 + WindHeightCm"]
```

[Meridian 天气验收](Docs/Migration/Results/2026-12-05-siege-weather.md) · [天气源码](Source/BTBRuntime/Private/Weather/WeatherDirector.cpp) · [攻城时钟](Source/BTBRuntime/Private/Siege/PhaseClock.cpp) · [天气测试](Source/BTBRuntime/Private/Weather/Tests/WeatherDirectorTest.cpp) · [时钟测试](Source/BTBRuntime/Private/Siege/Tests/PhaseClockTest.cpp) · [结果归档](Docs/Migration/Results/2026-12-03-weather-siege/index.md)

## P2 垂直切片验收轮

入口地图为 `L_FinchPreview`。UMG 主菜单提供构型库、画质预设、探索、Meridian 攻城、飞行试炼和建造工坊。飞行试炼保留 Esc 暂停、继续同一任务和 UMG 战斗 HUD。

主菜单的 [HandleDesignChanged](Source/BuiltToBreak/Private/UI/BTBMainMenuWidget.cpp) 把选中项的完整路径交给 [UBTBMenuDesignPreview::LoadDesign](Source/BuiltToBreak/Private/UI/BTBMenuDesignPreview.cpp)。选择探索显示载具，选择攻城显示基地，右侧确认出击。预览在独立 UViewport 按存档位置和旋转装配实例；更换 Data/Parts/Definitions 下部件 DataAsset 的 Mesh 后重新打开预览即可，发行版需要重新打包。未配置 Mesh 的部件使用网格占位。工坊按钮直接进入。读取失败时清除预览并禁用出击按钮。源码流程：

```mermaid
flowchart LR
    A["工坊 RotateSelected → Autosave"] --> B["ReturnToWorkshopEntry"]
    B --> C["SetDesignLibrary 扫描工坊文件"]
    C --> D["HandleDesignChanged 解析选中路径"]
    D --> E["LoadDesign → FDesignStore::Load"]
    E -->|成功| F["NativeTick → Assemble → PartArt::LoadMesh / FitMesh"]
    E -->|失败| G["清除预览 / 禁用出击"]
    F -->|开始探索| H["HandleLaunchClicked → OnLaunchRequested"]
    H -.->|委托| I["玩家控制器 → 探索关卡 → 载具装配"]
    J["SelectSiege → HandleBaseChanged"] --> K["RefreshPreview"] --> E
    F -->|开始攻城| L["HandleSiegeClicked → OnSiegeRequested"]
    M["SavePreferences → ApplyLanguage"] -.-> N["OnClose → RebuildWidget"] --> C
```

探索使用菜单选中的构型。WASD 飞行，Q/E 升降，Z/X 挖填，M 进入 Meridian，Esc 回主菜单。探索会话内地形改动跨流送保留，离开探索后重建地形。天气按探索时钟触发，回到探索时重新启动时钟。

Meridian Stage 的 `BaseDesignFile` 指向可编辑的布局文件。进场时 `DeployBaseDesign` 按构型创建模块和机库，复用地图布景与原模块饰面。敌方射线命中实体模块才扣耐久。模块损伤保留到下一波，核心模块损毁后判负。旧关卡预览可将该字段留空。正式地图可用 `-run=BTBBakeMeridian -UpdateBaseDesign` 写入默认构型入口。

菜单选中的 Design 用于部署守卫舰。HUD 显示价格、机库净空和占用状态，可点机库部署，也可用 D 自动选库或数字键指定库位。点 Start wave 或按 Space 开波，战败后 R 重试，N 进入探索，Esc 回主菜单。选 `SalvageFinch` 可用货舱和采集机，HUD 显示回收数量。工坊构型结算回原路径，随包构型复制到工坊构型库，副本名称带 `Siege`。写盘失败时显示操作原因并保持攻城会话。

按 Tab 或点 Next Ship 轮转观战盟友、敌舰和场地全景。V 切换自由镜头，WASD/QE 移动，右键拖动转向。焦点舰驾驶舱失效后自动回到全景。HUD 显示焦点舰、核心耐久和战斗时钟。波次完成时短暂显示 CLEAR，败北面板显示失败原因、已结算波次和重试入口。

```mermaid
flowchart LR
    A["Tab / Next Ship"] --> B["ABTBSiegeStage::CycleSpectatorTarget"]
    B --> C["APlayerController::SetViewTarget"]
    D["ABTBSiegeStage::Tick"] --> E["RestoreOverviewIfFocusLost"]
    E --> C
    D --> F["GetWaveClearAge / GetMatch"]
    F --> G["ABTBSiegeHUD::DrawWaveClear / DrawSiegeDefeat"]
```

[Stage](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp) · [HUD](Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp) · [运行证据](Docs/Migration/Results/2026-12-05-meridian-video-comparison.md)

Meridian 运行时用所选基地构型的地基生成有限浮空岛。关卡里的静态预览保留供编辑，运行时使用体素面和碰撞。种子、边缘留量、体素尺寸和深度可在 Stage 的 Island 分类中编辑。战间修复恢复地基范围内的体素。离开关卡销毁本次岛面。

```mermaid
flowchart LR
    A["ABTBSiegeStage::DeployBaseDesign"] --> B["ABTBSiegeIsland::Initialize"]
    C["载具爆炸 / 流星命中"] --> D["ABTBSiegeIsland::DamageSphere"]
    D --> E["FWorldSession::DamageSphere"]
    F["ABTBSiegeStage::RepairBase"] --> G["ABTBSiegeIsland::RepairGround"]
    B --> H["ABTBWorldColumnActor::BuildVoxelMesh"]
    E --> H
    G --> H
```

战间 `Repair` 按钮显示耐久损失和缺件折算的合计费用。修缮检查缺件空间，确认币额后在原位恢复模块。Stage 的 `StartingCoins` 和 `BaseRepairCoinsPerHealth` 可在详情面板调整，默认分别为 6000 和 0.03。

主菜单的 `SIEGE BASE` 与守卫舰构型独立。四个 Unity 示例随项目提供，工坊的 `BaseDesigns` 通过构型校验后也可选择。选择随 OpenLevel 参数传入 Stage，战败重试使用同一基地文件。探索按 M 首次进入攻城时使用地图默认的 Meridian。

### 正式入口与构型货舱往返

探索的 [UBTBSalvageSession](Source/BuiltToBreak/Private/Salvage/BTBSalvageSession.cpp) 绑定巡逻舰。部件的致命毁伤提交后可生成掉落，物理残骸到期时按当前位置转换其余部件。换模式时清除探索掉落与残骸。探索与 Meridian 共用掉落 Actor 和 HUD 信标。

探索按 P、Esc 或切攻城时调用 `SettleExplorationCargo`。工坊构型原位保存，随包构型先生成工坊副本。坏档会阻止模式切换并保持飞行现场。正式入口 PIE 注入坏档后修复文件，重试生成备份，攻城部署按构型部件 ID 恢复 19 枚金币。60 项 NullRHI 通过，日志 `Saved/Logs/CI-40e7e393-9bb4-4cf1-aa9c-c77e614125ec.log`。

探索返航命令把构型名称传给 `L_BuildWorkshop`。工坊从玩家库打开同名构型并以构型为中心聚焦。正式入口 PIE 验证带 Unicode 名称的原构型被重新打开，60 项 NullRHI 通过。日志 `Saved/Logs/CI-106b189c-41d9-4081-92b3-8b145879ab5e.log`。

探索驾驶舱被毁后，`ABTBWorldGameMode::Tick` 保留原构型引用、释放残骸并停止飞行控制。死亡面板支持 R 或重生按钮。它先保存空货舱，再打开同一构型的新探索会话。正式菜单 PIE 验证全部原模块恢复、三类货舱均为空，之后从同一文件部署攻城时金币仍为零。60 项 NullRHI 通过，日志 `Saved/Logs/CI-58d56051-fdf1-40ed-9ff2-5bb65726c35f.log`。

```mermaid
flowchart LR
    A["ABTBVehicle::FractureDestroyedParts"] --> B["OnPartDestroyed"]
    A --> C["SpawnDetachedFragment"]
    D["ReleaseDestroyedHull"] --> C
    C --> E["ABTBFragment::LifeSpanExpired"]
    E --> F["UBTBSalvageSession::ConvertModule"]
    B --> F
    F --> G["ConvertWreckBlock → ABTBLootDrop"]
    G --> H["ABTBSiegeHUD::DrawLootBeacons"]
```

探索启动与 Meridian 首次部署都调用 `UBTBSalvageSession::BindCarrier`。组件从已装配的构型恢复货舱，用原部件索引查询断裂后重建的供电节点。正式菜单 PIE 验证探索恢复 17 枚金币，吸附后为 19 枚，采集机额外送达 1 件特殊部件。同一轮 60 项 NullRHI 通过，日志为 `Saved/Logs/CI-7930e70f-d55f-4013-8658-1d815cac4d62.log`。每波归队和离开 Meridian 时，`SaveReturnCargo` 按原 ID 覆盖仍在船上的货舱快照，脱离船体的货舱以空仓写回。

`ABTBLootDrop` 在生成时缓存名称和数量，负责散落和网格悬浮。`DrawLootBeacons` 读取 Stage 的掉落视图，按投影和视线筛选后画分类信标。屏幕文字在掉落附近避让，放不下时保留信标。`run-p3-salvage.ps1 -Render` 使用 DX12 运行攻城回收夹具，并在掉落生成后捕获截图。

以下流程按源码推导。验收范围见 [工坊至返航验收记录](Docs/Migration/Gameplay-Parity-Next.md)。

```mermaid
flowchart TD
    A["Meridian HUD 部署 / 探索 SpawnPlayer"] --> B["UBTBSalvageSession::BindCarrier"]
    B --> C["FDesignStore::Load → FCargoHold::Restore"]
    C --> I["BeginWave → DestroyAttackerAt → SpawnWreckLoot"]
    I --> J["TickSalvage → 预留货位 → 供电后入仓"]
    J --> K["Tick：归队 → CompleteReturn"]
    K --> F
    D["N 返回探索或 Esc 返回菜单"] --> E["ABTBWorldGameMode::SettleSiegeCargo"]
    E --> F["ABTBSiegeStage::SaveReturnCargoNow → SaveReturnCargo"]
    F -->|波次写入成功| I
    F -->|离场写入成功| G["切换模式或返回菜单"]
    F -->|写入失败| H["显示原因并保留当前会话"]
    H -->|恢复存档后重试| D
    G -.->|从菜单重新选择同一构型| A
```

正式攻城通过 HUD 和键盘调用同一 Stage 接口。炮塔从可见目标提交供电请求，在固定步确认达到工作功率后开火。命中后画出光束和火花。驾驶舱失效后先处理回收，再由载具提交断裂，剩余船体作为 Chaos 刚体留在攻城场景。ABTBVehicle 在武器命中或物理接触伤害提交时统一触发爆炸音效和 10 米光环，世界批次在载具移除后继续播放效果。[攻城 HUD](Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp) · [Stage](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp) · [载具](Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)

```mermaid
flowchart LR
    A[主菜单] --> B["ABTBWorldGameMode::OpenFromMenu"]
    B --> C["StartSelectedMode"]
    C -->|探索| D["CreateExplorationWorld / Weather.StartExploration"]
    C -->|攻城| E["StartSiegeLoad / HandleSiegeLevelLoaded"]
    D -->|M| E
    E --> F["HUD 点击或键盘 → DeployDefender / BeginWave"]
    F --> H["UpdateDefenderAI → 可见目标 → 固定步供电 → ApplyWeaponHit"]
    H --> I["驾驶舱失效 → 载具爆炸反馈 → 攻城回收与 ReleaseDestroyedHull"]
    F --> G["SettleSiegeCargo"]
    G -->|N| D
    G -->|Esc| A
```

```text
Source/
├── BTBRuntime/                 # 纯逻辑：输入帧、AI、炮塔索敌、避障、结构支撑、簇构建、确定性、音频策略
├── BTBAudio/                   # 六总线、voice 限流、CombatIntensity 混音、48 kHz Sound Wave 音频库
└── BuiltToBreak/
    ├── Gameplay/               # Menu/Playing/Won/Lost、UMG 菜单/HUD、demo
    ├── Sim/                    # 载具统一输入、碰撞伤害、运行时断裂、碎片 Actor、避障适配
    ├── Bench/                  # 20 舰满编交火
    ├── Diag/                   # MemProbe、PerfCapture、VehicleDeterminism
    ├── Migration/              # load/cluster 基准
    └── UI/                     # ViewModel、路由、样式、UMG 控件
```

关键运行数据（2026-12-03，RTX 3070，1280×720 DX12）：20 舰 80 炮塔三次 60 秒，P95 10.666–10.724 ms、GPU 4.75–4.78 ms、显存 584.7–588.6 MB；1,129 部件大舰加载 34.52 ms；M10/M11 探针 16 簇/舰、三角面降 88.0%，决策保留原生 ISM；38 项 `BTB.*` 自动化成功。验收媒体（PNG/MP4）保存在 gitignored 的 `LocalArtifacts/P2/`；完整数据与命令见 [P2 验收归档](Docs/Migration/Results/2026-12-03-p2/index.md)，工具用法见 [Tools](Docs/Migration/Tools.md)。

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-engagement.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-load-test.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-cluster.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-tools.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-determinism.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-demo.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

本阶段尚未闭环：Unity 运行时逐项对照、正式资产流式/cook 包加载、P3 的 40 舰 L1 与音频预算、完整输入回放。状态和剩余项见 [P2 状态](Docs/Migration/P2-Status.md)。

编辑器 PIE 退出崩溃已修复：运行时 `USoundSubmix` 曾被音频设备加入 Root Set 且 Outer 是 PIE GameInstance，PIE 清理对 GameInstance 子对象调用 `MarkAsGarbage()` 时触发 `!IsRooted()`。Submix 现挂 transient package、用 `SetParentSubmix` 连接、在 `Deinitialize` 解除 Root；回归测试 `MigrationEditor.PIEExit` 验证 rooted 对象为 0 且 PIE 正常结束。见 [D-25](Docs/Migration/DecisionLog.md)。

## P3 攻城规则核心

P3 先落可自动化的规则层：比赛规则、波次导演、机库规则与双模式流。四者不持有 Actor、不加载关卡；世界层回填快照、执行生成/销毁与场景切换。

```text
Source/BTBRuntime/
├── Public/Siege/{SiegeMatch.h, WaveDirector.h, HangarRules.h}
├── Private/Siege/{SiegeMatch.cpp, WaveDirector.cpp, HangarRules.cpp}
├── Public/Sim/GameModeFlow.h
├── Private/Sim/GameModeFlow.cpp
└── Private/{Siege,Sim}/Tests/*.cpp
```

```mermaid
flowchart TD
    A["FSiegeMatch::BeginNextWave"] --> B["配额：first + (wave-1)×growth，封顶"]
    B --> C["FWaveDirector::BeginWave → 首舰延迟 5 s"]
    C --> D["Tick：先结算击毁/消失/孤舱，再按间隔生成"]
    D --> E["FAttackerSpawnRequest → 世界生成 → RegisterSpawned"]
    D --> F["FAttackerResolution → 世界销毁 Actor"]
    B --> G["清空配额与敌机 → 天气目标 → 清波奖励"]
    G --> H["EnableReturnSettlement ? Returning : Intermission"]
    H --> I["FPhaseClock 返航时限/停滞判定"]
    I --> J["CompleteReturn → 待结金币入账"]
    K["FHangarRules::ValidateHangars"] --> L["数量≤6、直立、净空≥3×2×3 m"]
    M["FindDeploymentSlot"] --> N["净空/占用/操作状态 → 选槽，不扣金币"]
    O["FGameModeFlow"] --> P["Building/Choosing/Loading/Exploring/Siege/Returning/Failed"]
```

[比赛规则](Source/BTBRuntime/Private/Siege/SiegeMatch.cpp) · [波次导演](Source/BTBRuntime/Private/Siege/WaveDirector.cpp) · [机库规则](Source/BTBRuntime/Private/Siege/HangarRules.cpp) · [模式流](Source/BTBRuntime/Private/Sim/GameModeFlow.cpp) · [状态](Docs/Migration/P3-Status.md) · [D-26](Docs/Migration/DecisionLog.md)

实测数据：Finch 装配包围盒 17.9×7.4×17.9 m；MeridianAirworks 的 4 个机库中 2 个重库（内空 20×10×30 m）可容 Finch、2 个升库（12×8×16 m）净空不足；20×10×24 机库外壳 372/309 瓦片、费用 9,280/8,020。波次第 3 波蜂群 8 艘、第 5 波精英 6 艘且击毁奖励 240；返航结算下 3,000 币 → 待结 470 → 返回后 3,470。

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

结果 42/42 `BTB.*` 成功（新增 `BTB.Siege.Match`、`BTB.Siege.WaveDirector`、`BTB.Siege.Hangar`、`BTB.Sim.GameModeFlow`），构建成功、0 Fail。原始清单见 [P3 规则核心归档](Docs/Migration/Results/2026-12-03-p3-rules/index.md)。

### 运行时攻城切片

`ABTBSiegeStage` 把规则接进真实世界：按 Meridian 夹具摆 4 个灰盒泊位与核心，`FindDeploymentSlot` 选槽后生成 Finch 并扣费；`FWaveDirector` 在 130 m 环带生成真实 Chaos 敌舰，`FFleetPilot` 追踪核心；清波 2 s 后返航结算，核心血量归零判负。

```text
Source/BuiltToBreak/
├── Public/Siege/{BTBSiegeStage.h, BTBSiegeGameMode.h}
└── Private/Siege/{BTBSiegeStage.cpp, BTBSiegeGameMode.cpp}
```

```powershell
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

冒烟实测：4 机库/2 可用，槽 0/2 各部署一艘 Finch（475/舰），升库槽 1 以净空拒绝且余额不变；第 1 波 2 艘敌舰在 1.0/2.0 s 生成并被真实武器伤害击毁；返航待结 590，结算后 2,640 且只结算一次；第 2 波核心归零判 `Defeat`，全程 4.17 s。报告见 [siege-smoke.json](Docs/Migration/Results/2026-12-03-p3-rules/siege-smoke.json)。

尚未闭环：正式机库外壳/滑门/改造与返航飞行航线、Meridian 正式关卡与 Additive 模式切换、Unity 运行时逐项对照，以及 40 舰/音频预算/M9/Soak/Trend。P3 出口未签，详见 [P3 状态](Docs/Migration/P3-Status.md)。

Meridian 空机库旁的箭头可切换适配构型，点击机库预览，再按 Enter 或点击 Deploy ship 购买。带回收的正式攻城先部署菜单所选货舱载具。换型入口随后开放给空机库，结算仍由首舰负责。

```mermaid
flowchart LR
    A["ABTBSiegeHUD::NotifyHitBoxClick"] --> B["CycleHangarDesign"]
    A --> C["DeployDefender"]
    B --> D["HangarFitsBlueprint"]
    C --> E["SpawnShip / TrySpend"]
```

Meridian 的攻城观察面板在归队时显示独立的 60 秒返航时限和 15 秒位移检查。时钟只跟踪尚未入库的存活守卫，搁浅或超时会腾出其泊位，正常返航继续结算。

Meridian 在部署和战间显示敌舰选择。工坊 EnemyDesigns 里有合法舰型时使用这批构型，空库使用打包的 Finch、Pike、Manta。默认构型的 JSON 来自 Unity 固定提交 a07efb538dd96963cad2bf084ca840326cdeeade 中 Combat.asset 引用的 WorldBlueprints/Enemies。三艘分别有 95、120、116 块，精英波选 Pike。常规波可随机或指定舰型，同一时间最多出现 4 艘敌舰。

Meridian 交战中单击出库盟友接管飞行。WASD 平移，Q/E 调高和降低高度，Shift 刹车，空格切换悬浮，炮塔继续自动瞄准。Tab、驾驶舱毁坏或自动返航交还驾驶权时，自由相机从当前画面接手并停在原地，玩家可再次主动移动镜头。普通观战仍可循环目标。

可按机库数字键切换预览位置。预览期间滑门打开，Backspace 或 Cancel 退出。D 可快速购买并自动分配泊位。

战间选择已停泊的备用舰可预览换购。旧舰按原价扣除耐久修理报价后折抵，确认成功时更新原泊位。绑定探索存档的主回收舰保留独立泊位。

攻城 Canvas 名牌按 0.1 秒刷新阵营、舰体与驾驶舱耐久以及遮挡，逐帧投影到视口并避让其他名牌和攻城面板。近距离及关注舰显示数值，摧毁后立刻隐藏。

攻城战报来自 WaveDirector 接受的击杀结算，每条保留五秒。守卫致命命中记录其舰型，其他来源只显示被击毁的敌舰和待结奖励。宽屏右侧最多显示五条，并为舰船名牌保留排除区。

探索和攻城共用 [F1 推进器面板](Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp)，页签依次为 Hover、Main、Universal。探索读取当前玩家舰，攻城跟随焦点舰。面板以 0.1 秒间隔从 `GatherThrusterReadings` 取实际推力与供电比例。探索打开面板即释放指针，按 F1 或 Esc 关闭。松键后主推和通用推进沿最后输入方向按共享 2.5/s 油门率衰减。玩家非制动方向由相机相对输入决定，AI 仍用速度误差导引。`StepPropulsion` 更新实际施力和供电；[通用喷口的表现更新](Source/BuiltToBreak/Private/Sim/Presentation/BTBUniversalThrusterVisual.cpp)每帧转向，底座固定，双喷焰跟随喷口骨骼并使用实际推力决定长度；两种悬浮部件的 [共用网格与朝向](Source/BuiltToBreak/Private/Build/PartArt.cpp)也用于工坊预览。

攻城的 F2 抽屉启用供电范围、连接线路、方块状态和飞行路线。覆盖盒与线路读取 `UBTBSimulationSubsystem` 的实时节点、分配状态和网络拓扑。受损方块读取舰体耐久，断连读取当前连接图，返航引导线与泊位控制共用目标点。开关可在关闭抽屉后继续显示，同屏可按阵营过滤。P3 DX12 冒烟可加 `-CaptureDiagnostics`。

按功能美术目录、推进器惯性、F1/F2 同层与残骸烟迹见 [美术与推进](Docs/Art-Gameplay-Organization.md)。


## 激光端点与长期运行诊断

激光表现、真实资产制作入口、资源上限和源码函数图见 [游戏特效](Docs/GameVFX.md#激光命中端与资源边界2026-12-12)。`BTB.Sim.FragmentGcRefit` 重复 20 次断裂→碎片销毁→强制 GC→维修，覆盖此前 616 秒崩溃堆栈中的 `GetDockRefitQuote`。载具和机库壳的碎片列表保存弱引用，并在新碎片产生时剔除失效项；完整载具存活不会阻止废弃碎片回收。

[BTBMemProbeSubsystem](Source/BuiltToBreak/Private/Diag/BTBMemProbeSubsystem.cpp) 的 `objectCount` 现在是分配槽数减空闲槽数，而非历史槽位高水位；每 30 行追加 CSV 后清空缓冲，不在内存中永久保留采样历史。`BTB.VFX.PieGcSoak -BTBVfxSoakSeconds=900` 提供带真实渲染的 PIE/GC/特效负载；进程内存包含编辑器、资产缓存和渲染资源，应结合暖机后趋势、活动特效排空和 GC 判断，不能只用峰值判定泄漏。`-BTBVfxCapture` 的抓帧与 `-BTBSmokeCapture` 的烟迹样帧写到 `LocalArtifacts/v4-work/vfx/`；`-BTBVfxShowFlashes` 仅在诊断测试里临时打开枪口/命中光开关，不改变 DataAsset。


### 残骸清场、返航收尾与预览输入（2026-12-12）

新增落地烟迹与可编辑消散材质的规格、目录、生命周期图见 [GameVFX](Docs/GameVFX.md#残骸落地烟迹与清场消散2026-12-12)。专项验收见 [报告](Docs/Migration/Results/2026-12-12-debris-recovery-preview.md)。

- `Private/Salvage/BTBSalvageSession.cpp`：`AreBotsIdle` 只为仍有采集器和容量的特殊战利品等待；停在舱内的失电采集器不会阻塞结算。载具组装在 `BTBVehicle.cpp` 为采集容器设置 `bTrackAvailability`，只查询潜在供电，不制造空闲耗电。`FinishRecovery` 保留入舱货物，释放未交付货物/预留，采集器归舱并暂停扫描；下一波 `ResumeCollection`。
- `Private/Siege/BTBSiegeStage.cpp`：Returning 每帧推进航线，独立于采集宽限期；全局返航时限同时约束卡住的采集器。`Match.CompleteReturn` 仍是唯一奖励结算入口。
- `Private/Siege/UI/BTBSiegeHUD.{h,cpp}` 与 `Private/Siege/BTBSiegeInput.h`：HUD 单击设置持续到按键释放的消费标记；Close 改变相机和命中框后，共享场景输入仍拒绝同次按压。
- 新回归入口 `Private/Siege/Tests/BTBSiegeRecoveryDeadlineTest.cpp` 经正式 Meridian 菜单进入，制造卡住的空中采集器，等舰船归舱，再推进真实返航时钟到截止，检查单次结算、存档及已存货物。

```mermaid
flowchart TD
    Returning["Stage::Tick Returning"] --> Routes["TickRecoveryClock + UpdateHangarRoutes"]
    Routes --> Deadline{"总时限到达?"}
    Deadline -->|是| Finish["Salvage::FinishRecovery · 释放未交付/保留已存货"]
    Deadline -->|否| Idle["AreBotsIdle · 活采集器/潜在供电/货舱/战利品"]
    Finish --> Gate["宽限到期 + 舰船归舱 + 采集结束"]
    Idle --> Gate
    Gate --> Reward["Match::CompleteReturn · 仅一次"]
    Reward --> Save["SaveReturnCargoNow → RepairFleetBetweenWaves"]
    Save --> Next["BeginWave → ResumeCollection"]
    HUD["NotifyHitBoxClick Close"] --> Latch["消费左键直到释放"]
    Latch --> Cancel["CancelHangarPreview 恢复镜头"]
    Latch --> Input["ReadBTBSiegeActions 跳过同次场景选择"]
```

### Z 轴烟迹与机库物理破坏（2026-12-12）

[烟迹](Source/BuiltToBreak/Private/VFX/BTBDebrisSmoke.cpp) 在 V3 用世界 Z 轴点速度绝对值映射发射率，不设发射器寿命，不因首次触地永久移除；单团保留淡出寿命并共享有界预算。2026-12-15 起改为按点速度大小映射（水平/竖直/斜向均发烟），并增厚、增加逐团随机深浅，见[游戏特效](Docs/GameVFX.md#烟迹全向速度增厚与枪口命中跟踪2026-12-15)。

[机库](Source/BuiltToBreak/Private/Siege/Hangars/BTBSiegeHangar.cpp) 只负责布局、编辑预览和门。部署时 AppendShellModules 把砖块展开为普通 Base 模块，再由同一个 ABTBStructureActor 建立连接图；关卡旧预览组件保留序列化身份，但不再参与运行时碰撞、耐久或支撑计算。基地与机库共用金属材料属性、逐模块物理碰撞、维修报价、碎片及 F2 状态查询。

[共享结构体](Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp) 在 Chaos 回调后下一 Tick 扣耐久，安全速度默认 200 cm/s、伤害系数 0.1/J，可在 Details 调节。Vehicle、Building、Base 的爆炸断裂均调用 ShouldSeparatePart：使用爆炸源半径和 DisconnectProbability，按模块中心逐块采样，命中后切断该块所有连接。普通区域伤害不隐含强制断裂。建筑/基地保留地基支撑分组；载具仍使用驾驶舱/主组策略。

以下为源码推导，非运行轨迹：

```mermaid
flowchart TD
    Deploy["Stage::DeployBaseDesign / ReadBaseLayout"] --> Expand["Hangar::AppendShellModules → Base::AddModule"]
    Expand --> Graph["Base::ConfigureSupport · 同一个连接图"]
    Contact["Chaos: Module.OnComponentHit"] -.-> Deferred["HandleModuleCollision → 下一 Tick ApplyModuleDamage"]
    Blast["Vehicle/Structure 爆炸源"] --> Dispatch["ApplyEnvironmentBlast · 传递源 Explosion"]
    Dispatch --> Fracture["Base/Building::ApplyModuleBlast → ShouldSeparatePart"]
    Deferred --> Support["Structure::RefreshSupport · 地基支撑"]
    Fracture --> Support
    Support --> Debris["SpawnDebris → 烟迹 / 消散"]
    State["Structure::GetLiveModuleCondition"] --> HUD["共享 F2 图标"]
    Repair["Stage::RepairBase"] --> Restore["Structure::RestoreModules · 耐久/连接/碎片"]
```

源码入口：[环境爆炸分发](Source/BuiltToBreak/Private/Gameplay/BTBEnvironmentBlast.cpp)、[探索建筑](Source/BuiltToBreak/Private/World/BTBWorldBuildings.cpp)、[共同断裂规则](Source/BTBRuntime/Public/Combat/ExplosionSeparation.h)、[载具爆炸](Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)。

回归入口 BTB.Editor.UnifiedStructure 验证普通 Base 砖支撑整座机库、跨边界拆除和修复，并以 Building 消费者验证同一规则；BTB.Editor.HangarEnvironmentDamage 经正式 Meridian 入口验证状态图标、概率断裂、真实落石和正式陨石。[专项记录](Docs/Migration/Results/2026-12-12-unified-base-hangar.md)。

### V4 烟迹全向速度、增厚与枪口/命中跟踪（2026-12-15）

[烟迹](Source/BuiltToBreak/Private/VFX/BTBDebrisSmoke.cpp) 按点速度大小 70–800 cm/s 映射发射率，`DA_GameVFX` 当前 100 团/秒、直径 400 cm、寿命 1.8 秒、预算 2048；每个烟团生成时在 0.65–1.25 随机深浅，写入共享 ISM 自定义数据 1，`M_DebrisSmoke` 用 `SmokeColor × PerInstanceCustomData[1]` 输出自发光。`BTBBakeGameVfx` 仅迁移库存值 50→100、200→400、激光池 64→256，并一次性升级只读淡出的旧材质；手工参数、材质节点与开关不覆盖。

[BTBWorldVfx](Source/BuiltToBreak/Private/VFX/BTBWorldVfx.cpp) 改为可 Tick 子系统：`LaserMuzzle`/`CannonMuzzle` 爆发在 `MuzzleEffectBudget=128` 的有界池内独占池化组件，每帧跟随 `TryGetTurretMuzzles` 的真实炮口（座舱起点跟随船体局部位姿）；`IsComplete`、2 秒上限、关闭 `bShowMuzzleEffects` 或 `Deinitialize` 时归还。`FTurretFire` 与试炼射击传入射手；结构炮塔仍以 `Shooter=nullptr + 稳定 Mount` 调用 `PlayLaser`，共享 256 槽激光池。命中接触与 8 火花继续按 `FHitResult` 表面局部空间跟踪，隐藏时也刷新组件位姿，目标销毁后 45 ms 内消退。

本构建 `bShowMuzzleEffects=false`、`bShowHitEffects=false`，光束/尾迹/维修束/爆炸保持显示。2026-12-15 DX12 验证：`BTB.VFX.DebrisSmoke`、`BTB.VFX.LaserEndpoints`、`BTB.VFX.DebrisDissolve`、`BTB.Sim.TurretFire` 4/4 Success，`BTB.Editor.BurstLifetime` PIE Success，`BTB.VFX.PieGcSoak` 8 秒两次 Success；`DA_GameVFX` 与 `M_DebrisSmoke` 烘焙回读 40 项通过，重复烘焙无写盘、手工值不被覆盖。复跑需独占编辑器：与另一 DX12 编辑器并行时 PIE 游戏时间落后墙钟，排空断言会误报。规格、制作源与证据见[游戏特效](Docs/GameVFX.md#烟迹全向速度增厚与枪口命中跟踪2026-12-15)及 `LocalArtifacts/v4-work/vfx/RESULTS.md`。

### V4 攻城 CLEAR、预览镜头与指针高亮（2026-12-15）

[CLEAR 横幅](Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp) 不再使用背景框：按 `Canvas->SizeY` 的 13.5% 拟合字高（最宽 70% 画布，长翻译不溢出），1.28→1.0 回弹、0.12 秒淡入到全亮、末 0.55 秒淡出并上浮，配柔光与顶部/底部强调线，加一层深色柔和衬底保证亮天空下可读；`SiegeHUD.Clear` 中文修正为“肃清”。纯规则在 [BTBSiegeHudAnimation.h](Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHudAnimation.h)，由 `BTB.UI.WaveClear` 验证 1280×720、1600×977、3200×2000；实机画面见 [V4 记录](Docs/Migration/Results/2026-12-15-v4-siege-ui/index.md)。

[主菜单预览](Source/BuiltToBreak/Private/UI/BTBMenuDesignPreview.cpp) 在预览间隙（左模式栏 370 与右选择列 440 之间）内按实际包围盒（含机库壳体）自适应取景，从 Design 上方环绕俯瞰：俯仰 −52°±3.5°，偏航 135°+3°/s，整个 Design 不裁切；布局常量与取景数学在 [BTBMenuPreviewMath.h](Source/BuiltToBreak/Private/UI/BTBMenuPreviewMath.h)。运行 `-BTBShot=Menu` / `-BTBShot=SiegeMenu` 可在 1280×720 与 1600×977 复现；`-BTBChinese` 生成中文界面。

鼠标与高亮：打包版 `8a4c363` 的 HUD 悬停用原始 `GetMousePosition` 与 Canvas 比框，而点击走 AHUD；当前 HUD 的悬停与点击都使用同一个 AHUD `HitBoxesOver`/`AddHitBox` 视口像素空间，`BTB.UI.HudPointer` 在 1600×977 与 1280×720 PIE 窗口下验证光标、`GetHitBoxAtCoordinates`、悬停集合与点击一致（窗口边框会把 1600×977 裁成 1594×973）。可复现的高亮错位来自工坊库：悬停另一行只切换预览、`SetSelected` 仍停在已加载行，且 `Tint` 被忽略；现在高亮跟随悬停预览行，已加载行保留强调边框、文字与圆点，移开后恢复；主菜单模式悬停只位移文字，不再移动按钮命中区（整块按钮右移 12 px 会让高亮条偏离光标）。实机验证见 `BTB.UI.MenuLibraryPointer`（真实 Slate 点击/悬停）与 `BTB.UI.HudPointer`。注意 HUD 仍以物理像素绘制，小号固定像素文字在 200% DPI 下显示为逻辑尺寸的一半；CLEAR 已按画布高度缩放，不受影响。

### V4 返航避障、结构与设计示例（2026-12-15）

[返航路由](Source/BuiltToBreak/Private/Siege/BTBSiegeRecoveryRoute.cpp) 从真实世界碰撞包围盒取障碍：安全巡航高度 = 扫掠走廊内最高障碍顶 + 船体底部偏移 + 150 cm + 每船 16 m 分层；爬升 → 水平（直线或 2D 网格绕行其他船、泊位进近柱与计划航段）→ 在 Approach 或进近侧/外扩/侧向 gate 下降 → Approach，再交给原 5 cm 进近/泊位对准；起点被遮时走 3D 逃逸，下降段用真实部件 Hull 再校验，空 AABB 角落不再误拒有效下降。`BTBSiegeRecovery.cpp` 以 3 秒无进展看门狗重规划（2 秒节流），仅在确实无解时回退旧直线巡航；`BTB.Editor.SiegeRecoveryAvoidance` 在 Citadel 前湾布置 60 m 阻挡塔 + 进近柱上方悬挑，验证 4 航点、6545 cm 巡航、900 cm 内移 gate、无 stalled/abort/assist、正常停泊与结算。

[攻城岛](Source/BuiltToBreak/Private/Siege/BTBSiegeIsland.cpp) 的平坦台地从基础外扩 8 m 增至 24 m，覆盖 V4 前机库门外的 16 m 进近点与大型船体，避免 +2 m 边缘地形卡住 Finch/SalvageFinch/Atlas 的出击与返航；陨石/爆炸坑改在整个可玩岛面登记与修复。攻击机现在在基地最高点上方 18 m 巡航（`AttackerCruiseHeightCm`），70 m 环绕不再贴在机库门口挡住出击。脚本化烟测/测试用 `BaseWeaponDamage=0` 同时关闭结构炮塔；`-BTBSiegeSmoke` 用 `ForceLaunchForSmoke` 把两艘防守舰摆到发射位，仅用于短烟测的 CLEAR/返还/经济链路，常规出击仍走完整机库通道。

[结构炮塔](Source/BuiltToBreak/Private/Siege/BTBStructureEmplacements.cpp) 与载具共用 `FBTBTurretWeapon` 与 `UBTBWorldVfx::PlayLaser`（真实命中 `FHitResult`）：建筑/基地统一由 `ABTBStructureActor::ServiceModules` 驱动，基地为友军青色、敌对建筑为橙红；六座建筑各 50–66 门、三座基地各 192 门，全部 9 个示例在 `BTB.Editor.StructureEmplacementExamples` 注册完整。探索流送建筑（含无驻军示例）全部参与防御，`BTB.Editor.ExplorationBuildingDefense` 用 Dry Dock 验证玩家被实际炮击。`RefreshGrid` 改为 O(nodes+bays)，维修供电请求最多每帧重建一次；维修机器人用缓存受损模块集（`FindRepairTarget`），避免每帧全量扫描。结构命中判定与载具一致，忽略自身结构，因此悬挑正下方的炮塔可能隔着自己的结构开火。

设计示例由 `Tools/Design/demo_buildings.py` / `demo_bases.py` 生成并可重复运行，设计说明在 [Buildings-Design.md](Tools/Design/Buildings-Design.md) 与 [Bases-Design.md](Tools/Design/Bases-Design.md)，指标与验证见 [V4 记录](Docs/Migration/Results/2026-12-15-v4-siege-ui/index.md)。建造/基地的 `BTBMigrateDesign` 回读、攻防与资源验证分别由 `BTB.Editor.DemoDesignRequirements`、`BTB.Editor.StructureEmplacementExamples`、`BTB.Editor.StructureEmplacementDefense/Pool`、`BTB.Editor.DemoServices` 与 `BTB.Editor.WorldEntry` 覆盖。

## 音频制作与运行入口

```text
Source/BTBAudio/
├── Public/BTBAudioTypes.h          # 稳定事件 ID 和场景
└── Private/
    ├── BTBAudioBank.cpp            # 解析 S_ 资源名
    ├── BTBAudioSubsystem.cpp       # 播放、限流、场景切换与增益
    └── Tests/BTBAudioTest.cpp      # 重载和声道/循环检查
```

[音频子系统](Source/BTBAudio/Private/BTBAudioSubsystem.cpp)读取[音库](Source/BTBAudio/Private/BTBAudioBank.cpp)。
[围城](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)和[探索](Source/BuiltToBreak/Private/Gameplay/BTBWorldGameMode.cpp)使用船体速度（cm/s）。相同循环保留播放位置；不再使用的层淡出。总音量和分类增益只在组件上乘一次。

```mermaid
flowchart LR
    Initialize --> LoadWave
    Tick["GameMode / SiegeStage Tick"] --> SetScene
    SetScene --> SetCombatIntensity --> ApplyBusGains
    SetScene --> PlaySfx
    Notify --> PlaySfx --> Request["FVoiceLimiter::Request"]
    Request -->|许可| Spawn["SpawnSound2D / SpawnSoundAtLocation"]
    Request -->|超限| Drop["拒绝或虚拟化"]
    Spawn -.播放结束.-> Cleanup["UBTBAudioSubsystem::Tick"] --> Release
    Deinitialize --> StopAll --> Release
```

Win64 / UE 5.9：运行 `python Tools/Audio/render.py`（numpy、scipy、soundfile），从桌面 GreatSFX 读取原素材，重建 BuiltToBreak 子目录同名 WAV 和 [清单](Tools/Audio/bank.json)。固定种子 61469031；48 kHz PCM16，音乐为立体声，其余单声道。循环区间为完整文件，清单记录帧数、峰值和 RMS（dBFS）。original 为脚本合成，其余五个源文件为用户本地素材，未附可核实的再分发许可。重做前保留手调母带。

用 UnrealEditor-Cmd 加项目路径及 `-EnablePlugins=PythonScriptPlugin -run=pythonscript -script=<绝对路径>/Tools/Audio/import_bank.py -unattended -nullrhi -SCCProvider=None` 重导同名资源。可在 /Game/BTB/Art/Audio 试听和调整 Sound Wave；改名须同步音库。验证：BTB.Audio、BTB.Editor.PauseMenu、Tools/Migration/run-p3-audio.ps1。人工复核菜单、工坊、试飞、探索、围城切换与静音，检查 Cook 后的循环接缝。

空间音效：近场 4 米，命中和地形编辑至 160 米，开火至 300 米，爆炸至 500 米。18 米后逐步滤除高频。环境爆炸由 [ApplyEnvironmentBlast](Source/BuiltToBreak/Private/Gameplay/BTBEnvironmentBlast.cpp) 随 bPlayEffect 触发，叠加时按当前爆炸声部数的平方根降低新声部增益。可用 BTB_AUDIO_ONLY 环境变量指定空格分隔的 S_ 资产名，仅重导指定母带。

### Siege 陨石雨与结构调试

[Structure Debug 图层、算法流程及六机库压力测试](Docs/Structure-Debug.md)。受损组现在按剩余实体重新合并，修复与损毁共用 FlushStructureChanges。

建筑、Vehicle 和载具碎片共用 [BrickPacking](Source/BuiltToBreak/Private/Build/BrickPacking.h) 压缩规则方块的显示网格。用 BTB.Editor.StructureMeshRuns 验证开洞与修复，用 BTB.Sim.Vehicle、BTB.Sim.Fracture 和 BTB.Editor.DemoFleet 检查载具。

### V6 Siege 大型基地（2026-12-17）

[部署](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)保留每块砖的 Design 索引、耐久和显示槽。[碰撞合并](Source/BuiltToBreak/Private/Siege/BTBStructureCollision.cpp)沿三个轴依次合并完整共面的相邻方块，每组最多 64 块。核心与不符合网格条件的组件独立。Harbor、Citadel、Crown 初始碰撞体分别为 998、1062、1204 个。组件仍随砖数分配，离散布局的合并率较低。

```mermaid
flowchart TD
    A[DeployBaseDesign] --> B[BuildBaseCollision]
    B --> C[ResolveModuleHit]
    C --> D[ApplyModuleDamage]
    E[ApplyModuleBlast 按 8 米分区筛选] --> D
    D --> F[SetModulePresent 拆开受损组]
    D --> G[MarkBrokenModule]
    G --> H[RefreshSupport 从断边端点查找锚点]
    I[RestoreModules] --> J[SetPacked 恢复合并碰撞]
```

[支撑检查](Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp)与 Vehicle 共用[分区连通图](Source/BTBRuntime/Private/Assembly/ChunkConnectivity.cpp)。岛屿移除地形格后通过反向索引定位支撑点，遇到有效地基即可停止。大面积坍塌仍需遍历脱落模块。用 `btb.StructureDebug 8` 查看基地连通图，详见[算法与调试](Docs/Structure-Debug.md)。[自动飞行](Source/BuiltToBreak/Private/Sim/BTBAutonomousFlight.cpp)在搜索前用船体包围盒检查终点，避免在目标被占用时反复扫掠同一堵墙。

离屏 PIE 运行 `BTB.Editor.SiegeCrownFrameTime`，Crown 的 3、4、6、5 号机库部署 Swift，开战采样 45 秒。DX12 单次对比的 P50 / P95 / P99 从 18.90 / 65.67 / 77.91 ms 降到 16.70 / 19.31 / 21.67 ms，最大值仍为 541.42 ms。测试输出分位数，不设置硬件通用阈值。用 `SiegeAutonomousLaunch` 单独检查出舱后自主位移，`SiegeSceneHangar` 和 `WorldEntry` 检查命中与修复后的射线定位。

### V5 示例模块去大件（2026-12-17）

六座 Building 与三座 Base 的 V4 构型保持不变，但示例 JSON 不再写入任何边长 ≥3 m 的大件（`Armor*`、`Structure_*`）。[demo_design.py](Tools/Design/demo_design.py) 的 `Design.add` 会把每个 canonical 大件在**原旋转局部盒**内精确铺成 `1x1x1` / `2x1x1` / `2x2x1` / `2x2x2` 定义砖（对应 `Content/BTB/Data/Parts/Definitions` 的 `DA_Part_*`；`Armor*`/`Structure_*` 只作为生成器的造型源尺寸），并校验所有非机库边 ≤2 m、每个 Part 都有对应 `DA_Part_<name>.uasset`；`Hangar` 仍为 `DA_Part_Hangar` 的功能实例，保留已确认的机库尺寸。体积、包围盒、高度、基础、供电、炮塔/机器人/仓库、驻军与净空不变。

模块数因此上升：建筑 2377 / 1677 / 3259 / 1724 / 2199 / 1549；基地 blocks 18858 / 22063 / 27215，含机库壳体运行模块 **21016 / 25415 / 32259**（V4 为 3735 / 5115 / 7069）。`DemoDesignRequirements` 的部署预算上限改为 35,000，`WorldEntry` 的 Harbor 期望改为 18856+2160=21016；`DemoDesignRequirements` 仍校验原有 192 炮塔/168 维修/168 采集/26 发电/49 中继、≥55 % 非机库体积、机库与核心覆盖等指标。生成器、设计说明与完整证据见 [Buildings-Design.md](Tools/Design/Buildings-Design.md)、[Bases-Design.md](Tools/Design/Bases-Design.md) 与 [V5 记录](Docs/Migration/Results/2026-12-17-v5-small-bricks/index.md)。

V5 运行修复保留每块砖的碰撞、损毁和修复索引。离屏 PIE 中 Citadel 从地图加载完成到基地部署约 3.1–3.4 s，流送关卡注销组件约 0.1 s。时间不含编辑器启动，仍会随硬件和负载变化。

- [部署和卸载](Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp) 走 AddModule → RegisterComponent 和 UnregisterAllComponents。UE Water 在每次创建或销毁物理状态时查询浮力组件。仅在确认全是场景组件的操作期间，FindComponentByClass 可直接排除无关类型，避免每块砖扫描全楼。BuildModuleVisualBatches 填完实例再注册批次。
- ConfigureSupport → [FBlockGraph::Build](Source/BTBRuntime/Private/Design/DesignTopology.cpp) 按包围盒 X 区间筛选，再按原有顺序检查三维交叠及 Connector。反向接点按部件对去重。
- [出舱](Source/BuiltToBreak/Private/Siege/BTBSiegeRecovery.cpp) → 下一帧 [UpdateDefenderAI](Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp) → [ApplyAutonomousFlight](Source/BuiltToBreak/Private/Sim/BTBAutonomousFlight.cpp)。静态几何由船体扫掠检测，交通感知只查 WorldDynamic 和 PhysicsBody。旧逻辑把两万多块静态砖计入 8192 上限，使双方 AI 持续刹车。手动驾驶和禁用 AI 的返航测试无法暴露它。用 BTB.Editor.SiegeAutonomousLaunch 检查真实波次出舱后无人接管水平飞行 10 m，同时跑 BTB.Editor.FlightPerception、BTB.Design.Topology、BTB.Editor.SiegeSceneHangar、BTB.Editor.SiegeRecoveryAvoidance 和 BTB.Editor.WorldEntry。

CLEAR 清晰度（同日追加）：大号 CLEAR 不再用 `GEngine->GetMediumFont()` 的小位图图集放大 8 倍，而是由 `ABTBSiegeHUD` 持有一个运行时缓存的 `UFont`（`FontCacheType=Runtime`），挂上 `BTB::UI::Family()` 的 NotoSansSC-Bold，用 `FSlateFontMeasure` 拟合可见字高 13.5% 画布（行盒 ÷0.66）、宽度 ≤70%；`FCanvasTextItem` 按最终像素大小光栅化，回弹仅缩放文字项；去掉缩放光晕副本，改为 8 方向 2–4 px 深色描边 + 短投影。`BTB.UI.WaveClear` 仍通过，1600×977 截图见 [V5 记录](Docs/Migration/Results/2026-12-17-v5-small-bricks/index.md)。

返航阈值：慢帧下 5 cm / 0.5° 的 approach→dock 判定会让船在进近柱 8 cm 误差处悬停至 stalled 被拆；`BTBSiegeRecovery.cpp` 放宽为进近 25 cm / 30 cm/s / 2°、泊位 20 cm / 30 cm/s / 2°（仍为动力返航、无辅助），`WorldEntry` 两波、`SiegeRecoveryAvoidance/Deadline` 均通过。
