# 探索场景

从正式菜单选择构型，点击 Launch。也可在 UE Editor 打开 `/Game/BTB/Maps/L_Exploration` 后直接 PIE，默认载入 Finch。WASD 飞行，Q/E 升降，Z/X 挖填，按住右键拖动环绕，滚轮缩放。M 切换到 Meridian 攻城，攻城时按 N 返回探索，Esc 返回主菜单。

飞行时按住任一 Alt 显示光标，光标限制在游戏视口内。第三人称镜头保持当前朝向并继续跟随载具，滚轮仍可缩放。此时隐藏准星并暂停左键开火。松开最后一个 Alt 后，光标重新捕获，恢复右键环绕。在光标释放期间按下的左键需先松开，再次按下才开火。

## 编辑与生成

- 播放入口 `L_Exploration` 的 World Settings 使用 `BTBWorldGameMode`。
- 探索优先使用工坊中有效的 Building Designs。如果没有有效构型，就从随项目打包的 `Docs/Migration/Fixtures/ExplorationBuildings` 读取内置建筑，不向玩家库写入文件。要编辑内置建筑，可在工坊复制样例后再修改。
- 在 Content Browser 打开 `L_ExplorationOutpost` 编辑地形 Stage、日照、雾、场景布置。中继站和维护平台各有独立 Actor，可在 Details 中调整各 ISM 组件的实例。地形材质在 Stage 上设置，材质资产位于 `/Game/BTB/World/Outpost/Materials`。
- 关卡使用 2 m 体素。中继站与维护平台由 UE Engine BasicShapes 和项目自制材质搭建，按 20–60 m 载具的第三人称距离设计，使用静态实例批次和无碰撞远地面。两处设施是飞行地标，可破坏地形仍提供实体碰撞。源布局、调色、种子和灯光参数在 [ExplorationOutpost.cpp](../../Source/BuiltToBreak/Private/World/Editor/ExplorationOutpost.cpp)。没有引入第三方下载。
- 出生点前方有三座航标。两座框出航道，第三座引向左侧维护平台。在 `04 | Maintenance Approach Markers` Actor 下可调整底座与立柱、面板、信号灯三个无碰撞实例组。
- 八角信号壳可在静态网格编辑器打开 `SM_OutpostSignalHousing`。旧地图可用 `BTBBakeExploration -UpgradeSignalHousings` 更新基础立方体信号壳，保留航标位置和自定义网格。
- [基础资产规格](AssetSpec-Outpost.md) 记录当前灰盒资产预算、许可边界与正式网格导入门槛。
- 使用当前工程的 [UE 构建命令](P0-Runbook.md) 后可烘焙关卡。现有包保留为可继续编辑的源资产。要生成预览副本，给 `-Host` 与 `-Scene` 分别传入未占用的包路径，直接打开输出的场景包检查。

```powershell
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
& $editor (Resolve-Path BuiltToBreak.uproject).Path -run=BTBBakeExploration -unattended -nullrhi
# 仅在已有场景缺少航标时补齐，保留手工布置
& $editor (Resolve-Path BuiltToBreak.uproject).Path -run=BTBBakeExploration -AddApproachMarkers -unattended -nullrhi
```

## 运行路径

```text
Source/
├── BuiltToBreak/
│   ├── Private/Gameplay/BTBWorldGameMode.cpp
│   ├── Private/Gameplay/BTBWorldPlayerController.cpp
│   └── Private/World/
│       ├── BTBWorldStage.cpp
│       ├── BTBWorldColumnActor.cpp
│       ├── Terrain/DistanceTerrain.cpp
│       └── Editor/
│           ├── BTBBakeExplorationCommandlet.cpp
│           ├── ExplorationOutpost.cpp
│           └── OutpostSignalHousing.cpp
└── BTBRuntime/
    └── Private/World/WorldStreaming.cpp
```

```mermaid
flowchart TD
    Menu["正式菜单 · Launch"] --> Host["L_Exploration · ABTBWorldGameMode::StartPlay"]
    Direct["直接 PIE"] --> Host
    Host --> Load["StartSelectedMode · 请求流送 L_ExplorationOutpost"]
    Load -.-> Visible["Tick · 等待流送关卡可见"]
    Visible --> Init["FinishExplorationLoad · 找到场景 Stage"]
    Init --> Library["InitializeWorld → FWorldBuildingLibrary · 工坊有效构型 / 空库用内置样例"]
    Library --> Ring["InitializeWorld · 先生成全部开局体素列，再创建网格与碰撞"]
    Ring --> Sites["RegisterBuildingSite → TickStreamedBuildings · 占地就绪后生成建筑"]
    Ring --> Surface["BuildMesh · 通过 FWorldSession::FindSurface 读取表面和边界"]
    Surface --> Merge["合并同高同材质顶面与同范围侧壁 · 提交 Chaos 碰撞"]
    Ring --> Distant["FDistanceTerrain::Refresh · 生成远景，跳过已加载的碰撞列"]
    Ring --> Player["SpawnPlayer · 激活输入、镜头和流送保护"]
    Player --> Input["ABTBWorldPlayerController::PlayerTick · 读取 Alt、更新镜头与发出飞控命令"]
    Input --> Pointer["SetExplorationPointerReleased · 切换光标与视口捕获"]
    Pointer --> HUD["ABTBSiegeHUD::DrawHUD · 更新操作提示和准星"]
    Player --> Exit["EnterSiege · 销毁载具与 Stage，卸载探索关卡"]
    Exit -.-> Siege["Tick · 卸载完成后开始流送 Meridian"]
    Siege --> Return["ExitSiege · 结算货舱，卸载 Meridian"]
    Return -.-> Load
```

模式、输入和切换见 [BTBWorldGameMode.cpp](../../Source/BuiltToBreak/Private/Gameplay/BTBWorldGameMode.cpp) 和 [BTBWorldPlayerController.cpp](../../Source/BuiltToBreak/Private/Gameplay/BTBWorldPlayerController.cpp)。体素生成和查询见 [BTBWorldStage.cpp](../../Source/BuiltToBreak/Private/World/BTBWorldStage.cpp) 与 [WorldStreaming.cpp](../../Source/BTBRuntime/Private/World/WorldStreaming.cpp)。

驾驶带炮塔的载具飞近地表，按住开火瞄准裸露的地面。有效命中在距表面内侧 0.1 格处，以 0.85 格为半径累计体素伤害。体素被移除时重建邻列接缝和碰撞，并通知建筑支撑系统。代码链为 `FireExplorationTurrets` → `DamageTerrainSphere` → `FWorldSession::DamageSphere` → `RebuildTerrainSeams`。实现见 [炮击入口](../../Source/BuiltToBreak/Private/World/BTBWorldOutposts.cpp)。

UE 5.9 Win64 Development Editor 构建通过。当前工作区运行 `BTB.Editor.ExplorationTerrainFire`，在正式探索地图的 DX12 PIE 内用固定载具姿态和瞄准射线验证地表体素移除及实际碰撞降低。初版夹具的舰位会受飞控和地形遮挡影响，后续改为固定在无遮挡射击位置。手动键鼠和可钻入的地下空间仍待验。引擎日志为 `Saved/Logs/TerrainFire-DX12-7.log`。

## Unity 对照

参考 Unity `a07efb538dd96963cad2bf084ca840326cdeeade` 的 `Assets/Scenes/Exploration.unity`、`Assets/World/WorldGeneration.asset` 和相机代码。当前 UE 保留原有固定种子 14721、8×8×24 格/列、加载半径 3。Unity 实配为随机种子、16×16×32 格/列、加载半径 6，远景距离 600 m。中继站与维护平台是 UE 新布置。Unity 的玩家建筑流送和据点生命周期仍待移植。

Alt 操作对应 Unity 的 `InputManager.Update`、`ApplyCursorState` 和 `CameraController` 的 `ThirdPersonLock`。恢复后沿用 UE 现行右键拖动手势。基线的探索输入每帧把镜头设为第三人称或锁定第三人称，会覆盖 Tab 的镜头循环，因此该循环不能作为正式探索的上下船入口。

UE 远景默认请求 600 m，受有限世界边界和单侧 40 列的网格预算约束。网格每列采样一个顶点，摄影中心按四列的网格迁移。载入和卸载时更新三角形索引，跳过实际承载碰撞的列。远景没有碰撞，不读写玩家存档，也不生成体素列。远处显示未编辑的地形，回到实体列后恢复本轮真实改动。近远之间保留粗细分界。

同一 UE 初始 7×7 区域，旧路径每列创建一次网格，并为 84 个内部邻接边各刷新一次先载入的邻列。新路径先生成全部数据，每列只构建一次。133→49 是开局网格构建次数的变化，Unity 对照帧时需要同负载实测。

## 验收

- UE 5.9 CL 60738873 Editor 构建通过。新增 `BTB.Editor.ExplorationPointer` 从正式菜单 Launch 进入 NullRHI PIE，验证按左 Alt、换按右 Alt、松开最后一个 Alt 时光标、点击事件和捕获模式共同切换。原始日志为 `Saved/Logs/ExplorationPointer-2026-12-05.log`。实际鼠标边界、镜头与开火交互仍待人工验收。

- UE 5.9 CL 60738873 的当前工作区完成 Editor 构建和 58 项自动化。WorldEntry 从实际菜单按钮进入探索，检查场景及材质，切换到 Meridian 后确认探索背景卸载，返回探索时重新载入。另覆盖直接打开探索地图 PIE。
- `run-p3-world.ps1 -Render` 在 DX12 1280×720 实际输出开局和编辑区截图，验证 49 列开局碰撞、跨区卸载、体素挖掘及重载回访。该轮开局环生成与网格创建耗时 20.19 ms。两张截图与引擎日志保存在本机 `Saved`。
- 合并面后，同一开局网格从逐格 11,244 三角形减为 4,110，减少 63.4%。一次相同 DX12 脚本记录开局环 11.68 ms。该计时只包含开局地形生成与网格提交。增强后的脚本在挖掘前后实测跨列两侧的碰撞高度，并在卸载重载后检查碰撞和体素数据。
- 远景版复测通过，回到编辑区时记录 49 个实体地形列和 8,092 个远景三角形。DX12 首屏可见地平线起伏，原始流送与碰撞记录见 [world-smoke.json](Results/2026-12-04-exploration/world-smoke.json)。
- `run-p3-mode.ps1` 在 NullRHI 验证探索、攻城往返及旧载具和 Stage 清理。实际鼠标操作手感与打包运行未在本轮覆盖。
