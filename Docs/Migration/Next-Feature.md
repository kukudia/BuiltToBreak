# 当前检查点

2026-12-08：驾驶舱爆炸[专项实测](Results/2026-12-08-cockpit-blast.md)发现 C01-5 差异：探索建筑遭直接范围扣血。按 D-39 验收需保持邻近建筑耐久，同时保留地形破坏和失撑；本次只记录现状，未调整玩法。WorldEntry 的攻城波次、换舰和货物检查仍需稳定通过。

2026-12-08：进入内部试玩验收，暂停新增玩法。[验收记录](Results/2026-12-08-internal-playtest.md) 汇总独立存档的离屏 DX12 门禁、Win64 包三项 smoke 和实机步骤。下一步重点从打包主菜单检查清波时右键保持、维修点击和返航重读；通过后按 PR 门禁合入。完整 Unity 对照和发行验收继续分别按 P4/P5 处理。

2026-12-07 修复 Siege 清波时驾驶输入交回 HUD，以及 Ship Actions 的 Undeploy 点击区域。已统一项目内 SpaceKit 的装配朝向。后续用实际鼠标复查清波时仍按住右键的情况，并检查非对称部件和喷口的近景。[本轮记录](Results/2026-12-07-siege-handoff-spacekit.md)

2026-12-07 已统一探索和 Siege 的取景输入。Siege 部署后保留机库镜头，Close 恢复原视角。维修和采集 Bot 已接原版模型和 Chaos 飞行。下一步用实际键鼠复核 F1/F2、机库和驾驶环绕，观察 Bot 急转弯及移动母舰靠泊。[本轮记录](Results/2026-12-07-camera-bot-flight.md)

2026-12-07：修复工坊旋转占格和选中预览、统一鼠标两轴、加入三种仓体网格，并让 Meridian 空机库从构型列表直接部署。见[本轮记录](Results/2026-12-07-workshop-cargo-ship-picker.md)。下一步从正式菜单复核发电机选中材质与三种仓体近景，再实测各镜头上下移动，并复跑 Meridian 场景标记和完整波次。

2026-12-07：工坊和攻城首击、空机库预览及推进器物理限速见[本轮记录](Results/2026-12-07-player-controls.md)。下一步从正式菜单进入工坊和 Meridian，用实际鼠标对照首次按下、连续右键、移出视口松键及 Deploy/Manage 的颜色和构型画面。

2026-12-07 第三十三段：右键镜头、单击交互与友方 AI + 打包——BuildWorkshop 与 Siege 改为右键按下即隐藏光标并进入鼠标视角（`InputKey` 覆盖 + 永久捕获，松开恢复 UI 光标），移除了 0.18 s 长按门槛；Siege 友舰接管从双击改为单击，菜单/工坊/攻城的 UI 命中继续走 `NoCapture`。Ship Actions 换型会在场景中立即重建 `ABTBDesignPreview`（测试断言新 `DesignFile`）。Siege 未控制友方在出库后由 `UpdateDefenderShipAI` 选择最近攻方/核心守卫点，并走 `FFleetPilot` → `ApplyInputFrame` 的模拟输入路径。右键用例在 `BTB.Editor.WorkshopEntry`/`BTB.Editor.SiegeSceneHangar` 通过；正式入口相关用例单独通过，最终包在 `Builds/BTB-Win64-Development`。见[本轮记录](Results/2026-12-07-camera-ai-single-click.md)。

2026-12-07 第三十二段：逐砖机库、Ship Actions 与自由镜头——机库砖块新增 600 耐久、可见性 `Item` 命中、面相邻/地基锚点 BFS、失撑物理碎片和战间基地维修（`BTB.Editor.SiegeSceneHangar` 覆盖真实射线命中、单砖击毁、维修报价/恢复、拆地基整壳脱落）。部署选择改为右侧 Ship Actions 卡片 + 构型下拉框，机库预览镜头保留；`CanChangeHangarDesign` 允许空机库在采集舰初始化前换型。攻城默认自由镜头，右键隐藏光标并控制方向，取消 V 切换。索敌仍只锁定敌方战舰/核心，建筑、基地砖与地形只在实际命中时受伤（`ApplySiegeImpact`）；攻方核心压制间隔临时改为 2.5×。全量 `BTB` 见[本轮记录](Results/2026-12-07-hangar-destruction-ship-actions.md)。

2026-12-07 第三十一段：设计库去重、机库模块砖、部署/索敌与工坊表现——`PrepareWritableDesign` 改为固定写回名 `<构型> Siege/Exploration`，`ArchiveLegacySortieDesigns` 把本机 211 个旧 GUID 副本迁入 `Archive/Sorties`（`BTB.Build.ArchiveSortieDesigns`）。Meridian 机库改用源 2×2×1 金属砖壳体与不透明顶棚（前门 372、顶门 309、22×12×32 重库 562 块，`BTB.Editor.SiegeSceneHangar` 扩展断言），并补 `M_MeridianHangarShell` 的 InstancedStaticMeshes usage。部署面板在选中机库后列出所有适配构型，开波后隐藏并显示 `WAVE/INCOMING/BATTLE/RECOVERY mm:ss`。索敌改为源 4 探针（驾驶舱/中心 + 3 个船体极值），守方不再要求出库到集结点，攻方炮塔首次实弹交火并在开火前复检遮挡。探索 HUD 补 Debug 抽屉（F2）并与 Thruster（F1）互斥；菜单、工坊与攻城改 UI 焦点 + `NoCapture`，消除首次点击被视口吃掉的“双击”感。工坊选中方块改为同网格透明材质高亮，逐次世界脉冲停用。全量 `BTB` 97 项最终 **97/97 通过**（F 轮；C 轮的 `BTB.Editor.AutonomousFlight` 全量时序偶发失败单独复跑通过）；正式入口工坊烟测与 Meridian 攻城烟测均 PASS。

2026-12-07 第三十段：完成度判定——在交接页写明目标四条款的证据链与判定：功能收尾的可执行范围已完成；54 项残留为 Unity 运行时/编辑器对照、实机键鼠与美术、打包帧时等外部验证，已在审计登记。全量套件三次 **95/95**。

2026-12-07 第二十九段：M01 设置滑条——暂停面板 VOLUME/LOOK 改为 `SSlider`，控制器新增 `SetMasterVolume`/`SetMouseSensitivity` 绝对设置接口，滑条即时保存并刷新读数；`PauseMenu` 测试继续通过。全量复跑 **95/95**；其间观察到 `SiegeFleetRefit` 一次 quote 5→6 的偶发失败，单独与下一次全量均通过，已记录待专项复现。

2026-12-07 第二十八段：交接整理——新增[最终交接](Results/2026-12-07-final-handoff.md)，汇总 RVO、C01-8、U01-14、M01、W01-5 的证据、95/95 复跑与 54 项残留分组；Feature-Chronology 的 RVO 行更新为物理穿越、20 舰帧时与 Unity 数值已验。全量套件仍 **95/95**。

2026-12-07 第二十七段：W01-5 同负载——交火台架新增 `-BTBStructures=N`，20 舰 + 8 栋 113 模块建筑实测 P95 11.16→11.49 ms（+0.33 ms），两档均低于 12 ms；单栋结构 1 批次/113 实例/4.6–5.1 ms。见[结构预算记录](Results/2026-12-07-structure-budget.md)。碎片与打包帧时待补。

2026-12-07 第二十六段：稳定性复跑——同一二进制连续两次全量 `BTB` **95/95**（`Chronology-FullSuite-A/B.log`），包含新增的 `PauseMenu`、`StructureBudget`、`FragmentCleanup` 与既有的 `WorldEntry`、`SiegeInterwaveSweep`、`FleetAvoidancePass`、`CargoSpill`；未出现顺序依赖或此前的地形流送/天气闸门失败。

2026-12-07 第二十五段：S01-5 六机库规则——`BTB.Siege.Hangar` 新增 6 库通过用例（默认上限 6，第 7 座仍拒绝），确认 1/2/4/6 的计数边界；泊位/净空沿用重/轻机库与 Finch 包围盒用例。完整 6 库布局的运行时泊位与画面仍待做。全量 `BTB` 套件 **95/95 通过**。

2026-12-07 第二十四段：C01-8 距离清理——`ABTBFragment` 每 0.5 s 检查与玩家的距离，超过 `CullDistanceCm`（默认 20000）累计 `CullGraceSeconds`（默认 10 s）后销毁，回到近处立即清零；`BTB.Sim.FragmentCleanup` 覆盖近距重置、远距累计与到点回收。全量 `BTB` 套件 **95/95 通过**。C01-8 只剩 32 组上限与双端录像对照。

2026-12-07 第二十三段：补充[剩余验收审计](Results/2026-12-07-residual-audit.md)——把 54 项部分完成按"可用 UE 自动化关闭 / 需 Unity 运行时对照 / 手动与美术 / 范围另议"分组，并给出关闭方式。下一批可自动化项：C01-8 的 200 m 残骸清理、S01-5 六机库样本、S01-8 基地驻军编辑、W01-5 同负载帧预算、K01 探索实弹、R01-4 实键盘。全量 `BTB` 套件仍 **94/94**。

2026-12-07 第二十二段：W01-5 结构提交采样——新增 `BTB.Editor.StructureBudget`：113 模块在同一网格/材质下合并为 **1 个可见批次、113 个实例**，构建耗时 **4.6–5.1 ms**（编辑器两轮，含组件注册与批次创建）；断言批次=1、实例=模块数、构建 <250 ms。全量 `BTB` 套件 **94/94 通过**。W01-5 剩余同负载帧预算与残骸预算。

2026-12-07 第二十一段：主音量改走 `BTBAudio` Master 总线——`UBTBGameSettings::Apply` 优先取 GameInstance 的音频子系统并 `SetBusGain(Master)`，`ApplyBusGains` 同步 Master 子混音；没有音频子系统时退回音频设备的 transient primary volume。`PauseMenu` 断言调整后 Master 总线增益与存档一致。全量 `BTB` 套件 **93/93 通过**。M01 只剩菜单/暂停布局与美术对照、设置滑条/总线细项、工坊相机灵敏度。

2026-12-07 第二十段：设置灵敏度扩散到正式镜头——探索相机、攻城自由镜头（`ReadBTBSiegeActions` 的 look delta）与试炼相机都乘用户灵敏度；世界控制器暴露 `GetMouseSensitivity`，`PauseMenu` 测试断言调整后控制器即时采用新值。全量 `BTB` 套件 **93/93 通过**。M01 只剩布局/美术对照、设置滑条/总线细项与工坊相机覆盖。

2026-12-07 第十九段：M01 设置持久化接入——新增 `UBTBGameSettings`（`USaveGame`，槽 `BTBSettings`）保存主音量与鼠标灵敏度；主菜单/世界控制器启动时应用，暂停面板 VOL±/LOOK± 即时保存并刷新读数，探索相机转向使用灵敏度乘数。`BTB.Editor.PauseMenu` 扩展为暂停/恢复、探索重开、设置往返与读数校验（测试后写回原值）。见[暂停与设置记录](Results/2026-12-07-menu-pause-settings.md)。全量 `BTB` 套件 **93/93 通过**。M01 只剩布局/美术对照、滑条/总线细项与攻城/试炼镜头灵敏度。

2026-12-07 第十八段：暂停菜单补 RESTART——`ABTBWorldGameMode::RestartFromPause` 在探索中先结算货物再重开当前构型，在攻城就绪时调用既有 `RestartSiege`；`BTB.Editor.PauseMenu` 扩展为暂停/恢复/重开三段，并等待重开后的探索重新就绪。全量 `BTB` 套件 **93/93 通过**。M01 只剩音量/鼠标设置页、独立持久化与菜单布局画面。

2026-12-07 第十七段：M01 暂停菜单接入——新增 `UBTBPauseWidget`（Slate 灰盒，Resume/Main Menu）与世界控制器的 Esc 暂停/恢复：暂停时 `SetPause(true)`、UIOnly 输入与光标，Esc 在覆盖层内恢复；`BTB.Editor.PauseMenu` 验证打开/暂停、关闭/恢复与 Resume 路径。Esc 不再直接回主菜单，而是走暂停→Main Menu（与 Unity 的 PauseMenu 一致）；P 仍直接返航。暂停中的 Restart 与独立设置页仍待做。全量 `BTB` 套件 **93/93 通过**。

2026-12-07 第十六段：U01-14 货舱视图补特殊部件标记——每个特殊物品在货舱内生成一个青色 ISM 方块，数量随库存更新；`CargoSpill` 断言特殊仓 2 个标记、金币仓 0 个，灯/液位/模型数量三项均通过（灰盒）。同时给 `WorldEntry` 的探索座舱爆炸加了出生列地形就绪等待，修复从攻城返回后流送未完成导致的空爆区采样。全量 `BTB` 套件 **92/92 通过**。Backlog 现为 **17 完成、54 部分完成、0 未实现**。

2026-12-07 第十五段：20 舰交火帧时采样（`BTBFleetEngagementGameMode`，Editor `-game`，1280×720 DX12，6 s 暖机 + 2×30 s 采样）：RVO 开 P95 11.16 / P99 11.61 ms，关 10.94 / 11.26 ms，差 **+0.22 ms（约 2%）**，均低于 12 ms 的 P2 预算；两档开火与命中数接近。限制是编辑器 `-game`、每档两轮、尾帧受 Editor GC 影响，只作开销量级参考。C02 只剩自然波次遭遇与 Unity 录像逐帧。

2026-12-07 第十四段：正式入口 RVO 调用链核对——`BTB.Editor.WorldEntry` 的正式 Meridian 攻城记录 `solves=30`、`samples=1`、`pairs=0`、`corrections=0`：入口确实通过 `ApplyAutonomousFlight` 提交样本；夹具即时击杀攻方、守方多数时间处于机库引导，未形成自然的两舰威胁对。正式波次的自然会车仍需专门场景（让攻守双方同时巡航）验证。全量 `BTB` 套件 **92/92 通过**。

2026-12-07 第十三段：稳定性复跑——同一二进制连续两次全量 `BTB` 均 **92/92 通过**（`Chronology-FullSuite-A/B.log`），两次都包含 `WorldEntry`、`SiegeInterwaveSweep`、`FleetAvoidancePass` 与 `CargoSpill`，未再出现此前的连锁失败或天气闸门窗口失败。见[稳定化记录](Results/2026-12-06-worldentry-stability.md)。剩余工作集中在 55 项部分完成：RVO 自然波次与 20 舰战场帧时、Unity 录像逐帧、实机键鼠与美术表现。

2026-12-06 第十二段：同机复跑 Unity 固定基线的 `stacked` 与 `wall` 航线：错层航线最小中心距 18.00 m、右舷偏移 ≤0.005 m、0 配对/0 修正；墙航线舰心峰值 34.70 m、越过墙厚时舰底 30.22 m、0 配对/0 修正、无损坏。两者与 UE 的"错层不配对"规则、静态避障通道分工一致。head-on/stacked/wall 三条固定航线的双端数值对照完成；录像逐帧、自然波次遭遇与 20 舰战场帧时仍待验。全量 `BTB` 套件保持 **92/92**，本轮无代码改动。

2026-12-06 第十一段：新增 `BTB.Editor.FleetAvoidancePass` 物理穿越夹具——两艘 Finch 用正式 `ApplyAutonomousFlight` 对头飞行，3.4–3.7 s 交换位置，最小中心距 1,986–2,034 cm（半径和 1,790 cm），配对 29–31/修正 338–366，无驾驶舱损失。同机复跑 Unity 固定基线 `head-on`：开启 RVO 27.70 m、右舷 14.17 m、2 配对/20 修正；`-no-fleet-rvo` 26.89 m、0 偏移；两侧均完成且无损坏。全量 `BTB` 套件 **92/92 通过**。C02 的"实际穿越"与 Unity 数值对照已补，剩自然波次遭遇、20 舰战场帧时与录像逐帧。

2026-12-06 第十段：M02 BattleAttract 按 [DecisionLog D-40](DecisionLog.md) 决定不重建。Unity 的 Attract 是纯展示背景（内置基地/四舰、65 s 循环、不读玩家蓝图、不写存档），UE 主菜单已用 `BTBMenuDesignPreview` 展示所选构型的实时预览；重建需要独立关卡、美术与隔离的 AI 战斗循环，不携带玩法规则。Backlog 现为 **16 完成、55 部分完成、0 未实现**，剩余部分完成主要是 Unity 数值/画面对照、实机键鼠与美术表现。全量 `BTB` 套件最近一次 **91/91 通过**，本轮无代码改动。

2026-12-06 第九段：U01-14 货舱视图接入灰盒：每个绑定货舱一条按内容缩放的液位条（金币/特殊件/科技为金/青/紫）与一盏供电灯（绿/红），由 `FCargoHold` revision 驱动；`BTB.Editor.CargoSpill` 断言每仓都有视图且金币仓读数 7/100。C01-5 径向耐久伤害按 [DecisionLog D-39](DecisionLog.md) 记录为不启用并关闭条目（Unity 无运行时调用者）。`WorldEntry` 波次预算从 45 s 提到 60 s：latent `StartTime` 含地图加载与菜单，30 s 龙卷风加返航在旧预算下会超时。全量 `BTB` 套件 **91/91 通过**。未实现只剩 M02 BattleAttract。

2026-12-06 第七段：`WorldEntry` 的偶发失败拆成两个夹具问题并修复。等待可驾驶守方期间把 `BaseWeaponDamage` 置 0，避免攻方把核心打穿（曾出现 `status=Base core destroyed.`，整波未结算）；波次 1 龙卷风时长改为 30 s，保证击杀攻方时天气闸门仍可观测（此前 18 s 会在出库较慢时提前结束）。`SiegeInterwaveSweep` 的 `The wave never cleared` 定位为夹具未关闭天气，`BeginWave` 前把 `WaveWeatherChance` 置 0。全量 `BTB` 套件 **91/91 通过**，两项自动化连续绿。Backlog 同步：删除 3 条重复 W01 行；B02/B03/B06/R02/W02/X01/M01/V01/U01-1/U01-5 按现有实现改为部分完成。**未实现只剩 U01-14 货舱视图、C01-5 径向伤害（产品待定）、M02 BattleAttract 三项。**

2026-12-06 第四段：`ABTBVehicle::FragmentLifeSeconds` 从 30 s 对齐到 Unity 的 10 s 最短寿命；`ABTBFragment::LifeSpanExpired` 先广播转换再销毁，`BTB.Editor.CargoSpill`、`BTB.Editor.WorldEntry`、`BTB.Editor.SiegeInterwaveSweep` 与四个 `BTB.Salvage` 测试通过。C01-8 只剩 Unity 的 200 m 距离清理与 32 组上限未单列。全量套件结果见[货舱掉落记录](Results/2026-12-06-cargo-spill.md)。下一项转向待验收清单里最早可推进的条目。

2026-12-06 第三段夜班：`BTB.Editor.WorldEntry` 的两条失败已定位为测试自身的时序假设，不是玩法缺陷。双击友舰现在等到守方出库到集结点（`RouteLeg == 2`）后再执行，攻方压制只在点击序列完成后开始；返航倒计时断言改为对照关卡的 120 秒配置上限，不再写死 59 秒。新增 `IsDefenderPilotable` / `HasPilotableDefender` 收拢原有点击判据，玩家行为不变。单独运行与全量 `BTB` 套件（90 项）均通过。见[稳定化记录](Results/2026-12-06-worldentry-stability.md)。同一轮补了 `BTB.Editor.CargoSpill`：被毁货舱按原内容只掉一次，覆盖 C01-8 的货舱部分（见[记录](Results/2026-12-06-cargo-spill.md)）。下一项是 C01-8 剩余部分：碎片/残骸寿命从 30 s 对齐源的 10 s 最短寿命，以及残骸转掉落时序与距离清理。

2026-12-06 第二段夜班：`03ac9ecc`/`fbdb05a2` 的舰队水平会车已接入共用自律飞控。每 0.1 s 用上一帧快照求解，保留 2.5 s 水平与高度过滤、8 邻居、对头右舷 0.35 偏置、修正门控与过期清理；RVO2 只移入 ORCA Agent 层，静态障碍、路径和高度仍由现有飞控负责。默认开启，`-no-fleet-rvo` 与 `BTB.FleetRVO 0` 关闭。`BTB.Nav.FleetAvoidance` 与 `BTB.Editor.FleetAvoidance` 通过（正式探索 PIE：15 个配对样本、170 次修正、2 舰间距 2,685 cm）。全量 `BTB` 套件 90 项中 89 项通过、1 项失败，仍是既有 `BTB.Editor.WorldEntry` 的两条断言；`BTB.Editor.SiegeInterwaveSweep` 本轮通过。证据见[本轮记录](Results/2026-12-06-fleet-avoidance.md)。下一项按最早未闭环回到 `C01-8` 爆炸释放货舱；两舰物理穿越、20 舰求解耗时与 Unity 录像对照仍挂在 C02。

2026-12-06 夜班交付四项：基地工坊 DOOR 开口切换、守方舰越界 `Scrap`、热栏右键清空、共用 HUD 核对；`BTB.Build` 8 项加 `BTB.Editor.HangarResize`、`BTB.Editor.HotbarMaterials`、`BTB.Editor.SiegeIslandBoundary` 共 11 项在 DX12 PIE 全部通过（`Saved/Logs/Chronology-Regression.log`）。全量 `BTB` 套件 88 项中 86 项通过、2 项失败：`BTB.Editor.WorldEntry` 的两条断言在单独运行和临时关闭守方越界检查后仍失败，属既有问题；`BTB.Editor.SiegeInterwaveSweep` 在全量套件中报“wave never cleared”，单独运行通过，属顺序／时序不稳定。证据见 `Saved/Logs/Chronology-FullSuite.log`、`WorldEntryAlone.log`。`WorldEntry` 的点击资格要求 `Bay.RouteLeg == 2`，而测试在攻方出现后立即双击友舰；已在本地试过“等到 `GetLaunchedCount() > 0` 再点击”，但因同一分支会跳过后面的攻方压制，45 s 预算耗尽，改动已撤回。下轮应把点击等待与攻方压制分开，或让测试在出库完成后再开始结算计时。`03ac9ecc` 的移植方案见[会车避让移植准备](Results/2026-12-06-lane-avoidance-plan.md)，该条已按方案实施并通过两项自动化。

`34725ef3` 战间残骸回收已接入正式 Meridian 入口：整备期开启扫描带，攻方残骸按 4 s 带、0.25 s 间隔、每次 6 组预算回收，遵守 10 s 碎片展示期，跳过带前方、友军与建筑，带扫完且无待处理才收尾。`BTB.Salvage.InterwaveSweep` 与 `BTB.Editor.SiegeInterwaveSweep` 均 1/1 通过。剩余表现层（扫描带／周界／三行 HUD）未做。[本轮记录](Results/2026-12-06-interwave-sweep.md)

扫描带、周界与两行 HUD 已接（调试线与引擎小字体，灰盒），剩余的是回收粒子与实际画面对照。

`d7fb4a29` 的机库开口方向已补玩家入口：基地工坊选中机库后可用 `DOOR` 按钮在前门／顶门间切换，改动即时写盘并进入撤销重做。`BTB.Editor.HangarResize` 1/1 通过（前门落盘、撤销回顶门、重做回前门）。前门接触、完整出库交接、屋顶泊位运行和失电处置仍是运行验收项，按本轮要求不重复测试已写好的导引代码。见[机库开口方向](Results/2026-12-06-hangar-entrance.md)。

`5548acf0` 共用战斗 HUD 已静态核对：源提交把探索与攻城 HUD 合并为共享 Prefab、主题、名牌与通知栈，UE 的 `ABTBSiegeHUD` 已同时服务两模式，名牌、击杀战报、耐久面板、精英波和阵营筛选都有对应实现，无缺失玩法规则；Unity Prefab 动效、字体与逐像素主题归入 U01 美术对照。见[共用战斗 HUD 核对](Results/2026-12-06-shared-combat-hud.md)。`6e49aa8e` Meridian 示例与 `8a8be0ff` 随机天气已在 B04、T01 有正式入口和证据，不重复实现。

`03ac9ecc` 舰队水平会车避让（`fbdb05a2` 默认启用）已迁移：源用 RVO2/ORCA 做互惠避让，UE 移入快照循环与 ORCA Agent 层，`FlightPerception` 的远近场减速与让行保留。方案、常量、接入点与验收夹具见[会车避让移植准备](Results/2026-12-06-lane-avoidance-plan.md)，结果见[会车避让](Results/2026-12-06-fleet-avoidance.md)。`3dce3209` 的右键清空已接入并通过 `BTB.Editor.HotbarMaterials`（清空写盘、空格不响应），剩余格间拖动换位与从部件栏拖入（详情行已接到统计面板）。`5b1e61ef` 的守方未停泊舰越界已改为按源移出编成，`BTB.Editor.SiegeIslandBoundary` 1/1 通过（部署数归零、仍处 Battle）；实际驾驶镜头与画面对照待做，见[攻城浮岛](Results/2026-12-06-siege-island.md)。

`3dce3209` 的八格快捷栏已存部件与材质并通过 DX12 PIE，剩余部分见上。[材质热栏记录](Results/2026-12-06-hotbar-materials.md)

`416d7853` 结构材质与 `5b1e61ef` 攻城浮岛主体都已通过 DX12 PIE，材质断裂粒子与实际画面对照待做。[结构材质记录](Results/2026-12-06-structural-materials.md) · [攻城浮岛记录](Results/2026-12-06-siege-island.md)

[部件表制作](PartCatalogAuthoring.md) 已覆盖 UE 目录现有的主要数值。分散在各玩法模块的字段仍记在 B06。

`9fd98e39` 的探索炮击地形已接通。版本化差量、会话保留、建筑失撑、建筑工坊和流送已有对应代码。

`9576c820` / `c192279e` 的内置据点复制已通过正式工坊 DX12 PIE。据点生成和部署预览也通过正式工坊 DX12 PIE。下一项按序核对 `b5d6eb67`、`0895c794`、`eec9adcf` 至 `3056d41a` 的攻城规则、部署、修缮与波次奖励。

`eec9adcf` / `e8c3ba16` 的舰队战间修缮已接入 Meridian，DX12 PIE 通过。场景机库点选也已接入。模式、编辑入口和菜单已静态核对。

## 部件表制作已接入

Unity `25b5ce24` 增加了由 `Assets/Resources/BlockData/Blocks.csv` 生成部件 Prefab 字段的编辑器工作流。UE 已切换到 [DataTable 与逐部件 Data Asset](PartCatalogAuthoring.md)；旧目录归档用于一次性迁移和对照。

从 Unity 表头、导入检查和固定基线的部件定义核对 UE 是否已有等价制作入口。若存在缺口，在 UE 项目内补齐可重复的表格导入与错误反馈，并验证部件 ID、构型重读及工坊部件栏从同一份目录取值。

[炮型迁移记录](Results/2026-12-05-turret-weapons.md)

`e69fc0e5` 预测算法已提交，当前工作区的正式调用链已接入并通过两项自动化，调用链仍依赖未提交炮塔改动。详见[实弹预测](Results/2026-12-06-projectile-lead.md)。`58d539b5` 基地工坊机库扩缩已通过 DX12 PIE。返航已有结算与修缮，自动停靠的推进、加速度与对准行为仍有差异。

`ffd6dc00` 的 F02 已补通用推进器对准与按需供电，并补入 B06 小型悬浮推进器。正式入口为主菜单 → 工坊 → 飞行部件，或选择 Finch 后开始探索。复测步骤见 [推进器迁移与验收](Results/2026-12-06-thrusters.md)。

推进器表现补齐：探索 F1 面板打开后可直接点选 Hover、Main、Universal；松键后主推和通用推进按共享 2.5/s 速率衰减。通用喷口的双喷焰对齐实际开口，渲染帧限速转向不等待物理步。两种悬浮推进器共用朝下模型。[素材与重烘焙](PartArt.md)

`58d539b5` 的 Meridian 前门返航、停靠与带电离库已通过 DX12 PIE；屋顶垂直出入和普通飞控交接已有代码。前门接触、完整离库交接、屋顶泊位以及失电待另行验证。

`80f5de7d` 的自动占地、取消部署退款和带碰撞的透明无阴影顶棚已接入。已核对据点生成的 64 米限制和自动占地的存档边界。下一项为 `8305d23c` 舰船局部路径回退，先从固定基线的敌舰入口确认多段遮挡的回退触发条件，再对照 UE 生产路径。[验收记录](Results/2026-12-06-free-building-and-undeploy.md)
