# 2026-12-17 V5 示例模块去大件：全部改用 Definitions 中的 ≤2 m 边长 Part

UE 5.9.0 / CL 61469031，Win64 Development，分支 `main`。本轮在已确认的 V4 六建筑 / 三基地构型上，**不改外形、占地、体积、供电、炮塔/机器人/仓库布局与驻军快照**，只把示例 JSON 中所有“存在 3 m 及以上边长”的 Part 替换为 `Content/BTB/Data/Parts/Definitions` 中已有的标准小件：`DA_Part_1x1x1`、`DA_Part_2x1x1`、`DA_Part_2x2x1`、`DA_Part_2x2x2`（以及原本就是 1–2 m 的功能件）。`Hangar` 仍是 `DA_Part_Hangar` 的功能实例，保留已确认的 40×32×18、34×26×14、36×28×16、26×14×34 机库尺寸。

## 做法

- 在 [demo_design.py](../../../../Tools/Design/demo_design.py) 新增 `tile_large_part()` / `Design._add_tiled()`：当生成器写入一个 canonical 边长 ≥3 m 的旧大件（`Armor12x6x2`、`Armor2x6x16`、`Structure_10x1x8`、`Structure_12x1x10`、`Structure_1x3x8`、`Structure_1x4x9`、`Structure_2x3x5`、`Structure_2x8x2`、`Structure_4x1x2`、`Structure_8x1x8`、`Structure_8x3x1`）时，`Design.add` 在其**原旋转局部盒**内精确铺满小砖：
  - 2 m 高/厚层：`2x2x2`、`2x2x1`（yaw 0/90）与 `1x1x1`；
  - 1 m 高/厚层：`2x1x1`（yaw 0/90）与 `1x1x1`；
  - 叠放后砖块总体积、并集包围盒与原大件完全一致；`Build.add` 的重叠检测/标签索引也按展开后的每块砖登记。
- 因此生成器里的 `Armor*` / `Structure_*` 只是**造型源尺寸**，写入 JSON 的每一行都是小件；`Design.validate` 新增断言：非 `Hangar` 的每个模块最短/最长边均 <3 m，且必须来自 Part 目录。`Hangar` 例外（功能件）。
- `Design.validate` 的全局重叠检查从 O(n²) 改为 4 m 空间哈希，支撑 2 万–3 万砖块的设计校验；生成器仍能完整跑完并保持零重叠。
- 更新测试/预算：[BTBDemoDesignRequirementsTest.cpp](../../../../Source/BuiltToBreak/Private/Siege/Tests/BTBDemoDesignRequirementsTest.cpp) 断言每个非机库模块边长 ≤2 m，部署模块上限由 9,000 调整为 35,000；[BTBWorldEntryTest.cpp](../../../../Source/BuiltToBreak/Private/Gameplay/BTBWorldEntryTest.cpp) Harbor 期望模块数更新为 18,856 + 2,160 机库壳体 = 21,016；基地部署相关 PIE 测试的等待上限按新部署耗时上调（`SiegeSceneHangar`/`SiegeShipPicker` 75 s、`SiegeRecoveryAvoidance` 260 s、`SiegeRecoveryDeadline` 160 s、`SiegeFleetRefit` 130 s、`SiegeInterwaveSweep` 220 s、`HangarEnvironmentDamage` 110 s、`WorldEntry` 的若干 15–90 s 等待放宽）。
- 重新生成：[demo_buildings.py](../../../../Tools/Design/demo_buildings.py)、[demo_bases.py](../../../../Tools/Design/demo_bases.py)。文档更新见 [Buildings-Design.md](../../../../Tools/Design/Buildings-Design.md)、[Bases-Design.md](../../../../Tools/Design/Bases-Design.md)。

## 附带：CLEAR 字样变清晰（同日追加反馈）

用户反馈“SIEGE CLEAR 字样太糊了需要变清晰”。根因是 [BTBSiegeHUD.cpp](../../../../Source/BuiltToBreak/Private/Siege/UI/BTBSiegeHUD.cpp) 之前用 `GEngine->GetMediumFont()`：它是 Engine 自带的**离线小位图字体**，为了达到 13.5% 画布高度被整体放大约 8 倍，再加上 1.03/1.08 的缩放光晕副本与 1.04 的缩放阴影副本，字形边缘被双线性放大成一片发虚的薄荷色。

- 现在 CLEAR 使用**运行时缓存字体**：为一个 `UFont`（`FontCacheType=Runtime`、Transient）挂上项目 Slate/UMG 同一套 `NotoSansSC-Bold.ttf` 复合字体（[BTBTypography.h](../../../../Source/BuiltToBreak/Private/UI/BTBTypography.h) 新暴露 `Family()`），`FCanvasTextItem` 按最终像素尺寸光栅化字形，不再放大位图图集。
- 用 `FSlateFontMeasure` 拟合可见字高 = 13.5% 画布高（Noto 行盒约 0.66×字高，按行盒 13.5%/0.66 适配），宽度仍限制 70% 画布；`Pose.Scale` 只作用于回弹（1.28→1.0，截图停在约 0.18 s 时约 1.03×）；中文“肃清”走同一 TTF 字形。
- 去掉所有缩放光晕副本，改为 **8 方向 2–4 px 深色描边 + 短投影**（都是清晰字形层，不是模糊副本），主色提高到实心薄荷 `(0.66,1.0,0.83)`。字高约 120 px（1600×977），轮廓锐利、亮天空下对比清楚。
- 验证：`BTB.UI.WaveClear` 纯动画/尺寸规则仍通过；编辑器 `-BTBSiegeSmoke -SiegeBase=Content/Demo/Bases/Citadel.json` 新截图 [CLEAR-Editor-1600x977.png](CLEAR-Editor-1600x977.png)（旧版对照见 V4 记录中的历史截图描述/可在 `LocalArtifacts/v5-work/` 查看），总览见 [Overview-Editor-1600x977.png](Overview-Editor-1600x977.png)。最终打包版截图见下节。

![清晰的 CLEAR（1600×977 编辑器 PIE 截图）](CLEAR-Editor-1600x977.png)

返航小修：V5 的 21k 模块 Harbor 在慢帧下，返航从 approach 进泊位时旧判定（5 cm + 0.5°）过紧——船停在 approach 下方 8 cm / 偏离 1.4 cm 处 29 s 后被判 stalled 并拆船，导致 WorldEntry 波次 2 无法开始。已在 [BTBSiegeRecovery.cpp](../../../../Source/BuiltToBreak/Private/Siege/BTBSiegeRecovery.cpp) 把进近判定放宽为 25 cm / 30 cm/s / 2°、泊位判定 20 cm / 30 cm/s / 2°（仍是动力飞回、不使用辅助），`WorldEntry`、`SiegeRecoveryAvoidance`、`SiegeRecoveryDeadline` 复跑均 Success。

## 替换前后指标

| 建筑 | V4 大件块数 | **V5 小件块数** | 高度 | 炮塔/维修/采集 | 发电/中继 | JSON |
|---|---|---|---|---|---|---|
| Dry Dock | 1346 | **2377** | 41 m | 52 / 42 / 42 | 6 / 57 | 522,388 B |
| North Watch | 988 | **1677** | 33 m | 52 / 42 / 42 | 6 / 59 | 386,455 B |
| Sky Relay | 902 | **3259** | 43 m | 60 / 42 / 42 | 6 / 51 | 728,708 B |
| Split Gate | 980 | **1724** | 34 m | 54 / 42 / 42 | 6 / 41 | 398,906 B |
| Storm Spire | 906 | **2199** | 43 m | 66 / 42 / 42 | 7 / 47 | 512,876 B |
| Wind Arch | 909 | **1549** | 43 m | 50 / 42 / 42 | 6 / 21 | 342,813 B |

| 基地 | V4 块数 / 运行模块 | **V5 块数 / 非机库 / 运行模块** | 机库 | 炮塔/维修/采集 | 发电/中继 | JSON |
|---|---|---|---|---|---|---|
| Harbor | 1577 / 3,735 | **18,858 / 18,856 / 21,016**（壳体 2,160） | 2 | 192 / 168 / 168 | 26 / 49 | 4,400,117 B |
| Citadel | 1763 / 5,115 | **22,063 / 22,059 / 25,415**（壳体 3,356） | 4 | 192 / 168 / 168 | 26 / 49 | 5,139,248 B |
| Crown | 2025 / 7,069 | **27,215 / 27,209 / 32,259**（壳体 5,050） | 6 | 192 / 168 / 168 | 26 / 49 | 6,368,080 B |

体积/占比不变：Harbor/Citadel/Crown `other_volume` 100,618 / 118,946 / 144,978 m³，`other_share` 68.6 / 62.7 / 58.4 %；高度 48/54/60 m、包围盒 120×100 / 136×108 / 168×128 m、机库与核心位置、驻军（Finch 95 / Pike 120 / Manta 116）均与 V4 一致。非机库模块类型只剩 `1x1x1`、`2x1x1`、`2x2x1`、`2x2x2` 与功能件（Turret、RepairBotContianer、CollectionBotContainer、PowerGeneratingUnit、PowerTransmissionDevice、CargoHold、CoinHold、TechnologyHold）；所有 JSON 已扫描 **0 个**边长 ≥3 m 的非机库 Part。

## 验证

### Editor 生成与校验

- `demo_buildings.py`（0.9 s）：六座建筑全部 `OK`，块数 2377 / 1677 / 3259 / 1724 / 2199 / 1549，电压/负载/驻军全通过。
- `demo_bases.py --check`（3.2 s）：Harbor / Citadel / Crown 全部 `OK`；`turrets=192 repair=168 collect=168 gen=26 relay=49`、机库数 2/4/6、`other_share` 68.6/62.7/58.4 % 与 V4 一致；再次运行 JSON 字节级一致。
- 9 份 JSON 全量扫描：非 `Hangar` 模块边长 ≥3 m 的数量为 **0**；出现的全部 Part 都在 `Content/BTB/Data/Parts/Definitions` 有对应 `DA_Part_<name>.uasset`（`Design.validate` 新增该检查）。
- `BTB.Editor.DemoDesignRequirements` / `DemoServices` / `StructureEmplacementExamples`：**3/3 Success**（`LocalArtifacts/v5-work/tests-quick.log`），并新增断言：非机库模块每边 ≤2 m；模块预算 ≤35000。

### PIE 回归（新规模）

Citadel 25,415 运行模块下，逐个/批量运行结果（`LocalArtifacts/v5-work/`）：

| 测试 | 结果 | 备注 |
|---|---|---|
| `SiegeSceneHangar` | Success（92 s） | 等待上限 16→75 s；自由视角宽限从“阶段就绪”起算 |
| `SiegeShipPicker` | Success | |
| `HangarEnvironmentDamage` | Success | 等待上限 45→110 s |
| `SiegeFleetRefit` | Success | 65→130 s |
| `SiegeInterwaveSweep` | Success | 120→220 s |
| `SiegeRecoveryAvoidance` | Success（123 s） | 160→260 s |
| `SiegeRecoveryDeadline` | Success（~65 s） | 75→160 s |
| `WorldEntry` | **Success**（~216 s） | V5 模块数 18856+2160=21016、波次 1/2 结算、修复、换舰、返回、重试全部通过；同时修好两项探索旧断言与返航进近阈值 |
| `ExplorationBuildingDefense` | Success | Dry Dock 2377 模块 / 52 炮塔 |
| `GeneratedOutpost` / `OutpostExamples` / `StructureArt` / `StructureBudget` | Success | 探索流送建筑与分享批次 |

### 全量套件

- **V5 首次全量**（`LocalArtifacts/v5-work/full-suite.log`，build26/测试修复前，129 项，940 s）：**126 Success / 3 Fail** —— `MeridianRepairSortie`（Citadel 部署/卸载后 55 s 清理上限过紧）、`WorldEntry`（两项探索旧断言：共享批次假设与金币包合并；返航慢帧阈值）、`BTB.Sim.Vehicle`（既有间歇时序）。该次已验证 `HangarEnvironmentDamage`、`SiegeFleetRefit`、`SiegeInterwaveSweep`、`SiegeRecoveryAvoidance`、`SiegeRecoveryDeadline`、`SiegeSceneHangar`、`SiegePilotDeathCamera`、`SiegeShipPicker`、`DemoDesignRequirements`、`StructureEmplacementExamples`、`ExplorationBuildingDefense` 等全部通过。
- 修复后定向复跑：`WorldEntry` **Success**（216 s，两波结算、修复、换舰、返回与重试全部通过；探索两项断言与 BlockWear 叠加层过滤修正）、`MeridianRepairSortie` **Success**、`SiegeRecoveryAvoidance` / `SiegeRecoveryDeadline` **Success**（放宽进近/泊位阈值后）、`AutonomousFlight` Success；`BTB.Sim.Vehicle` 仍为既有间歇失败（单独运行通过/失败均出现过，本轮未改）。
- 收尾时的最终全量（`LocalArtifacts/v5-work/full-suite-final.log`，build9）按用户“准备进行收尾提交”的要求提前终止：终止前完成 **58/58 全 Success**（含 `MeridianRepairSortie`、`HangarEnvironmentDamage`、`SiegeFleetRefit`、`SiegeInterwaveSweep`、`SiegeRecoveryAvoidance` 等），未跑完的剩余测试未计入结论。
- 因此不能宣称最终全量 129/129 全绿：已验证 V5 相关项全部通过，`BTB.Sim.Vehicle` 为既有时序偶发。

### 打包版

- 本轮收尾**尚未重新打包 V5**。现有 `Builds/V4-20261215` 是 V4 数据（旧 `Armor*`/`Structure_*` 大件 + 旧 CLEAR 位图字体），不能用它验证 V5；V5 的小件设计、清晰 CLEAR 需在后续重新 `BuildCookRun` 后做打包版 smoke/菜单/截图确认。
- 已在编辑器/PIE 验证：`-BTBSiegeSmoke -SiegeBase=Content/Demo/Bases/Citadel.json`（1600×977）通过，新 CLEAR 截图 `CLEAR-Editor-1600x977.png`；主菜单/攻城主菜单使用 `BTBMenuDesignPreview` 的 ISM 批次，可在新包中复核。`Builds/V4-20261215` 中 V4 数据与截图仅作历史对照。

## 性能与预算影响（必须知悉）

- 为保持已确认的 V4 构型不变，每个 6 m 高、16 m 长的 2 m 厚装甲墙需要 24 块 `2x2x2`，每块 10×12 m 的 1 m 甲板需要 60 块 `2x1x1`；基地体量决定了模块数从 3.7k–7.1k 涨到 **21.0k–32.3k**（运行模块）。这无法靠“更薄的墙”降低：1 m 厚 `2x2x1` 墙面与小砖数相同（都按 2×2 m 面铺），只有改外形/体积或允许 ≥3 m 大件才能显著降低。
- 实测代价（本机 PIE，DX12）：Citadel 部署约 24–26 s，PIE 退出/切图卸载 25k 组件约 20–23 s（`UWorld::AddToWorld: unregistering components ... took 22747 ms`）；Crown 更高。打包版也需观察（见下）。
- 因此把 `DemoDesignRequirements` 部署模块预算从 9,000 提到 35,000，并相应放宽基地测试的等待上限；`DemoDesignRequirements` 仍要求 192 炮塔 / 168 维修 / 168 采集 / 26 发电 / 49 中继、体积占比 ≥55%、机库和核心覆盖等全部 V4 指标。
- 如果后续要求“小件 + 保持 V4 构型 + 低模块数/不卡顿”三者同时成立，需要改动以下之一：允许部分 ≥3 m 的结构件、重新设计更简洁的基地轮廓、或将静态砖块改成实例化渲染/碰撞（当前每个模块一个 `UStaticMeshComponent` 是部署/卸载开销来源）。本次仅完成用户指定的部件替换，未做上述架构改动。
