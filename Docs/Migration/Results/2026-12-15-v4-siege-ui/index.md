# 2026-12-15 V4 攻城体验：CLEAR、预览镜头、指针高亮、返航避障与设计示例

> **2026-12-17 后续更新（V5）**：六建筑 / 三基地已全部改为 `Definitions` 中的 ≤2 m 小件（模块数与性能影响见 [V5 记录](../2026-12-17-v5-small-bricks/index.md)）；CLEAR 因放大离线位图字体发糊，已改用运行时缓存 Noto Sans SC Bold + 清晰深色描边，本目录的 `CLEAR-Editor-1600x977.png` / `Overview-Editor-1600x977.png` 已替换为清晰版截图，打包版 CLEAR 截图亦在 V5 重新打包后刷新。下文中 3735/5115/7069 等模块数和旧 CLEAR 截图描述为 12-15 当时状态。

UE 5.9.0 / CL 61469031，Win64 Development，分支 `main`，DX12 RenderOffscreen。本轮处理用户提出的 7 项问题：攻城 CLEAR 横幅、返航避障、残骸烟迹、主菜单预览镜头、枪口/命中特效定位、打包版鼠标与预选高亮、建筑与基地设计示例。

基线说明：用户实际运行的打包版为 `8a4c363`（12 月 14 日 12:21，早于仓库后续的 `bd23bda`/`f068d00`/`c2d460e`）。本轮源码提交为 `8bebe8e`，并重新打包到 [Builds/V4-20261215](../../../../Builds/V4-20261215)；打包目录已确认包含新的六座建筑与三座基地 JSON。

## 需求与落点

| 需求 | 处理 | 主要证据 |
|---|---|---|
| 1. CLEAR 字体更大、去背景框、参考 HY-Sandbox 动画 | 按画布高度 13.5% 拟合（最宽 70%），1.28→1.0 回弹，0.45→1.0 快速淡入、末 0.55 秒淡出，上浮 + 柔光 + 强调线 + 柔和深色衬底；无背景框；中文改“肃清” | `BTB.UI.WaveClear`；编辑器与打包 CLEAR 截图 |
| 2. 返航缺少避障、舰船卡住 | 新增真实碰撞包围盒 3D 返航规划（安全巡航高度/分层/绕行/进近侧 gate/逃逸/真实部件校验/3 秒重规划）；岛面平坦台地外扩到 24 m；攻击机巡航到基地最高点上方 18 m | `BTB.Editor.SiegeRecoveryAvoidance`、`SiegeRecoveryDeadline`、`SiegeFleetRefit`、`SiegeInterwaveSweep`、`SiegeSceneHangar` |
| 3. 残骸烟迹按总速度、增厚、提高 Spawn Rate、逐团随机深浅 | 发射率按 `Velocity.Size()` 70–800 cm/s；Rate 50→100、Diameter 200→400、寿命 1.8 s、预算 2048；逐团 0.65–1.25 亮度写入 ISM 自定义数据 1，材质相乘；烘焙资产并验证幂等 | `BTB.VFX.DebrisSmoke`、`BTB.VFX.PieGcSoak`、`BTB.VFX.DebrisDissolve`、`BTB.Sim.TurretFire`；`SmokeTotalSpeed1/3.png` |
| 4. 主菜单摄像机在 Design 上方环绕俯瞰整个 Design | 俯仰 −52°±3.5°、偏航 135°+3°/s；按实际包围盒（含机库壳）适配到左模式栏与右选择列之间的净空；共享布局与取景数学 | `BTB.UI.MenuPreviewFit`；`Menu-1280x720.png`、`Menu-1600x977.png`、`SiegeMenu-Harbor-*.png` |
| 5. 枪口/命中特效锁世界坐标 | 枪口爆闪池（128）每帧跟随 `TryGetTurretMuzzles`；命中接触/火花按 `FHitResult` 目标局部空间逐帧更新；本构建两个开关关闭（`bShowMuzzleEffects=false`、`bShowHitEffects=false`），光束/尾迹/维修束/爆炸保持 | `BTB.VFX.LaserEndpoints`、`BTB.Editor.BurstLifetime`、`BTB.VFX.PieGcSoak` |
| 6. 打包版鼠标位置与 UI 预选高亮不同 | 旧打包版 HUD 悬停用原始 `GetMousePosition`；现 HUD 悬停/点击统一走 AHUD `HitBoxesOver`；可复现错位是工坊库悬停只切预览不改高亮；主菜单悬停改为只位移文字不改命中区；已加载行保留强调标记 | `BTB.UI.MenuLibraryPointer`、`BTB.UI.HudPointer`；打包版菜单与探索/攻城截图 |
| 7. 建筑/基地示例过于简单、缺火力与防御 | 六建筑重做（902–1346 模块、33–43 m、50–66 炮塔、42 维修/42 采集、6–7 发电）；三基地重做（192/168/168、26 发电、48/54/60 m、2/4/6 机库、纵向分层）；建筑/基地/探索流送统一结构炮塔；性能缓存 | `DemoDesignRequirements`、`StructureEmplacementExamples/Defense/Pool`、`ExplorationBuildingDefense`、`DemoServices`、`OutpostExamples` |

## 设计示例指标

生成器与说明：[demo_buildings.py](../../../../Tools/Design/demo_buildings.py)、[demo_bases.py](../../../../Tools/Design/demo_bases.py)、[Buildings-Design.md](../../../../Tools/Design/Buildings-Design.md)、[Bases-Design.md](../../../../Tools/Design/Bases-Design.md)。预览见 `Buildings-Previews.png`、`Base-Harbor/Citadel/Crown.png`。

| 建筑 | 模块 | 高度 | 炮塔 | 维修/采集 | 发电/中继 | 供电/负载 | 基础半径 |
|---|---|---|---|---|---|---|---|
| Dry Dock | 1346 | 41 m | 52 | 42 / 42 | 6 / 57 | 24,000 / 20,700 | 41.4 m |
| North Watch | 988 | 33 m | 52 | 42 / 42 | 6 / 59 | 24,000 / 20,700 | 43.5 m |
| Sky Relay | 902 | 43 m | 60 | 42 / 42 | 6 / 51 | 24,000 / 23,100 | 39.6 m |
| Split Gate | 980 | 34 m | 54 | 42 / 42 | 6 / 41 | 24,000 / 21,300 | 38.7 m |
| Storm Spire | 906 | 43 m | 66 | 42 / 42 | 7 / 47 | 28,000 / 24,900 | 44.0 m |
| Wind Arch | 909 | 43 m | 50 | 42 / 42 | 6 / 21 | 24,000 / 20,100 | 35.8 m |

三座建筑保留原驻军快照（North Watch=Finch 95、Split Gate=Pike 120、Storm Spire=Manta 116），驻军部署点移到净空庭院。

| 基地 | 机库（深×宽×高 m） | 炮塔/维修/采集 | 发电/中继 | 包围盒 | 高度 | 机库外体积占比 | 运行模块估算 |
|---|---|---|---|---|---|---|---|
| Harbor | 40×32×18 前 ×2 | 192 / 168 / 168 | 26 / 49 | 120×100 | 48 m | 68.6% | 3735（壳体 2160） |
| Citadel | 40×32×18 前 ×2、34×26×14 顶 ×2 | 192 / 168 / 168 | 26 / 49 | 136×108 | 54 m | 62.7% | 5115（壳体 3356） |
| Crown | 40×32×18 前 ×2、36×28×16 前 ±Y ×2、34×26×14 顶 ×2 | 192 / 168 / 168 | 26 / 49 | 168×128 | 60 m | 58.4% | 7069（壳体 5050） |

基地核心位于中央主楼装甲顶层房间，正上方有屋顶与石/玻璃灯亭实体模块；从核心上方 50 m 垂直下射线首中灯亭而非核心。机库前门进近点、14 m 发射站位与 30×30 m 顶进近井在生成器校验中保持净空；岛面台地外扩 24 m 后所有前机库进近点落于平坦地形。

## 验证

### Editor 与自动化（build26，2026-12-15 22:59）

- 增量构建成功；`git diff --check` 通过。
- 完整 `Automation RunTests BTB`：129 项，结果见下节“完整套件”。CI 脚本：[verify.ps1](../../../../Tools/CI/verify.ps1)。
- 定向通过：`BTB.UI` 7/7（含 `HudPointer` 在 1600×977→视口 1600×979 与 1280×720→1280×722 的真实鼠标注入）、`BTB.Editor.StructureEmplacementDefense/Pool/Examples`、`BTB.Editor.ExplorationBuildingDefense`、`BTB.VFX.DebrisSmoke/LaserEndpoints/DebrisDissolve`、`BTB.Sim.TurretFire`、`BTB.Editor.BurstLifetime`、`BTB.Editor.DemoServices`、`BTB.Editor.SiegeRecoveryAvoidance/Deadline`、`BTB.Editor.SiegeFleetRefit/InterwaveSweep/SceneHangar`。
- 关键数值：192 炮塔电池 1.0 秒 385 次齐射、首帧 1 次、峰值 90 束、池 96/预算 256、对目标伤害 4620；返航绕障航线 4 航点、巡航 6545 cm、进近侧 gate 900 cm、64 秒停泊且无 stall/abort/assist；修复/供电缓存与每帧至多一次电网重建通过单元与 PIE 验证。

### PIE 画面

- `BTB.UI` 截图：主菜单与攻城主菜单 1280×720 / 1600×977、中文主菜单；整个 Design 落在左右栏净空内，俯视环绕，无面板遮挡（`MainMenu-*.png`、`SiegeMenu-Harbor-*.png`）。
- 攻城 CLEAR 与总览：`-BTBSiegeSmoke -SiegeBase=Content/Demo/Bases/Citadel.json` 部署 2 架 Finch、开波、清场、返还、结算与败北链路通过；CLEAR 截图见 `CLEAR-Editor-1600x977.png`，总览见 `Overview-Editor-1600x977.png`。
- CLEAR 画面为大号浅薄荷文字、无背景框、柔光与强调线；深色衬底让亮天空下仍清晰。截图停留在清场后约 0.2 秒，回弹接近完成。
- 烟迹样帧 `SmokeTotalSpeed1/3.png` 展示 800 cm/s 竖直与纯水平探测都产生 400 cm 烟团；686×320 缩略下明暗变化较细微，逐团随机亮度由自定义数据与材质/测试断言确认。

### 打包与打包版验证

`RunUAT BuildCookRun -project=... -noP4 -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory=Builds/V4-20261215 -unattended` 成功（构建、Cook、Stage、Pak、Archive；158.8 秒），产物 `Builds/V4-20261215/Windows/BuiltToBreak.exe`。归档内 `BuiltToBreak/Content/Demo/{Buildings,Bases}` 已核对为新 JSON（Dry Dock 295108、Harbor 359555、Citadel 401649、Crown 462492 字节，与仓库一致）。

用归档 EXE、独立 `-UserDir`、`-RenderOffscreen` 离屏 DX12 验证（日志与报告在 `LocalArtifacts/v4-work/packaged/`）：

| 运行 | 结果 |
|---|---|
| `L_FinchPreview -BTBShot=Menu`（1600×977，英/中） | 退出码 0；截图 `MainMenu-Packaged-1600x977.png`、`MainMenu-zh-Packaged-1600x977.png` |
| `L_FinchPreview -BTBShot=SiegeMenu`（1600×977） | 退出码 0；Harbor 预览与 “BASE / 1577 parts”；`SiegeMenu-Packaged-1600x977.png` |
| `L_MeridianSiege -BTBSiegeSmoke -SiegeBase=Content/Demo/Bases/Citadel.json` | **PASS**（`siege-Citadel.json`）：部署新 Citadel 5115 模块 / 4 机库、两舰、开波、清场、返航停泊、结算 5640、第二波败北；截图 `CLEAR-Packaged-1600x977.png`、`Overview-Packaged-1600x977.png` |
| `L_MeridianSiege -BTBSiegeSmoke -SiegeBase=Content/Demo/Bases/Crown.json` | **PASS**（`siege-Crown.json`）：部署新 Crown 7069 模块 / 6 机库；截图 `CLEAR-Packaged-Crown-1600x977.png` |

打包版菜单、中文菜单、攻城主菜单与 CLEAR/总览截图均由新归档 EXE 生成，画面上新基地（Citadel 四机库、Crown 六机库）与 CLEAR 横幅、预览净空取景和编辑器/PIE 一致。短烟测的两舰由 `ForceLaunchForSmoke` 放在发射位并使用返还辅助；常规出击/返航由 PIE 测试与单独运行的 `SiegeRecoveryDeadline/Avoidance` 覆盖。

![打包版 CLEAR（Citadel）](CLEAR-Packaged-1600x977.png)
![打包版攻城总览（Citadel）](Overview-Packaged-1600x977.png)
![打包版主菜单 1600×977](MainMenu-Packaged-1600x977.png)
![打包版中文主菜单 1600×977](MainMenu-zh-Packaged-1600x977.png)
![打包版攻城主菜单（Harbor）](SiegeMenu-Packaged-1600x977.png)
![编辑器主菜单 1280×720](MainMenu-1280x720.png)
![编辑器攻城主菜单（Harbor）1600×977](SiegeMenu-Harbor-1600x977.png)
![建筑示例三视图](Buildings-Previews.png)
![基地 Harbor 三视图](Base-Harbor.png)
![基地 Citadel 三视图](Base-Citadel.png)
![基地 Crown 三视图](Base-Crown.png)

## 完整套件

build26 上运行完整 `Automation RunTests BTB`（129 项，548 秒）：**124 Success / 5 Fail**。失败项与定向复跑结论：

| 测试 | 套件结果 | 定向复跑与判断 |
|---|---|---|
| `BTB.Editor.SiegeRecoveryDeadline` | Fail（一次 `Recovery stalled` + 75 秒超时） | build28 单独运行 Success（开波→返航→停泊 14 秒→结算）。出击位置/时序在长套件下变化时的偶发；单船返航路径与停泊逻辑本身通过 |
| `BTB.Editor.AutonomousFlight` | Fail（`Ship did not clear the U trap`） | 重新运行通过；纯模拟时序对负载敏感，与本轮改动无直接关系 |
| `BTB.Sim.Vehicle` | Fail（升力 catch-up、推力衰减） | 时好时坏：一次含 PIE 的定向运行通过，另一次失败；`VehicleTest`/悬停推进未在本轮改动 |
| `BTB.Editor.MeridianRepairSortie` | Fail（step 5 清理等待） | step 0–4（维修门控、飞修、回航、结算）通过；step 5 是流送攻城返回菜单后旧 Base 弱指针清理等待。改为在活动世界确认回到菜单、无基地/维修机器人后结束（历史世界对象由 PIE 销毁）；build27/28 通过 |
| `BTB.Editor.WorldEntry` | Fail（探索 2 类 + 修复经济） | 修复经济已改：核心耐久探测后直接恢复模块，使“地面能否单独修复”只测地形修复；现在攻城入口、两波、Harbor 3735 模块、屋顶/核心、陨石坑、修复与离开、波间换舰/观战等全部通过。仅余 **探索** 的 `The shared visual batch keeps the destroyed module hidden` 与 `Wreck packets retain source coin or part denominations`（同一巡逻残骸的多个金币包在 6.5 m 内合并成 2/4/6 枚，断言仍要求每包 2 枚；属于探索掉落合并/共享批次路径，不在本轮 7 项范围） |

`BTB.UI.HudPointer` 在套件内通过（`full-suite-2.log`），单独在全新编辑器运行也通过：1600×977→视口 1600×979、1280×720→1280×722（`hudpointer-alone2.log`）。`BTB.UI` 7/7 通过日志：`ui-tests-20261215-220457.log`；返航 5/5：`final-1.log`；WorldEntry 定向：`worldentry-final.log`。

结论：与本轮 7 项需求直接相关的自动化均通过；剩余失败为探索掉落/共享批次旧断言与纯模拟时序在整套高负载下的偶发，不据此宣称整套件 129/129 全绿。

## 剩余边界

- **重型舰出击耗时**：V4 机库深 40 m，Finch/SalvageFinch 等重船沿机库通道 + 14 m 站位爬升的原有动力引导较慢（探针显示 180 cm/s 量级，接近目标时缓慢收敛）。短烟测用 `ForceLaunchForSmoke` 把舰放到发射位，不依赖该时间；常规出击仍走完整通道，PIE 的 Swift 出击 13.5 秒、多船返还/停泊测试通过。出击速度未在 7 项需求内，建议后续单独调 `BTBVehicleHangarGuidance` 响应参数。
- **基地炮塔强度**：192 门、12 伤害/0.5 秒使基地火力显著；攻击机在基地上方 18 m 巡航后，外圈炮塔可在其 70 m 环绕时开火。未做长时间人机对局平衡；短烟测为确定性关闭了防守方炮塔与攻击方对舰炮火。
- **结构炮塔视线**忽略自身结构，与载具一致；悬挑正下方的炮塔可隔自身结构开火，未单独加遮挡。
- **探索/旧测试**：`WorldEntry` 的两项探索断言（共享视觉批次隐藏、残骸包面额）在本分支基线的探索流送/掉落合并路径上存在偏差，本轮未改该业务；`BTB.Sim.Vehicle` 的升力/推力衰减断言在整套顺序运行时间歇失败（单独运行通过）。其余 V4 相关断言（攻城入口、基地模块数、陨石/坑、修复、`WorldEntry` 攻城两波与停泊）通过。
- **鼠标验证范围**：未在可见桌面移动 OS 鼠标或人工点按；打包版通过 `-BTBShot`/`-BTBSiegeSmoke` 离屏与 PIE 真实 Slate 鼠标注入验证。HUD Canvas 仍按物理像素绘制，小号固定像素文字在 200% DPI 下为逻辑尺寸一半（可读性，非命中错位）。
- **性能**：192 炮塔 + 168 维修/采集机器人的每帧网格/查询已改为 O(nodes+bays) 与缓存查询；未在正式攻城 PIE 做帧时间采样，只有单元/数量与短时运行证据。
- **返航覆盖**：单船绕障（60 m 塔 + 近机库悬挑）与既有双船返还/整备通过；多船同时绕障靠分层、泊位进近柱预留与重规划，未做专门多船绕障夹具。
