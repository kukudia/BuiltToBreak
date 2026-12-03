# 建造工坊移植验收（2026-12-04）

以下保留首次移植的操作说明与原始结果。当前操作、GameMode 修复和复验结论见 [工坊复验](acceptance.md)。

本轮把 Unity `BuildManager` / `SaveManager` 的可玩流程移植到 UE：建造场景、Design 编辑、Design/Enemy/Building/Base 四类目标切换、建造 HUD、DrawDebug 和建造音效/线框脉冲。核心规则不依赖 Actor，世界层只负责相机、输入、渲染与表现。

## 入口

| 用途 | 入口 |
|---|---|
| 玩家入口 | `L_FinchPreview` 主菜单 → **BUILD WORKSHOP** |
| 关卡 | [`/Game/BTB/Maps/L_BuildWorkshop`](../../../../Content/BTB/Maps/L_BuildWorkshop.umap) |
| 地图烘焙 | `UnrealEditor-Cmd.exe <project> -run=BTBBakeWorkshop -Map=/Game/BTB/Maps/L_BuildWorkshop` |
| 一键验证 | `./Tools/Migration/run-build-workshop.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'` |
| 渲染截图 | 追加 `-Render`，输出 `LocalArtifacts/BuildWorkshop/workshop.png` |

操作：`1–4` 切换四类目标；鼠标悬停显示 Ghost，左键放置/选择；`Tab` 切换 Select/Move/Rotate/Build；选中后 `W/A/S/D + Q/E` 移动或旋转，`Shift+移动` 复制；`Delete` 删除；`Ctrl+Z` / `Ctrl+Y` 撤销重做；`Ctrl+S` 保存；`R` 旋转待放置部件；`F3` 开关 DrawDebug；`Esc` 返回主菜单。相机用方向键/滚轮移动，右键拖动视角。

## 实测结果

构建：`BuiltToBreakEditor Win64 Development` **Succeeded**。

> 本机有一个正在运行的 UE Editor 持有主工程 `Binaries/Win64/UnrealEditor-BuiltToBreak.dll`，因此本轮构建、自动化与冒烟在隔离工程 `D:\git_projects\UE\BuiltToBreakBuild` 中执行；该工程的 `Source/Content/Config/Docs` 通过 junction 指向同一工作区，源码和资产完全一致。关闭编辑器后，主工程用同一命令可直接复现。

自动化：`Automation RunTests BTB` **55/55 Success**，其中新增：

| 测试 | 结果 | 覆盖 |
|---|---|---|
| `BTB.Build.Grid` | Success | 既有半格奇偶吸附、占用、单驾驶舱、撤销/重做 |
| `BTB.Build.Library` | Success | 四类目录、排序、创建/重命名/复制/删除、空构型、非法文件名 |
| `BTB.Build.Workshop` | Success | 目标切换、地面/块面 Ghost、建造距离、结构拒绝驾驶舱、移动/旋转/删除、自动写盘与回读 |
| `BTB.Audio.Synth` | Success | 9 种 SFX（新增 4 种建造反馈）确定性合成 |

冒烟：`-BTBBuildSmoke` **passed=true**（headless）：

```json
{
  "target": "Smoke Design",
  "playerBlocks": 2,
  "enemyBlocks": 1,
  "buildingBlocks": 1,
  "baseBlocks": 1,
  "cockpitRejected": true,
  "saveRoundTrip": true,
  "uiVerified": true,
  "debugToggled": true,
  "renderedBlocks": 2,
  "feedbackEffects": 6,
  "feedbackSounds": 0,
  "uiTargetLabel": "Design  /  Smoke Design"
}
```

渲染冒烟（DX12，1280×720）同样 `passed=true`，`feedbackSounds=13`、`feedbackEffects=4`。截图见 `LocalArtifacts/BuildWorkshop/workshop.png`（gitignored）。画面确认了 HUD、网格/范围/连接点 DrawDebug、结构/部件色与建造脉冲。

归档报告见 [workshop-smoke.json](workshop-smoke.json)（渲染轮，`passed=true`）；headless 轮在 `-nosound` 下 `feedbackSounds=0` 是预期。复跑日志在 `Saved/Logs/BuildWorkshop-*.log`。

## 覆盖范围

- **SaveManager**：`FBuildLibrary` 使用 `Saved/BTB/Workshop/{Designs,EnemyDesigns,BuildingDesigns,BaseDesigns}`；每类独立列表、大小、创建、重命名、复制、删除；空构型写 `{"schemaVersion":1,"designId":...,"blocks":[]}`；载入复用 `FDesignStore` 的 v1/legacy 解码；写入走原子发布。
- **BuildManager**：`FBuildWorkshop` 持有一个活动目标与一个 `FBuildSession`；Place/Delete/Move/Rotate/Undo/Redo 都有非变更预校验；每次成功编辑自动写盘；目标切换失败不替换当前构型；单驾驶舱和结构禁驾驶舱在核心层强制。
- **建造场景**：`ABTBBuildStage` 用 ISM 渲染部件、静态网格 Ghost/选中壳/结构地基板；`ABTBBuildPlayerController` 把鼠标/键盘转成核心调用；`ABTBBuildGameMode` 负责地图、环境、相机和冒烟。
- **UI**：`UBTBBuildWidget` 提供目标页签、设计库列表与 CRUD、部件面板、工具、撤销/重做/删除/保存、统计、动作计数、DrawDebug 开关和提示；`UBTBBuildEntryButton` 承载行 payload。
- **DrawDebug**：网格、建造范围环、占用盒、邻近连接点与法线、选中盒与移动/旋转轴、Ghost 合法性盒、拒绝原因。
- **音效/特效**：`EBTBSfx::BuildPlace/BuildDelete/BuildRotate/BuildError` 四种合成音效；放置/删除/移动/旋转/撤销/保存触发线框扩散与地面环脉冲，所有脉冲在 `ABTBBuildStage` 内限 16 个。

## 未闭环 / 边界

- 连接器精确配对与 Unity `GetSurfaceRotation` 自动朝向未移植；当前按命中面法线与包络尺寸对齐，和源 fallback 分支一致。
- 鼠标轴拖拽手柄未移植；键盘移动/旋转覆盖同一格位规则。
- 结构地基板是部件包络派生显示；Unity `foundation` / `outpost` 字段尚未持久化，支撑组刷新也未接到工坊。
- 正式 UMG 美术、图标与粒子/Niagara 资产未制作；当前是 C++ UMG + 灰盒/线框特效。
- Unity 运行时逐项对照（相机手感、音高、拖拽）待采样。
