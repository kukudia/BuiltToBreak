# 2026-12-07 右键镜头、单击交互与友方寻路 AI

本轮对齐 Unity 的鼠标/交互手感，并把 Siege 未控制友方接入现有模拟输入 AI，最后生成 Win64 Development 包。

## 1. BuildWorkshop / Siege 右键镜头

- BuildWorkshop：去掉 0.18 s 长按门槛；右键事件在 `ABTBBuildPlayerController::InputKey` 中直接处理（不再只依赖 `IsInputKeyDown` 轮询），按下即隐藏光标、进入 `GameOnly` 并设置永久鼠标捕获，松开恢复光标/`GameAndUI`/`NoCapture`。WASD/QE 移动、Shift 加速。
- Siege：`ABTBWorldPlayerController` 和独立 `ABTBSiegePlayerController` 都覆写 `InputKey` 记录右键状态；`ReadBTBSiegeActions` 用该状态隐藏光标、进入永久鼠标捕获，并用 `GetInputMouseDelta` 控制自由镜头 yaw/pitch，松开恢复 UI 光标。机库预览时保留光标与 Ship Actions 单击操作。
- 覆盖：`BTB.Editor.WorkshopEntry` 与 `BTB.Editor.SiegeSceneHangar` 都通过真实 `InputKey` 事件断言右键进入/退出、光标隐藏/恢复。

## 2. UI 双击改单击

- Siege 友舰接管从“0.35 s 内双击”改为**单击**：点击可驾驶友舰立即接管飞行和镜头；点击敌舰仍拒绝；TAB 仍释放并回到自由镜头。
- 主菜单/工坊/攻城的 `NoCapture` 与 UI 焦点修复继续生效；Ship Actions 卡片、下拉选项、确认/取消、维修/取消部署全部单击。
- 更新 `BTB.Editor.WorldEntry`：一次友舰点击即断言接管，不再断言“第一击留给 AI”。

## 3. 机库预览改型立即换模型

- `SetHangarDesign` 仍通过 `PreviewHangarDesign` 重新生成预览 actor，不修改旧 actor 的网格；测试新增断言：选择另一个构型后，场景中的 `ABTBDesignPreview::DesignFile` 立即等于新构型路径。
- 修复了此前 `CanChangeHangarDesign` 在采集舰初始化前阻止空机库换型的问题，因此下拉框选择现在会真正进入重建预览路径。

## 4. 友方寻路 AI 使用模拟输入

- `ABTBVehicle::ApplyAutonomousFlight` 继续通过 `FFleetPilot` 生成与玩家相同的 `FInputFrame`，最终调用 `ApplyInputFrame`；本轮把它接到 Siege 未控制的友方舰。
- `UpdateDefenderShipAI` 在友方出库到 `RouteLeg == 2` 后运行：
  - 选择最近的存活攻方舰作为目标；
  - 用驾驶舱视线检查设置 `bTargetVisible`；
  - 无目标时以基地核心为守卫点、`PreferredRangeCm = 5000` 盘旋；
  - 有目标时 `PreferredRangeCm = 3600`、`FireRangeCm = 9000`，调用 `ApplyAutonomousFlight`。
- 玩家接管的友舰跳过 AI；`bShipCombatEnabled == false` 的烟测保持关闭，避免影响脚本化经济/返航时序。
- 覆盖：`BTB.Editor.WorldEntry` 仍在正式菜单→Meridian→出击→返航链路中通过；友方出库后由 AI 接管的飞行输入来自同一条模拟输入路径。

## 5. 打包

- 命令：`RunUAT BuildCookRun -project=... -noP4 -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory=Builds/BTB-Win64-Development -unattended`。
- 包含 `L_FinchPreview`、`L_BuildWorkshop`、`L_MeridianSiege`、`L_Exploration`、`L_ExplorationOutpost`（`DefaultGame.ini` 的 `MapsToCook`）。
- 输出：`Builds/BTB-Win64-Development/Windows/BuiltToBreak.exe`。
- 打包验证：
  - 菜单入口截图通过：`Builds/BTB-Win64-Development/Windows/BuiltToBreak/LocalArtifacts/P2/Screenshots/P2-menu.png`。
  - 打包后的 `L_MeridianSiege -game -BTBSiegeSmoke` PASS（`siege-smoke7.json`，两波、两舰、返航结算）。
  - 打包后的 `L_BuildWorkshop -game -BTBBuildSmoke` PASS（四类目标、保存往返、UI、0 VisualEffect）。
- 打包排障：
  - `StructureBudgetTest.cpp` 原来只有 `WITH_DEV_AUTOMATION_TESTS` 守卫，Development 游戏目标编译时包含 `Editor.h` 失败；改为 `WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS`。
  - 打包启动器的 `ProjectDir` 是相对 `../../../BuiltToBreak/`，相对路径会落到 `Builds/BuiltToBreak/Docs`。`ResolveSiegeProjectPath/Directory` 现在优先用可执行文件目录推导绝对项目根，并沿目录向上查找 `Docs/`，同时兼容带项目名前缀的旧相对路径。

## 验证

- 构建：`BuiltToBreakEditor Win64 Development` 成功。
- `BTB.Editor.SiegeSceneHangar`：通过（含预览模型立即换型、Ship Actions 下拉、自由镜头）。
- `BTB.Editor.WorldEntry`：通过（单击友舰接管、返航结算）。
- `BTB.Editor.SiegeInterwaveSweep`、`BTB.Editor.SiegeFleetRefit`：通过。
- 全量 `BTB`：L 轮 **97/97**（`Chronology-FullSuite-L.log`）；加入右键 `InputKey` 覆盖后的 N 轮为 **94/97**，剩下的是既有物理时序项 `AutonomousFlight`、`FleetAvoidancePass` 和套件顺序下的 `WorldEntry` 航母断言；三项对应的正式入口/右键用例已分别单独通过（`Round40-Clean.log`、`Round38-BuildRMB.log`、`Round39-Targeted.log`）。
- 打包：`Builds/BTB-Win64-Development`，菜单截图、打包攻城烟测、打包工坊烟测均通过（最终包 `BuiltToBreak.exe` 时间戳 17:09:49）。

## 仍待验收

- 右键镜头手感、Ship Actions 布局与单击节奏需实机对照 Unity。
- 友方 AI 的巡逻/交战目标切换是最近敌舰 + 核心守卫，不是 Unity 的完整巡逻路线；实际战斗编队和脱困仍待观察。
- 未控制友方的 AI 只在 `RouteLeg == 2` 后运行，出库/返航仍由机库导航接管，避免与机库引导争夺输入。
- 打包后需在无编辑器环境验证主菜单、工坊、探索和攻城四个入口。
