# 2026-12-07 设计库、机库壳体、部署、索敌与工坊表现

本轮处理用户列出的七项：Design 预览重复版本、机库顶棚与模块砖、部署选择与波次计时、索敌/交火复审、UI 点击复审、探索 Thruster/Debug 面板，以及工坊选中方块预览与逐次视觉特效。

## 1. Design 库不再按出击生成版本

- `PrepareWritableDesign` 的写回目标从 `<构型> <任务> <GUID>` 改为固定名 `<构型> <任务>`，同一构型只保留一个可写副本；出击时从所选源覆盖，任务返航后继续写回该文件。
- `ArchiveLegacySortieDesigns` 把旧版按运行号命名的副本（`<构型> Siege/Exploration <21–22 位 ID>`）迁入 `Saved/BTB/Workshop/Archive/Sorties/`，不删除原文件；菜单和工坊的列表扫描只看到真实构型。主菜单首次打开和工坊启动各执行一次。
- 本机 `Saved/BTB/Workshop/Designs` 原有 212 个设计，其中 211 个是旧的出击副本；迁移后剩 4 个夹具与 1 个玩家构型（`My Design`），归档目录保存全部 211 个副本。
- 新自动化 `BTB.Build.ArchiveSortieDesigns` 覆盖识别、移动、`.cargo.bak` 伴随文件和保留普通构型。

## 2. Meridian 机库恢复不透明顶棚与模块砖

- `ABTBSiegeHangar` 的整面壳体改为 `HangarShellTiles` 生成的 2×2×1 金属砖，单个 `InstancedStaticMeshComponent` 绘制；旧的五面大板保留为**不可见的平滑碰撞代理**，砖层本身不参与碰撞，这样发射/返航、泊位净空和炮塔遮挡仍保持迁移前的行为。顶棚为与墙体相同的 Opaque `M_MeridianHangarShell`。
- 砖块在 UE 设计轴上的尺寸为 1×1.96×1.96 m：X 是 1 m 厚度，Y/Z 是 2 m 面尺寸，缩 4 cm 得到与源 Prefab 相同的砖缝。前门 20×10×24 为 372 块、顶门 309 块，22×12×32 重库为 562 块，与源 `HangarTileCount` 一致。
- 顶棚改为与墙体相同的 Opaque `M_MeridianHangarShell`，不再使用半透明屋顶材质；顶门机库仍保留前墙、顶部开口由滑门覆盖。
- `M_MeridianHangarShell` 等 Meridian 材质补上 `InstancedStaticMeshes` usage flag，避免运行时回退到默认材质。
- `BTB.Editor.SiegeSceneHangar` 扩展为校验每个机库的砖数、Opaque 材质、投影和碰撞，再走场景按钮、预览、阻挡拒绝、取消、确认扣费与退款路径。

## 3. 部署时选择已有 Design，开波后隐藏面板并显示计时

- `ABTBSiegeStage` 新增 `GetDefenderOptionCount/GetDefenderOptionName/DefenderOptionFits/GetHangarDesignIndex/SetHangarDesign`；选中机库后 HUD 列出所有适配该机库的现有构型，可单击切换预览，不合适的构型显示 `[too large]` 并禁用；切换失败时回滚原设计。
- `BTBSiegeHUD` 在 `Battle`/`Returning` 阶段不再绘制左侧部署面板，改在顶部居中绘制 `WAVE n` 与 `INCOMING/BATTLE/RECOVERY mm:ss`，并保留核心、敌军、余额、天气和战间回收进度。
- 部署面板仍只在 `Deployment`/`Intermission` 可用；Unity 的 5 s 准备期与 180 s 波次上限沿用现有 `PhaseClock`，没有新增自动开波计时。

## 4. 索敌与交火对齐源规则

- `FTurretTargetSelector` 改为源 `ProbeCount = 4`：驾驶舱（或包围盒中心）+ 3 个旋转的船体极值采样；`FTurretCandidate` 可携带 6 个 `HullPointsCm`，生产层由 `ABTBVehicle::GetHullSamplePointsWorld` 按存活部件极值生成。
- 攻城守方炮塔不再要求 `RouteLeg == 2` 才索敌，出库途中和停泊时都可按实际视线搜索；目标必须在基地核心 100 m 戒备半径内。
- 攻方炮塔首次拥有独立索敌：每 0.2 s 搜索一次最近可见守方表面，开火前从旋转后的炮口复检遮挡；攻方原有的核心压制射击保留。
- 守方炮塔对攻方、攻方炮塔对守方都用各自阵营的 `bPrioritizeCockpit`（只有玩家阵营优先驾驶舱），激光/实弹的友军阻挡与伤害归属沿用原路径。
- 新增/更新的覆盖：`BTB.Combat.TurretTarget`、`BTB.Siege.DefenderTurretSearch`、`BTB.Sim.TurretFire`、`BTB.Editor.SiegeSceneHangar`、`BTB.Editor.WorldEntry`。

## 5. UI 点击交互

- 主菜单、建造工坊和攻城 HUD 进入 `GameAndUI` 时设置 UI 焦点并把视口鼠标捕获改为 `NoCapture`；此前默认的 `CaptureDuringMouseDown` 会吃掉第一次点击，表现为“点一下没反应、再点一下才生效”。
- 探索 HUD 的两枚抽屉按钮继续用 F1/F2 或单击开合；指针释放条件从“推进器面板打开”改为“任一工具抽屉打开”，Debug 面板打开时也能直接单击。
- Unity 的“双击友舰接管”保留，不属于面板打开逻辑。

## 6. 探索 Thruster 与 Debug 面板

- 探索 HUD 右侧新增 `Debug [F2]` 与 `Thrusters [F1]` 两个互斥抽屉；Debug 面板包含供电覆盖、供电连接、连接状态、模块耐久、供电状态、航迹六项，以及阵营筛选和 `ALL OFF`。
- `DrawExplorationDiagnostics` 对玩家舰绘制供电覆盖盒、供电连接线、速度/朝向航迹，并复用部件状态图标；F2 只控制 Debug 抽屉，不再使用旧的整体状态开关。
- 新自动化 `BTB.Editor.ExplorationPanels` 覆盖初始关闭、按钮存在、单击 Debug 替换 Thruster、互斥、F2 开合和指针释放；`BTB.Editor.ExplorationThrusters` 继续通过。

## 7. 工坊选中方块与逐次特效

- 选中方块不再放置一个不透明的替换方块；改为把选中方块自身的网格用 1.02 倍透明玻璃材质覆盖（结构块用同一立方体网格，部件用其真实网格），选中框也不再额外画黄色 Debug 盒。
- `PlayBuildFeedback` / `PlayRejectedFeedback` 不再生成世界脉冲（`Effects` 恒为空），保留状态文本与音效；`BTB.Build` 烟测改为断言 `feedbackEffects == 0`。

## 验证

- 构建：`Build.bat BuiltToBreakEditor Win64 Development` 通过（仅既有 `BTBPlayableGameMode.cpp` 的 double→float 警告）。
- 专项：
  - `BTB.Siege.Hangar+BTB.Build.ArchiveSortieDesigns+BTB.Combat.TurretTarget+BTB.Sim.TurretFire+BTB.Siege.DefenderTurretSearch` 5/5。
  - `BTB.Editor.SiegeSceneHangar+BTB.Editor.ExplorationThrusters` 2/2（材质 usage 修复后复跑）。
  - `BTB.Build+BTB.Editor.WorkshopLoadOrbit+BTB.Editor.HangarResize+BTB.Editor.StructuralMaterials+BTB.Editor.HotbarMaterials+BTB.Editor.PauseMenu` 14/14。
  - `BTB.Editor.WorldEntry+BTB.Editor.SiegeInterwaveSweep+BTB.Editor.SiegeFleetRefit+BTB.Editor.SiegeIslandBoundary+BTB.Editor.CargoSpill` 5/5。
  - `BTB.Editor.ExplorationPanels+BTB.Editor.ExplorationThrusters+BTB.Editor.SiegeSceneHangar` 3/3。
- 全量 `BTB`：最终 F 轮 **97/97 通过**（见 `Saved/Logs/Chronology-FullSuite-F.log`）；C 轮曾出现 `BTB.Editor.AutonomousFlight` 的全量时序偶发失败，单独复跑通过。
- 正式入口：
  - `run-build-workshop.ps1 -Render -SkipBuild`：`passed=True player=2 enemy=1 building=1 base=1 cockpitRejected=True roundTrip=True ui=True`，截图 `LocalArtifacts/BuildWorkshop/workshop.png`。
  - `L_MeridianSiege -game -BTBSiegeSmoke -SiegeScreenshot=...`：PASS（4 机库/2 可用、2 舰部署、两波、返航结算），截图 `LocalArtifacts/Siege/hangar.png`，顶部可见 `WAVE 1 / BATTLE 02:48` 且左侧部署面板已隐藏。
  - `L_FinchPreview -game -BTBShot=menu`：截图 `LocalArtifacts/P2/Screenshots/P2-Menu.png`，库中只剩夹具与当前玩家构型，预览为单一 Finch。

## 仍待验收

- 机库壳体的逐砖可毁、失撑脱落、战间修复和源 `HangarShellChecks` 的破坏样本尚未接入；当前是模块化、可遮挡、不可单独击毁的壳体。机库内部容量体积在战斗期不需要碰撞，本轮也保持无碰撞。
- 部署构型选择是 HUD 列表，不是 Unity 场景里的 `Ship Actions` 卡片 + 下拉框；逻辑（适配过滤、价格、确认/取消、替换）一致，布局/画面待对照。
- 索敌仍以包围盒 + 部件极值近似源的碰撞体采样；炮塔 LOD（0.04/0.16/0.4 s）、64 炮/步预算和 Unity 多目标运行时逐帧对照未做。
- 攻方对核心的压制仍是直接命中路径；源里攻方炮塔也会把基地建筑当目标，本轮只补了攻守舰之间的炮塔交火。
- 实机键鼠、真实点击热区、菜单/工坊画面与 Meridian 机库外观仍需用户在实际 checkout 对照。
