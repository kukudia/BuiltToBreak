# HY-Sandbox → BuiltToBreak 待移植功能 Todo

范围：固定基线 `a07efb538dd96963cad2bf084ca840326cdeeade` 的正式玩家流程，以及依赖的场景、部件、工具和兼容数据。核对依据为 Unity 正式场景/Prefab 序列化/`Assets/Scripts`，以及 UE 正式菜单、地图、GameMode 与 `Source`。**证据与现状**见文末逐组明细；本表是开发与验收用的 todo。

状态：`[ ]` 未实现；`[~]` 部分实现或待正式验收；`[x]` 达到条目验收条件。`实现` 是候选方案，`验收` 是可观察结果。以下分组用于定位功能；迁移阶段与缺陷级别分别见 [ParityMatrix](ParityMatrix.csv) 和 [协作手册](../BuiltToBreak-Collaboration-Standards.md#8-缺陷分级与复现)。

复现 Meridian 守波案例时，参见 [录像与 Win64 对照包的功能差异](Results/2026-12-05-meridian-video-comparison.md)。报告按录像时间定位基地破坏、战间修缮、观战、战斗 HUD 和攻城天气缺口。

开发按 [HY-Sandbox 主线功能顺序](Feature-Chronology.md) 选项。进度以条目状态和链接的运行证据为准。R01-7 依赖 W01 的建筑实例与货舱，自选基地的菜单入口依赖 S01-2 的设计契约和 S01-3 的运行时部署。

## 前置依赖

- [x] **C01-1 爆炸字段与 `canExplode`**（20 种已收录部件的源字段已导出并回读；旧目录缺字段时禁用）
  - 实现：固定 Unity Prefab → `export-design-parts.mjs` → 目录 → `FDesignExplosionDefinition` → `FPartPhysics`。爆炸参数归目录，构型存档格式保持不变。
  - 验收：Finch 95 部件与 Cockpit `1000/100/10/0.375` 回读一致；两种主推进器 `500/200`、`4000/1600 N` 实配一致；无字段旧档可加载。

- [~] **C01-2 爆炸概率断边**（运行时已接入；候选规则与概率边界自动化通过，完整注入断边集对照待完成）
  - 实现：依赖 C01-1；沿现有 Connector 图断边并交给断裂流程，保留跨间隙等合法连接。
  - 验收：`BTB.Design.Topology` 对生产共用规则注入样本，验证概率 0 / 1、半径包含边界、半径外不取样、样本等于概率时保留，以及确定性样本选择后双向边移除/组件重分；生产路径仍使用 UE 随机源。Unity 与 UE 对同一批多部件注入样本后的完整断边集/保留根逐项对照及随机分布统计仍待完成，不要求两引擎原生随机数逐次相同；详见 [本轮验收](Results/2026-12-05-flight-combat.md)。

- [~] **C01-3 爆炸冲量**（运行时已接入；生产冲量、速度上限与 1 s 保护已自动化，Unity 手感对照待完成）
  - 实现：重组后重查 PhysicsScene 动态刚体，对复合体求最近盒点；`falloff=1-d/r`，`AddImpulseAtLocation((dir+Up*1.2).normalized*min(force*0.75*falloff,mass*5000 cm/s))`；同载具先开 `FDamageModel::ProtectFromExplosion(now+1s)`。
  - 验收：碎片线/角速度与 Unity 同量级；50 m/s 上限；1 s 内碰撞不二次扣耐久。`BTB.Sim.Fracture` 现已走生产驾驶舱爆炸，验证目标刚体非零冲量、5000 cm/s 上限、0.5 s 碰撞保护阻断和 1.1 s 恢复；碎片角速度与 Unity 数值对照仍待完成，详见 [本轮验收](Results/2026-12-05-flight-combat.md)。

- [~] **C01-4 地形球形破坏**（探索与攻城共用伤害核；攻城地基弹坑与修复已验证，载具爆炸攻城链和支撑待验）
  - 实现：`FWorldSession::DamageSphere(center,radius,energy)` 用 `TMap<FIntVector,double>` 累积已生成格的能量，按土/岩/金属 20/60/100 删格并返回受影响列；`ABTBWorldStage::DamageTerrainSphere` 重建列及邻接缝；结构支撑重算依赖 W01。
  - 验收：同半径/能量坑一致；无 per-cell actor；支撑刷新。`BTB.World.VoxelBlast` 验证材料/能量边界，`BTB.Editor.WorldEntry` 已从正式探索 Stage 触发驾驶舱爆炸并确认爆点内地形格移除；建筑支撑刷新依赖 W01，详见 [本轮验收](Results/2026-12-05-flight-combat.md)。

- [x] **R01-3 探索返航结算与写盘**（返航工坊与切攻城共用结算，正式菜单 PIE 验证备份、坏档重试和货物重读）
  - 实现：把 `FSalvageSession` 从 `ABTBSiegeStage` 抽成 `UActorComponent`；`SaveReturnCargo` 复用 `BTB::Salvage::SaveReturnCargo`，在探索 Exit/P/死亡/切攻城时调用；写 `.cargo.bak`，失败保留会话。
  - 验收：P 返航写盘并回读；坏档提示；重复写不翻倍。

- [x] **R01-6 M 进攻城的货物交接**（正式入口 PIE 验证同一构型继承探索入仓金币）
  - 实现：`ABTBWorldGameMode::EnterSiege` 在 `ReleaseExplorationWorld` 前调用 `Salvage->SaveReturnCargo(DesignPath, true)`；失败阻止切换并显示原因；攻城 `DefenderDesignFile` 使用该文件。
  - 验收：探索拾取→M→攻城货舱初值一致；失败不丢。

- [~] **S01-2 基地设计契约**（Unity Meridian 构型已往返，入口编辑已接，运行时与画面验证待做）
  - 基地工坊可选择核心，保存带地基的草稿。构型读写保存核心、地基和机库入口，部署校验检查唯一核心、非据点、地基和 1–6 座有效机库。入口可在尺寸面板用 DOOR 按钮切换前门／顶门，改动写盘并随撤销重做恢复；`BTB.Editor.HangarResize` 覆盖落盘与撤销重做。
  - 在 UE commandlet 中导入 Unity 原版 Meridian，保存再读后比对全部 612 个部件，以及核心、地基和四座机库入口。将核心 ID 改为不存在的值后拒绝校验。

- [~] **S01-3 运行时基地部署**（Meridian 正式入口已生成可破坏模块；自选构型和地基支撑待做）
  - 正式 Stage 从构型创建 608 个独立模块和四座机库。敌方射线受实体遮挡，模块失去耐久后隐藏并关闭碰撞。核心被毁进入失败。
  - 正式菜单 PIE 验证屋面阻挡向核心的射线，注入模块伤害后缺口跨两波保留。Standalone DX12 验证出库、战斗、返航和注入核心伤害后判负。机库壳破坏、基础支撑、换基地构型与录像节奏仍待验收。

- [~] **U01-1 正式 HUD 容器与图层**（已由 `UBTBHudWidget` 与 `ABTBSiegeHUD` 分担；未单列容器类）
  - 现状：探索/试炼用 `UBTBHudWidget`（UMG + `UBTBHudViewModel`），攻城用 `ABTBSiegeHUD`，两模式都已有状态、战报、名牌与工具抽屉区域；没有单独的 `UBTBProductionHudWidget`。
  - 待核对：探索、攻城、试炼三个入口的命名区域与输入互斥逐项截图；两套 HUD 的数据结构尚未合并。

- [~] **U01-8 逐台推进器运行数据**（三类读数已接入，DX12 已核验悬浮页）
  - `ABTBVehicle::GatherThrusterReadings` 输出名称、类别、当前与额定 N、供电效率、局部挂点。悬浮读模拟输出，主推与通用推进读取实际施力，停泊后的当前推力归零。
  - 待验收：选用有主推与通用推进的构型，检查各页与部分失电读数。

## 玩法闭环

- [~] **C01-6 爆炸批次、连锁与驾驶舱**（部分；UE 驾驶舱只有线框+音效）
  - 实现：`FExplosionBatch` 队列，流程拆为 Collect→CutFaces→Regroup→Terrain→Impulse→Protect；驾驶舱用 `1000/100/10/0.375` 入同一批；免伤期阻止即时连锁。
  - 验收：同帧多爆炸顺序/结果稳定；驾驶舱有真实断边/冲量。

- [~] **C01-7 建筑断边与坍塌**（攻城和探索均已验证地基移除后的坍塌）
  - 实现：`ABTBStructureActor` 复用 `BTB::Assembly::FShipBody`（boxes/mass）+ `FBlockGraph`/face mask + `FDamageModel`；爆炸 cut face 后 `FStructureSupport` 重算，失撑组转 `ABTBFragment`。
  - 验收：建筑断边/坍塌/残骸与 Unity 样本一致。

- [~] **C01-8 爆炸释放货物与残骸**（货舱掉落、10 s 寿命与 200 m 距离清理已实现；32 组上限待补）
  - 实现：`UBTBSalvageSession::BindCarrier` 订阅 `OnPartDestroyed` → `ReleaseCarrierHold`，被毁货舱按原内容生成掉落；建筑货舱走结构销毁路径（R01-7）。`BTB.Editor.CargoSpill` 验证 7 枚金币只掉一次、数量一致、释放后不再计数。`ABTBVehicle::FragmentLifeSeconds` 默认 10 s，`ABTBFragment::LifeSpanExpired` 先广播 `OnFragmentExpired` 再销毁，回收会话在同一 tick 转换残骸。
  - `ABTBFragment` 每 0.5 s 检查与玩家的距离：超过 `CullDistanceCm`（默认 20000）累计 `CullGraceSeconds`（默认 10 s）后销毁，回到近处立即清零；`BTB.Sim.FragmentCleanup` 覆盖近距重置、远距累计与到点回收。
  - 待验收：Unity 的 32 组清理上限未单列；双端残骸清理录像对照待做。

- [x] **T01-1 攻城波次天气与闸门**（正式 Meridian PIE 验证；[运行证据](Results/2026-12-05-siege-weather.md)）
  - 实现：`ABTBSiegeStage` 持 `FWeatherDirector`；`BeginWave` 调 `BeginWave(Now)`，`Tick` 以 `CoreActor` 为焦点，`Match.SetWaveObjectivePending(Weather.HasEvent())`；退出 `Clear`。
  - 验收：每波 15 s 预警/ACTIVE/结束；敌清空但天气未完不 Returning。

- [~] **T01-2 流星重力、命中与残留**（部分；已验证无重力、探索地形命中及约 5 s 残留，攻城实物命中形成跨波弹坑，双端表现待对照）
  - 实现：`ABTBMeteor` `SetEnableGravity(false)`；命中 `ApplyMeteorImpact`（Niagara 拖尾/爆闪/灯/音效/镜头震动）+ `FWorldSession::DamageSphere`（仅地形）；命中后 5 s 销毁；保留通用碰撞伤害，不另加范围扣血。
  - 验收：1.7 s/50 m/s 落点；无重力；撞击表现/残留 5 s。

- [~] **T01-3 龙卷路径、范围与力**（部分；已接入移动风场，双引擎刚体与画面对照待验）
  - 实现：`FTornadoPath` 起点焦点后方 72 m、方向随机、5 m/s；`ABTBTornado` 每帧移动；`OverlapMultiByChannel(ECC_PhysicsBody)` 取 45 m/70 m 内刚体；`AddForce(Tangent*1800 - Radial*2400 + Up*1100, NAME_None, true)`（cm/s²，对应 18/24/11 m/s²），按 `1-d/r`。
  - 验收：所有非 kinematic 刚体被卷动；位置/半径/力与源同量级。

- [x] **S01-1 菜单基地目录与选择**（四个源示例与工坊构型，正式菜单启动 Twin Foundry 已验）
  - 实现：`FBaseCatalog` 扫 `BaseDesigns` + `Config/BaseExamples`；`UBTBMainMenuWidget` 加基地下拉/来源标签；`FBaseDesignValidator`；启动参数传 `BaseDesignPath`。
  - 验收：菜单选 Meridian/另一基地；两个基地各自启动。

- [x] **S01-4 浮岛地形与刷怪环**（已实现；运行时按地基包围盒生成，见[攻城浮岛](Results/2026-12-06-siege-island.md)）
  - 实现：`ABTBSiegeIsland` 用 `FWorldSession` 体素列按 foundation/footprint 生成浮岛、空气边界与可修复台面；`FIslandBounds` 提供 12 m 离岸、14 m 高度的刷怪环夹取；`ABTBSiegeStage` 每 tick 回收越界攻方、守方与核心。
  - 验收：footprint 改变→岛尺寸/刷怪环改变；基地不下陷。`BTB.Siege.IslandSpawn` 与 `BTB.Editor.SiegeIslandBoundary` 通过；实际画面与换基地构型仍待验。

- [~] **S01-5 机库数量/净空**（规则支持 1–6；示例 1/1/2/4；6 库规则层已验，完整 6 库布局待做）
  - 实现：`FHangarRules` 从设计机库块生成 `Bays`；1–6 座；`HangarFitsBlueprint` 用 `FShipBody::BoundsCm`；净空/占用/扣费在 `DeployDefender`。
  - 验收：`BTB.Siege.Hangar` 验证 6 库通过默认上限、第 7 库拒绝，Meridian 4 库通过，重/轻机库净空按 Finch 实际包围盒判定。完整 6 库基地布局的泊位与可部署舰型仍待做。

- [~] **S01-6 敌编成与波次选择**（正式 HUD 可选编成，默认三舰型且最多 4 艘在场）
  - 实现：优先读取工坊 EnemyDesigns 里的有效舰型，空库使用固定源的 Finch、Pike、Manta。攻城 HUD 可切换随机或指定舰型。FWaveDirector 同时最多 4 艘，精英波按块数选最大舰型。
  - 验收：正式主菜单 PIE 验证 HUD 轮转三种舰型，选择 Manta 后两波均按实配生成。独立 DX12 通过首波实战。上限和精英行为由 WaveDirector 自动化覆盖，正式场景第 3/5 波及 Unity 实时对照待验。

- [~] **S01-7 经济、修缮与重试**（6000 起始币和战间基地修缮已接入）
  - 实现：`FSiegeEconomySettings` DataAsset（startingCoins 6000、repair 0.03/HP、replacement value）；`FSiegeMatch` 初值可配；`ABTBSiegeStage::RepairBase` 报价/扣费/重 fit；重试保留基地选择。
  - 验收：起始币/修理/替换值与源一致；基地可修；同基地重试。

- [~] **R01-1 探索残骸→掉落**（已接通巡逻舰残骸与信标，正式菜单 PIE 注入致命伤害已验）
  - 实现：`FSalvageSession` 监听部件销毁；`BTB::Salvage::ConvertWreckBlock`；`ABTBLootDrop::Initialize`；按阵营/概率。
  - 验收：探索击毁块掉落；8%/30%/2 枚；不重复。

- [~] **R01-2 探索货舱、吸附与采集机**（探索与 Meridian 共用组件，正式菜单 PIE 验证金币入仓和采集机送达）
  - 实现：`FSalvageSession` 从设计部件建 `FCargoHold`（类型/容量/供电节点）；`ABTBLootDrop` 自动吸附；`ABTBCollectionBot` 改为 `ISalvageHost` 接口（OwnerId/Location/Power/Return），探索/攻城共用。
  - 验收：货舱供电/预订/吸附/机器人送达；探索 HUD 计数。

- [~] **R01-4 返航入口、回工坊与现场恢复**（P/Esc 接入同一返航命令，PIE 验证打开原构型；独立键盘操作和相机现场待验）
  - 实现：`ABTBWorldGameMode::ReturnToWorkshop`：结算→写盘→打开 `L_BuildWorkshop` 并传 `DesignPath`；若现有入口只支持从主菜单进工坊，则先回 `L_FinchPreview` 再带启动参数自动打开；失败提示且不卸载。
  - 验收：P/Esc 回工坊；原稿/相机/货物恢复。

- [x] **R01-5 死亡、重生与清货**（正式菜单 PIE 验证死亡状态、HUD 重生动作、清货和恢复原模块）
  - 实现：`ABTBWorldGameMode::Tick` 检 `PlayerVehicle->IsCockpitDestroyed()`；死亡 UI；重生按钮→`RestartExploration`，`SaveReturnCargo(false)` 清货；保留模块。
  - 验收：驾驶舱毁→死亡→重生→cargo 空。

- [~] **R01-7 据点/建筑货仓回收**（据点货仓 23 币正式 PIE 验证入舱及返航保存）
  - 建筑货舱毁坏时所存货物进入探索掉落池。正式探索 PIE 确认 23 枚金币原样掉落，重访后货舱仍处于销毁状态且无第二次掉落。
  - 据点驻军、建筑掉落现场拾取及 Unity 运行时对照待验。探索实弹仍由 K01 承接。

- [x] **W01-1 探索建筑模板库**（正式菜单 PIE 已验证）
  - 本次探索从工坊建筑目录读取已保存模板，按模块实配计算占地。无效文件独立跳过并记录文件名和原因。

- [x] **W01-2 站点选择与地形平台**（已接入探索并自动化验证）
  - 按 Unity 的站点和模板哈希选择，默认概率 20%，避开出生圈。近处体素与远景共用平台高度，边缘在 6 m 内过渡。
  - 验收：同种子同列同模板/姿态/平台；不同种子不串位。

- [x] **W01-3 建筑实例流送**（正式探索 PIE 验证加载、卸载和重访）
  - 地形列就绪后分帧装配，完成前隐藏且关闭碰撞。站点以世界种子和列坐标标识，活动实例上限 64。

- [~] **W01-4 建筑快照恢复**（耐久回读已验证）
  - 重访后恢复同一站点、模块耐久和货舱销毁记录。锚定、物理速度和其他货物变更待接入。

- [~] **W01-5 结构渲染合并与预算**（探索建筑已合并绘制）
  - 每个活动建筑共用一个网格批次，逐模块保有独立碰撞与耐久。正式 PIE 验证货舱毁坏同步隐藏实例。64 栋上限与模块分帧装配已接入。
  - `BTB.Editor.StructureBudget` 采样：113 模块、同网格/材质时 1 个可见批次、113 个实例、构建 4.6–5.1 ms（编辑器两轮，含组件注册与批次创建）。
  - 20 舰交火台架加 8 栋 113 模块建筑：P95 11.16→11.49 ms（+0.33 ms，编辑器单轮），见[结构预算记录](Results/2026-12-07-structure-budget.md)。
  - 碎片同负载与打包帧时预算待验；地形失撑已在正式探索 PIE 验证。

- [x] **W01-6 据点 schema 与工坊编辑**（正式工坊 PIE 通过）
  - 实现：`FDesignDocument` 增 `FOutpostDefinition`（1–8 驻军、部署点、activation 20–200 m）；`BTBBuildWidget` 据点页编辑；`FOutpostValidator`；原子保存。
  - 验收：工坊建据点并存；坏数据拒绝。

- [~] **W01-7 驻军激活、休眠与击败**（正式探索 PIE 验证生命周期；DX12 实际交战与 16 台并发待验）
  - 实现：`FOutpostEncounterDirector`（或 `ABTBWorldStage` 子系统）：120/160 m 激活、180 m 休眠、16 台上限、每帧 1 台换 `ABTBVehicle`；击败仅驾驶舱；同轮不复活。
  - 验收：未激活静态/近距真 AI/远距休眠/击败/清剿。

- [~] **W01-8 据点 HUD、货仓与退出清理**（DX12 验证 HUD，PIE 验证入舱及交接；实体清理需专项检查）
  - 实现：`UOutpostHudView`（UMG）显示距离/剩余/总数/炮台/清剿；退出/切攻城 `FOutpostEncounterDirector::Clear`；`FPlayerStreamingGuard` 加入结构 footprint 就绪。
  - 验收：HUD 正确；退出无泄漏；未就绪不落建筑。

- [~] **U01-2 战报 Feed**（攻城宽屏已接入 5 条和 5 秒淡出）
  - 实现：`UCombatFeedWidget` + 5 个 `UCombatFeedItemWidget` 环形缓冲；`NativeTick` 按 `unscaledTime` 淡入/补位；F1/F2 打开时整体偏移。
  - 验收：5 行/5 s/62 px；工具打开让位。

- [~] **U01-3 中央击杀提示与计数**（攻城已接入）
  - 经 WaveDirector 确认的玩家击杀计入 KILLS，中央提示维持 2.8 s，有积压时加速至 1.15 s。队列 4 条，超量合并。
  - DX12 已验证一条玩家击杀提示；多人连续击杀的队列溢出及探索入口待验。

- [~] **U01-4 击杀事件接入**（正式攻城已显示击杀方、目标和待结奖励）
  - 实现：`ABTBVehicle`/`ABTBSiegeStage` 发 `FCombatKillEvent{Victim,Attacker,Reward,bPlayerCredit}`；玩家击杀/AttackerResolved 各一次；HUD 订阅。
  - 验收：名称/奖励/PENDING 正确；不重复。

- [~] **U01-5 敌舰名牌**（已接入；24 个上限、220 m 与遮挡避让待逐项核对）
  - 现状：正式攻城显示盟友与敌舰投影名牌、整舰/延迟损伤/驾驶舱三条耐久条，DX12 验证颜色、数值与击毁后移除。
  - 待验收：最多 24 个、220 m 距离、遮挡、互斥避让与核心条逐项核对。

- [~] **U01-6 威胁标记**（攻城已接入）
  - 没有可见名牌的敌舰显示屏内框或屏外箭头。上限 12，屏外邻近点按 64 px 合并，距离每 150 ms 刷新，后方和精英另作标记。
  - DX12 已确认屏内框、屏外箭头和击毁后消失。后方、精英和密集聚合画面待验。

- [~] **U01-7 F1 推进器面板**（探索和攻城共用）
  - F1 或右侧按钮开关，Esc 关闭。探索打开面板后可直接点击页签，读取玩家舰；攻城读取焦点舰。页签按 Hover、Main、Universal 排列，以 0.1 s 间隔刷新逐台读数，长列表分页。
  - DX12 PIE 验证正式探索入口的 F1 和点击切页；攻城实战确认 Finch / AI、Hover 列表和实时 N/PWR。Standalone 实际键鼠和空态待手动确认。

- [~] **U01-10 方块状态图标**（攻城已接入 F2 门控）
  - 短标签显示连接、耐久或供电异常，按部件投影，受其他物体遮挡并随时间脉冲。
  - 待验收：损伤、断连、失电的专题场景，以及独立碎片、图标美术与淡出。

- [x] **U01-14 货舱视图**（灰盒完成：液位条、电源灯与特殊部件标记）
  - 现状：每个绑定货舱一条按内容缩放的液位条、一盏供电灯，以及按特殊物品条目数生成的青色 ISM 标记；`BTB.Editor.CargoSpill` 覆盖视图数量、金币仓 7/100 读数、2 个特殊标记与金币仓 0 标记。
  - 边界：灯、液位与标记都是引擎基础形状；逐件美术模型与近景画面对照归 U01 美术升级。

- [~] **U01-17 掉落标签/信标**（Meridian 已接入并验证拥挤标签，探索与 Unity 动画对照待验）
  - Meridian 显示名称、数量、分类信标和生成闪光。标签避让，空间不足时保留信标。掉落短时散落，网格悬浮、自转，入仓逻辑沿用既有吸附和采集机。
  - UE 正式双波回收自动化、攻城 Standalone DX12 回收夹具和截图已验证。遮挡与生成瞬间尚未逐项采样。

## 表现、对照与产品待定

- [x] **C01-5 径向耐久伤害（已记录产品决定，不启用）**（源码仅编辑器调用；UE 维持单目标扣血）
  - 决定：见 [DecisionLog D-39](DecisionLog.md)。Unity 正式爆炸没有运行时径向扣血调用者，UE 不为爆炸添加邻近耐久伤害。
  - 后续：若产品要求启用，再实现 `ApplyRadialDamage(center, parts, radius, base, falloff)` 并单独验收半径、衰减与遮挡。

- [x] **T01-4 探索天气结束清理**（UE 已验收。[运行证据](Results/2026-12-05-weather-cleanup.md)）
  - 自然结束或退出探索时即时回收流星和龙卷。攻城天气沿 T01-1 接入。

- [x] **T01-5 探索预警与 ACTIVE 横幅**（UE 已验收；[运行证据](Results/2026-12-05-weather-banner.md)）
  - 实现：复用探索正式 HUD 和已有天气三态；独立显示 `METEOR SHOWER` / `TORNADO` 的倒计时或 `ACTIVE`，不覆盖操作反馈。
  - 验收：正式探索中两类事件均从倒计时切到 `ACTIVE`，结束或退出探索后清除；攻城接入随 T01-1。

- [~] **T01-6 种子与配置资产化**（部分/范围另议；UE 固定 14721 + `FRandomStream`）
  - 实现：`UWeatherSettingsDataAsset` 承载全部参数；种子从 `FWorldSession`/stage 传入；若需同序列，实现 `FUnityRandom`（System.Random 算法）适配层，否则记录差异。
  - 验收：参数可资产调整；同种子可复现或差异有记录。

- [~] **S01-8 基地工坊编辑与保存**（部分；基地页已有核心、机库尺寸与开口编辑，驻军与画面待做）
  - 实现：`BTBBuildWidget` 基地页接 `FBaseDesignValidator`、核心选择、机库块放置/净空预览、2 m 扩缩与 DOOR 开口切换；保存/重载与旧档兼容。
  - 验收：工坊改基地→保存→菜单选中→攻城部署闭环。

- [~] **R01-8 货物类型、币种与科技消费者**（部分/范围另议；Unity `CoinManager` 空壳）
  - 实现：保留“币在货舱、无钱包”的源语义；科技在据点编辑/建造中提供实际消费；明确特殊部件/科技/金币的边界。
  - 验收：三类货物往返不串；科技有可见用途。

- [~] **U01-9 推进器喷焰**（六种规格已接入，DX12 核验悬浮）
  - 每舰用一个实例批次，按实际推力每 0.05 s 更新喷焰，无推力时清除。可编辑资产与采样方法见 [推进器喷焰资产](Thruster-Jet-Asset.md)。
  - 待验收：主推、通用构型和停泊熄灭的画面。

- [x] **U01-11 状态图标资源**（五张原图已导入）
  - 可编辑 Data Asset 将五种异常映射到 Texture2D。F2 Canvas 使用 42 px 图标并提供缺图文字回退。参见 [部件诊断图标](Part-Status-Icons.md)。
  - DX12 采样确认正常战斗路径中的受损与失电图标。断连、低供电及破损留在舰体时的画面待验。

- [~] **U01-12 方块状态灯**（发电机与机器人容器已接入载具）
  - 发电机按可用输出点亮，采集容器以任务请求显示青色待机或绿色工作脉冲。维修容器已有待机灯，维修任务接入依赖 R02。材质与点光源强度缩放可编辑。
  - DX12 确认发电机输出开关与灯同步。采集容器工作和待机画面待验。

- [~] **U01-13 悬浮控制器状态灯**（载具已接入）
  - 按原版控制器绑定当前载具的条件切换，停用红 0.5，当前载具实际使用该控制器时绿 1.3，含 AI。镜片自发光和点光源共用该状态。
  - 状态切换的专门近景待验。

- [~] **U01-15 F1/F2 工具抽屉与阵营过滤**（攻城已接入）
  - F1/F2 互斥，Esc 关闭。抽屉打开时暂停攻城键鼠操控，宽屏让出右侧战报位置。F2 提供六个开关、阵营切换和全部关闭。DX12 已核验友舰供电覆盖与连接线。
  - 待验收：正式入口实键与暂停交互、全部异常状态、敌舰路线，以及探索和试炼入口。

- [~] **U01-16 攻城观察 HUD 摘要/失败/CLEAR**（观战、舰船摘要、CLEAR 与独立败北面板已接入；返航计时及盟友接管已接入）
  - 实现：扩展 `ABTBSiegeHUD` 或 UMG：核心/关注舰血量、控制状态、PENDING/HOSTILES/MOVEMENT、修基地报价、下一舰/TAB、失败面板、CLEAR 1.8 s。
  - 验收：同屏信息/按钮/失败重试与源一致。

## 待逐代码展开的组

这些组尚未逐代码核对，先列核对入口和初稿技术方向；下一轮展开时按 P0/P1/P2 同样的 `实现/验收` 格式细化为可验收任务，不直接按组名估算。

- [~] **M01 主菜单/暂停/设置**：主菜单、模式/构型切换、返回上下文、暂停/重开、设置滑条与持久化已接入；菜单布局与美术画面待对照。
  - 现状：`UBTBMainMenuWidget`/`BTBMenuDesignPreview` 覆盖构型、画质预设与各模式入口；`UBTBPauseWidget` + `ABTBWorldPlayerController` 提供 Esc 暂停、Resume、Restart、Main Menu 与 VOLUME/LOOK 滑条；`UBTBGameSettings` 持久化主音量与鼠标灵敏度（音量走 `BTBAudio` Master 总线），灵敏度已乘到探索相机、攻城自由镜头与试炼相机；`BTB.Editor.PauseMenu` 覆盖暂停/恢复、探索重开与设置往返。见[暂停与设置记录](Results/2026-12-07-menu-pause-settings.md)。
  - 待做：菜单/暂停面板布局与美术对照；设置滑条与总线细项；工坊相机未接同一灵敏度乘数。
- [x] **M02 BattleAttract 待机展示**（按 D-40 决定不重建；主菜单保留构型预览）
  - 决定：Unity 的 Attract 是纯展示背景（内置基地/四舰、65 s 循环、不读玩家蓝图、不写存档）；UE 重建需要独立关卡与美术，且不携带玩法规则。记录见 [DecisionLog D-40](DecisionLog.md)。
  - 差异：主菜单没有循环战斗演出，保留所选构型的实时预览；若产品重启，按 D-40 的独立 GameMode/关卡方案实现。
- [~] **B01 工坊编辑/热栏/统计**：短长按右键、轴拖、复制和动作计数已接入。Shift 连续复制已接生产拖拽，实际鼠标操作待验。
  - 从 Move 模式选中方块，按住 Shift 拖动移动轴。副本按当前朝向的部件宽度连续铺放，遇到占用停止。每块立即写盘，可分别撤销。
- [~] **B02 构型库/旧档**：四类目录、轮廓预览、旧档导入与自动保存已接入；完整旧档逐项验收与库的画面对照待做。
  - 现状：`FBuildLibrary` 四类目录 + `FDesignStore` 校验，菜单/工坊选档轮廓、重名保留与坏档隔离已有正式入口；旧档夹具自动保存并保留部件 ID、cargo、foundation/outpost。
- [~] **B03 建筑编辑/地基/材质**：支撑组、地基板、结构材质与自动占地已接入；运行时放置与地形刷新的 Unity 对照待做。
  - 现状：`FStructureSupport` 覆盖单点拆除与失撑碎片，工坊结构目标显示地基板，`416d7853` 四种结构材质进入工坊/存取/部署/探索建筑。
- [~] **B06 部件目录**：基线 25 种方块已进目录，另有 2 种装甲与 11 种结构件；9 种大装甲 Prefab 与部分武器/货舱字段边界待补。
  - 现状：`Config/DesignParts.json` 37 条，含 2x1x1、2x2x1、Door、RepairBotContianer、三类推进器与全部基线方块；`PartCatalogAuthoring.md` 记录字段边界。
- [~] **F01 玩家/镜头/悬浮**：升降锁高、镜头和试炼死亡/观察已接入。正式探索已补 Alt 光标切换与镜头朝向锁定，专项 PIE 验证左右 Alt 交接及恢复捕获。实际键鼠与 Unity 数值仍待对照。固定 Unity 基线的正式探索每帧覆盖 Tab 镜头循环，未发现可持续的上下船入口。见 [探索操作与验收](Exploration.md)。
  - 初稿实现：`BTB::Input::FInputFrame` + `ABTBVehicle` 控制；`CameraBoom` 轨道；死亡/观察用 `FGameModeFlow` + HUD 事件。
- [~] **F02 推进器飞行（`ffd6dc00`）**：主/通用/悬浮推力已接入。玩家切换方向时通用推进器保持供电请求并沿输入施力，喷口和喷焰每帧平滑跟随；主推按固定方向投影。小型悬浮推进器已进入 B06 目录。正式探索 PIE 已验证 W/D/S/A 切向，巡航闭环和实机手感待验。见 [推进器迁移与验收](Results/2026-12-06-thrusters.md)。
- [~] **P01 供电**：需求切换和失电处理。无线供电网络及其调试视图已弃用。状态图标与灯由 U01-10..13 承接。
  - 核对负载启停和失电恢复，沿用现有供电状态驱动图标与灯。
- [~] **C02 敌舰行为**：构型/生成、局部规划、接近预测、清障/脱困与水平会车。
  - 初稿实现：`FFleetPilot` + `FNavigationQuery`；敌舰构型从 `EnemyDesigns` 生成；局部规划/接近预测/清障复用现有 C02 核心。`03ac9ecc` 的会车快照循环与 ORCA Agent 层已接入共用飞控，默认开启，见[会车避让](Results/2026-12-06-fleet-avoidance.md)。
  - 待验收：`BTB.Editor.FleetAvoidancePass` 已覆盖物理双舰穿越（最小中心距 1,986 cm、29 配对/338 修正）；Unity 固定基线 head-on/stacked/wall 三航线已在本机复跑（27.70 m/右舷 14.17 m、错层 0 配对、墙顶 30.22 m），与 UE 的规则与静态避障分工一致；正式攻城入口 `WorldEntry` 观察到 30 次求解调用（即时击杀攻方，无自然配对）；20 舰交火帧时已采样（RVO 开/关 P95 11.16/10.94 ms）。自然波次遭遇与录像逐帧对照待验。
- [~] **K01 武器/弹体/反馈**：试炼和攻城按可见碰撞点扣耐久。探索实弹、炮型差异和源选敌对照待完成。战报/名牌/威胁由 U01-2..6 承接。
  - 初稿实现：`FTurretTargetSelector` + 弹体 Actor/池；命中类型走 `FDamageModel`；锁定/击毁事件发 `FCombatKillEvent` 给 U01。
- [~] **S02 机库/基地工坊/战间装配**：空机库可独立选择适配舰型，打开场景预览后确认部署。停泊的备用舰可预览并折价换购。运行时改建与主回收舰换装待做。
  - 初稿实现：`FHangarRules` 运行时尺寸/费用；`ABTBSiegeHangar` 门/净空/泊位；编成/换装走 `FSiegeFleet` + 基地工坊。
- [~] **R02 采集/维修机**：采集机、舰载维修机与 Meridian 维修仓已接入；移动母舰停靠与复杂避障的 Unity 对照待做。
  - 现状：`FCollectionMission`/`FBotNavigation` 与 `ISalvageHost` 覆盖采集、返航、停靠；`BTB.Editor.RepairSortie` 与 `BTB.Editor.MeridianRepairSortie` 验证维修与撤销功率请求。
- [~] **W02 体素地形/灾害**：攻城有限体素岛、邻列碰撞与战间地基修复已在正式入口验证；探索完整体素、退出重置与自然伤害对照待做。
  - 现状：`FVoxelWorldData`/`FWorldSession` 支撑探索编辑与攻城岛，`BTB.World.VoxelBlast` 与正式 PIE 覆盖材料阈值和列重建。
  - 初稿实现：`FVoxelWorldData` 完整体素/邻列网格；`FWorldSession` 退出重建；灾害破坏走 `DamageSphere` + 支撑刷新。
- [~] **X01 模式切换**：探索/攻城/死亡/取消返回与工坊现场恢复已有正式入口；Unity 运行时对照待做。
  - 现状：`FGameModeFlow` 状态机、两模式独立流送关卡与返回菜单在正式菜单 PIE 与 DX12 构建中验证；探索返回走 R01-4，保存失败保留会话。
- [~] **V01 内容/工具**：`AssetManifest.csv`、构型导出/校验与固定基线样本已存在；全量旧档、示例舰/基地/敌舰与跨引擎工具的逐件清点待补齐。
  - 现状：`Tools/Migration` 提供构型导出、校验与基准复跑；`AssetManifest.csv` 只登记 Finch 的 15 个部件引用，示例舰/基地/敌舰与旧档没有统一清单。

## 性能研究 PERF-01：断裂连通性

用正式负载或 `BTB.FractureBurst` 的采样确认图构建或重组越过预算后再排期。连接器是连通性依据，优化须逐边对照。下列是待验证方案，不是 C01-2 的前置工作。

UE 当前 `FBlockGraph::Build` 用 Connector 探针建静态邻接：每个源部件扫描全部目标包围盒，再逐 Connector 找最近匹配，最坏 O(P²)；`FFracturePlan` 已有 `SurvivingBoundaryIsConnected` 边界快速路径，只有边界不连通时才 `FindAliveComponents` 做全图 BFS。因此优化不能只把 BFS 换成面 BFS，重点是**图构建**和**断边后的局部连通**。

### 方案 A：连接器宽相与面邻接压缩

1. 每个 `FPartBox` 有 6 个局部面；用世界空间面法线 + 平面偏移 + 面内 2D 基把面量化成 `FFaceKey`。旋转件用局部轴变换，非轴对齐面按法线聚类后量化，避免浮点误差。
2. 用 `TMap<FFaceKey, TArray<int32>>` 做面桶：同一 key 的部件互为面邻接，按 `(PartIndex, FaceIndex)` 生成 6 bit/部件的 `FaceMask` 和 CSR。
3. Connector 可跨 25 cm 间隙，贴面却没有 Connector 的两件也可以不连通。宽相按真实连接容差建立候选超集，再用原 Connector 判据精筛；单靠贴面桶会漏边。6 bit 只能表示每个面是否连接，不能标明多邻居；只有能无损恢复每条边及其独立断开状态的构型才考虑压缩，其余沿用 CSR。
4. 断边须同步对端，保留同一面上未断开的边。验证应覆盖一面接多个小部件、旋转以及跨间隙连接。

### 方案 B：局部多源 BFS + DSU（配合 A）

1. 断裂只从被毁部件的图邻居出发（启用 face mask 时即面邻居）做多源 BFS；遇到驾驶舱组立即标记保留。
2. 若 BFS 触达存活边界且所有边界组已相遇，直接保留全体，不跑全图。
3. 否则只对受影响区域做 DSU/连通分量，缓存 `ComponentId + TopologyVersion`；拓扑未变时复用。
4. 不建议为删除做通用的动态连通性结构：3,800 部件规模下，局部 BFS + 版本缓存已足够，复杂度可控且容易和现有 `FFracturePlan` 对齐。

### 兼容与验收

- 以 Connector 图为权威，面 mask 只做加速；先在 Finch 95 部件和 40 舰 L1 样本上逐边比对。
- 验收：同输入下组件划分、保留根、碎片件数、位姿/速度一致；在相同构建、硬件和夹具下记录改动前后的 95 / 3,800 部件建图及 `BTB.FractureBurst` 重组耗时；开工前按实测瓶颈设定目标，且另一路径不得超出现有预算；旋转/多格/跨 25 cm 间隙连接不误连、不漏连。
- 若产品接受“面贴即连通”的简化，可跳过 Connector 校验直接使用面图；这会改变少数无 Connector 贴面件的断裂行为，必须作为显式产品决定记录。

## 证据与现状（逐代码核对明细）

核对方法（以下未注明后续证据的条目为盘点快照）：Unity 取固定基线 `a07efb538dd96963cad2bf084ca840326cdeeade` 的正式场景、Prefab 序列化、`Assets/Scripts/Features`、`Assets/Resources` 与编辑器验证代码；UE 取当前工作区 `2148d68` 的正式菜单、`L_FinchPreview`/`L_Exploration`/`L_MeridianSiege` 入口、`Source/BuiltToBreak` 与 `Source/BTBRuntime`。未启动 Unity Play Mode，也未运行 UE PIE；涉及实际碰撞、手感、随机序列和资产层表现的结论列在各节“待运行确认”。烟测、编辑器基准和测试夹具不算正式入口。

### C01 爆炸：范围伤害、连接断开、冲量

Unity 正式触发不是独立爆炸武器，而是 `Block.canExplode` 的部件耐久归零（`Assets/Scripts/Features/Combat/DestroyManager.cs:110-180`；数据在 `Assets/Scripts/Features/Simulation/Block.cs:30-36`）。Prefab 实配（力/伤害/半径/断边概率）：Cockpit `1000/100/10/0.375`，CargoHold `800/80/8/0.375`，大型推进器与发电机 `800/80/8`，通用推进器/炮塔 `500/50/5`，装甲 `500/100/5` 但 `canExplode=false`。顺序是：冻结耐久、快照归属、释放货舱、播放爆裂、按概率断边、刷新分组、断开源块、结算地形伤害，最后在所有分组稳定后施加冲量。

- **断边**：候选为源单位全部块，加上半径内其它**建筑单位**的块；每块独立 `0.375` 概率，`DisConnectAllConnectors(false)` 清双侧引用并把碰撞体移出连接层，不扣耐久（`ExplosionPropagation.cs:26-84`）。它断的是半径内所有被抽中的块，不是只断爆心。
- **冲量**：OverlapSphere 收集非 kinematic 刚体，取最近碰撞点，`falloff = 1 - d/r`，方向为径向加 `up * 1.2`，大小 `min(force * falloff * scale, mass * maxΔv)`，`AddForceAtPosition` 偏心施加并带角冲量（`ExplosionPropagation.cs:86-180`）。生产 `Build.unity` 覆盖为 `scale 0.75`、最大速度变化 `50 m/s`、碰撞免伤 `1 s`（`Assets/Scenes/Build.unity:33893-33896`）；代码默认是 `0.15/3/3`。
- **地形**：`ApplyExplosion` 对同物理场景的体素世界调用 `DamageSphere`，逐格累计 `energy * max(0.15, 1-d/r)`，土/岩/金属硬度 `20/60/100`，无刚体碎片，并通知结构支撑重算（`ExplosionDamageSession.cs:33-54`；`ProceduralVoxelWorld.cs:498-577`）。
- **可达性**：径向耐久 `ApplyTargets` 的唯一正式调用是 `BlueprintStructureRegistry.DamageSphere`，而该函数在运行时没有调用者（仅 `Assets/Editor` 的建筑基准/验证调用）。因此 Unity 正式爆炸**不直接扣邻近部件或建筑的耐久**，可见范围效果是断边、冲量和地形坑；这条不能按“UE 少做了范围扣血”直接实现。

| 子项 | 状态 | Unity 证据 | UE 现状与缺口 | 完成判据 |
|---|---|---|---|---|
| C01-1 爆炸四字段与 `canExplode` | 目录与装配回读完成 | `Block.cs:30-36`；Cockpit/CargoHold/推进器/炮塔/发电机 Prefab 实配 | `Config/DesignParts.json` 已导出爆炸记录，`FShipBody::Build` 将其复制给部件，断边和冲量见 C01-2/3 | 目录可导出/回读 `canExplode`、`explosionForce`、`explosionDamage`、`explosionRadius`、`explosionDisconnectProbability`；Finch 95 部件与 Cockpit 样本逐值一致 |
| C01-2 半径概率断边 | 已接入 | `ExplosionPropagation.cs:26-84` | 毁坏源按源部件原点和目录半径独立采样当前刚体内活部件，再于重组前双向清边 | 确定性拓扑覆盖断边双向性、稳定索引和旧图不变；随机分布实测待补 |
| C01-3 冲量与碰撞免伤 | 已接入 | `ExplosionPropagation.cs:86-180`；`Build.unity:33893-33896` | 当前重组后的动态部件和碎片按最近点、线性衰减、0.75 缩放、50m/s 限值偏心施力；同载具开启 1 s 碰撞免伤 | 编译与自动化通过；仍需 DX12 速度和旋转实测 |
| C01-4 地形球形破坏 | 已接入 | `ExplosionDamageSession.cs:45-52`；`ProceduralVoxelWorld.cs:498-577` | 探索世界会对已生成体素按球形能量累计，土/岩/金属硬度 20/60/100，编辑后重建触及列及接缝；无新结构支撑系统 | `BTB.World.VoxelBlast` 覆盖范围边界、材料阈值、累积能量和列边界；支撑重算依赖 W01 |
| C01-5 径向耐久伤害 | 按决定关闭 | `ExplosionDamageSession.cs:13-31`；唯一调用 `BlueprintStructureRegistry.cs:353-374`，现有脚本/场景/Prefab 中未找到运行时调用者 | UE 只有单体 `FDamageModel::ApplyDamage`（`DamageModel.h:88`）；D-39 记录不启用邻近扣血 | 决定已记录；若未来启用，半径/衰减与遮挡单独测试 |
| C01-6 批次、连锁与驾驶舱爆炸 | 部分 | `DestroyManager.cs:110-180`；`ExplosionDamageSession.cs:78-132` | `BTBVehicle.cpp:415-453` 的驾驶舱“爆炸”只有 16 条线框和音效，不扣耐久、不断边、不施加冲量；无爆炸批次/连锁 | 驾驶舱按 1000/100/10/0.375 走同一爆炸链；同批次先断边后冲量，免伤期阻止即时连锁 |
| C01-7 建筑断边与坍塌 | 部分 | `ExplosionPropagation.cs:53-81`、`BlueprintStructureRegistry.cs:324-374` | 攻城模块毁坏或地形变化后重算存活连接组，失去全部地锚的组移交 Chaos。正式 PIE 验证地基移除后两块共用一个物理碎片 | 正式探索 PIE 验证挖除体素地基后模块转为模拟刚体。爆炸概率断边、机库壳、动态碎片跨流送恢复和整场坍塌对照待做 |
| C01-8 爆炸释放货物与残骸 | 部分 | `DestroyManager.cs:134-137`；`CargoHold.cs:253-277` | `BindCarrier` 订阅 `OnPartDestroyed` 释放货舱，`BTB.Editor.CargoSpill` 验证 7 枚金币只掉一次；`FragmentLifeSeconds` 已对齐 10 s，`ABTBFragment` 200 m/10 s 距离回收由 `BTB.Sim.FragmentCleanup` 覆盖 | 货舱掉落、寿命与 200 m 清理已验收；32 组上限与录像对照待做 |

待运行确认：正式 Build 场景的 `DestroyManager` 实例是否就是探索/攻城附加场景使用的那一个（两场景都没有自己的实例）；实际冲量手感；随机断边分布；建筑径向扣血是否确属不可达；爆炸冲量造成的后续碰撞是否在免伤期后形成二次破坏。

### T01 天气：攻城接入、流星、龙卷与表现

Unity 的 `WeatherEventDirector` 同时存在于 `Exploration` 与 `SiegeGameplay` 场景，但两场景各自持有导演，跨模式不继承时钟。探索进入时 `StartExploration` 立即排第一波，之后每 90 s 一波；每波 40% 概率，触发后 50/50 选流星或龙卷；预警 15 s；流星持续 40 s，龙卷 60 s。攻城在每波 `BeginWave` 时调用 `weather.BeginWave`，每帧以基地核心为焦点 `Tick`，天气未结束时 `SiegeMatch` 不能完成本波（`SiegeGameplayStage.cs:276-288,381-392`；`SiegeMatch.cs:162-169`）。

- **流星**：每 0.30 s 一颗，落点在以焦点为圆心、半径 42 m 的圆盘内；从目标上方 85 m、水平 36 m/s、1.7 s 到达；尺寸 1.6–3.8，质量 `65 × 尺寸`（104–247 kg），角速度 2 rad/s，寿命 7 s；作者化时关闭重力（`WeatherEventDirector.cs:118-147`；`Assets/Art/Weather/Weather Events.prefab:209-219`；`WeatherEventAuthoring.cs:76-80`）。命中播放撞击 VFX、镜头震动、停止拖尾并关灯，5 s 后销毁；伤害只走通用碰撞，没有专用范围伤害、爆炸链或音效（`Meteor.cs:26-68`）。
- **龙卷**：半径 45 m、高 70 m、以 5 m/s 沿随机方向移动，起点在焦点后方 72 m；每个物理步对所有非 kinematic 刚体施加切向 18、向内 24、向上 11 m/s² 的加速度，按 `1-d/r` 衰减；不造成伤害（`WeatherTornado.cs:10-24,31-91`）。
- **结论**：Unity 天气本身不直接扣血，流星伤害来自通用碰撞，龙卷只施力。UE 不应为天气另造“范围伤害”；缺口是攻城接入、物理参数/目标、可见表现、清理和预警状态。

| 子项 | 状态 | Unity 证据 | UE 现状与缺口 | 完成判据 |
|---|---|---|---|---|
| T01-1 攻城波次天气与闸门 | 缺实现 | `SiegeGameplayStage.cs:276-288,381-392`；`SiegeMatch.cs:162-169` | `BTBSiegeStage.cpp` 与 `BTBSiegeGameMode.cpp` 无天气引用；`SetWaveObjectivePending` 只有核心/测试调用，正式波次从不置位 | 每波 15 s 预警、事件开始/ACTIVE/结束；天气未结束时敌舰清空也停在 Battle，结束后才 Returning |
| T01-2 流星重力、命中与残留 | 部分 | `WeatherEventDirector.cs:118-147`；`Meteor.cs:26-68`；`WeatherEventAuthoring.cs:76-80` | `ABTBMeteor` 无重力，首次命中关闭灯光并保留物理，探索列在命中后移除地形；DX12 验证见 [流星命中](Results/2026-12-05-meteor-impact.md)。拖尾、撞击 VFX、音效及镜头震动待补 | 1.7 s 跨越、50 m/s 下落、无重力；命中表现和 5 s 物理残留与源一致 |
| T01-3 龙卷路径、范围与力 | 部分 | `WeatherTornado.cs:10-24,31-91` | `BTBTornado.h:24-32` 半径 40 m；`BTBTornado.cpp:39-73` 静止在焦点上方、只作用于玩家 Hull、无向内拉力/高度判定；`AddForce(..., true)` 把 650000/260000 cm/s² 当加速度，约 6500/2600 m/s²，对比源 18/24/11，疑似量级错误 | 45 m/70 m 内所有非 kinematic 刚体；起点焦点后方 72 m、5 m/s 扫过；切向/向内/向上加速度与源同量级 |
| T01-4 探索天气结束清理 | UE 已验收 | `WeatherEventDirector.cs:174-198` | `ProcessWeatherFrame` 和 `ReleaseExplorationWorld` 共用 `ReleaseWeatherActors`。攻城由 T01-1 接入 | [结束当帧与切攻城清理证据](Results/2026-12-05-weather-cleanup.md) |
| T01-5 探索预警与 ACTIVE 横幅 | UE 已验收 | `WeatherEventDirector.cs:154-181`；探索场景引用 `Weather Events.prefab` | `ProcessWeatherFrame` 根据已有三态更新横幅；正式 Canvas HUD 将天气与操作反馈分行。攻城由 T01-1 接入 | [DX12 运行与正式入口证据](Results/2026-12-05-weather-banner.md) |
| T01-6 种子与配置资产化 | 部分 / 范围另议 | 探索用 `SessionSeed` 与 `System.Random`；Prefab 可调 | 当前 Stage 默认 `Seed=14721`（可在关卡覆盖），用 `FRandomStream`；参数在 `WeatherDirector.h:16-32` 编译期常量，仅冒烟覆写 | 记录“同种子不同序列”的差异或对齐随机流；正式参数可从资产/配置调整 |

待运行确认：探索/攻城附加场景是否借常驻 `VisualEffectsManager` 播放流星撞击；流星在实际地形/舰体高度是否命中；龙卷是否把玩家卷进建筑；UE 全局重力缩放与悬浮补偿能否抵消当前切向加速度；Unity 同种子完整事件序列需运行验证。

### S01 自选基地：目录、设计契约与运行时部署

Unity 的“自选基地”选的是玩家要防守的基地设计，不是敌方基地。菜单标题为 `SIEGE / SELECT BASE`，来源是 4 个示例（Starter Bastion、Skyline Logistics、Twin Foundry、Meridian Airworks）加 `persistentDataPath/BaseBlueprints` 玩家存档（`MainMenuController.cs:109-121,201`；`MenuBlueprintLibrary.cs:49-71`；`Assets/Siege/Construction/Settings.asset:16-23`）。示例机库数为 1/1/2/4，Meridian 为 4 座；选择影响基地模块、唯一核心 `siegeCoreId`、机库/泊位、浮岛地形与刷怪环、修缮报价（`SiegeConstructionSettings.cs:47-79`；`SiegeGameplayStage.cs:161-187,207-249`；`SiegeBase.cs:88-121,123-175`）。起始币固定 6000、部署 5/块、修缮 0.03/血；波次与敌编成不随基地变化，攻方来自 `EnemyBlueprints` 或 `Combat.Ships`，最多 4 艘在场（`Assets/Siege/Construction/Combat.asset:29-34,40`；`SiegeGameplayStage.cs:140-159`）。

UE 目前只有固定 Meridian：菜单只扫描玩家舰船设计，按钮写死 `ENTER MERIDIAN SIEGE`（`BTBMainMenuWidget.cpp:88-95,343-345`）；两条入口都硬编码 `L_MeridianSiege`（`BTBWorldGameMode.cpp:156-159,611-613`）；关卡烘焙 4 座机库、一个 `SiegeCore` tag、核心固定 50000 血（`BTBBakeMeridianCommandlet.cpp:187`；`BTBSiegeStage.cpp:95-133,151-211`）；HUD 标题写死 `MERIDIAN AIRWORKS`（`BTBSiegeHUD.cpp:131`）。基地设计目录 `BaseDesigns` 已在工坊可存，但部件目录没有 Hangar 条目、没有核心指定 UI、攻城也不读该文件（`BuildTypes.h:70-73`；`Config/DesignParts.json`）。

| 子项 | 状态 | Unity 证据 | UE 现状与缺口 | 完成判据 |
|---|---|---|---|---|
| S01-1 菜单基地目录与选择 | 已验 | `MainMenuController.cs:109-121,201,316-318`；`MenuBlueprintLibrary.cs:49-71` | 四个源示例和通过校验的 `BaseDesigns` 成为独立的攻城基地选项。正式菜单 PIE 验证选择 Twin Foundry，生成 73 模块及两个机库，战败后重试仍部署同一构型 | 见录像对照补记 |
| S01-2 基地设计契约 | 部分 | `SiegeConstructionSettings.cs:47-79`；`SiegeBase.cs:88-112` | 工坊可选核心，Meridian 原始样本通过基地校验和 JSON 往返。基地工坊已有 2 m 扩缩与 DOOR 前门／顶门切换，落盘与撤销重做通过 `BTB.Editor.HangarResize` | 基地 JSON 能表达唯一核心、1–6 座机库、地基；坏档给出原因且不启动。换基地构型进入攻城的运行时对照待做 |
| S01-3 运行时基地部署与核心 | 部分 | `SiegeGameplayStage.cs:161-179,207-235`；`SiegeBase.cs:88-121` | Meridian 按构型部署独立模块和机库，核心耐久来自模块，屋面受损跨波保留 | 验证自选基地布局、地基支撑及机库破坏 |
| S01-4 浮岛地形与刷怪环 | 已实现 | `SiegeGameplayStage.cs:179`；`SiegeIsland.cs` 按地基包围盒生成 | 运行时体素浮岛、刷怪环夹取、攻方／守方／核心越界回收；规则与正式入口自动化通过 | 实际画面、换基地 footprint 与长时间战斗表现待验 |
| S01-5 机库数量/净空 | 部分 | 示例 1/1/2/4 座，上限 6；`HangarRules.cs:8-17` | 规则 1–6 座；`BTB.Siege.Hangar` 验证 6 库通过默认上限、第 7 库拒绝，B04 已有净空/占用校验 | 1/2/4/6 座基地的泊位、可部署舰型与拒绝原因正确；完整 6 库布局待做 |
| S01-6 敌编成与波次选择 | 部分 | `SiegeGameplayStage.cs:140-159,412-418`；`Combat.asset` | HUD 可切换随机及有效编成，默认 Finch、Pike、Manta。UE 上限 4，精英选块数最多 | PIE 验证 HUD 选择和 Manta 连续两波。规则自动化验证并发限制与精英选重，正式场景第 3/5 波待验 |
| S01-7 经济、修缮与重试 | 部分 | `Combat.asset:30-34,40`；`SiegeBase.cs:123-175` | 起始 6000，战间按损失耐久和缺件报价。正式 HUD PIE 验证两波后扣 36 币并恢复屋面，不重复扣费 | 实测占位拒绝与两端报价，验证自选基地重试 |
| S01-8 基地工坊编辑与保存 | 部分 | `SiegeBaseWorkshop.cs`；`BuildingOutpostEditor.cs` | 工坊 BASE 页可建/存，但无机库/核心/驻军编辑，攻城不消费 | 工坊改基地后保存、菜单选中、攻城部署三步闭环 |

待运行确认：4 个示例的实际部署（本机只读 JSON 计数）；`baseSpawn` 位姿；Unity 失败面板与下拉控件序列化；UE `BaseDesigns` 能否在无 UI 情况下保存核心 ID 需运行验证。

### R01 探索回收、返航与结算

Unity 的回收核心在 `Destruction → CargoHold.ReleaseContents → LootDrop.Spawn`：任何耐久归零的块都会释放货物，建筑/据点货舱只要 `Owner.Building != null` 就无条件掉落；敌方残骸才按 8% 特殊部件、30% 金币（每块 2 枚）抽取（`DestroyManager.cs:134-137`；`CargoHold.cs:253-277`；`WreckSalvage.cs`；`Assets/Resources/Salvage/Settings.asset`）。金币/科技在 100 m 内以 12 m/s 自动吸附，特殊部件由采集机 `Claim → Carry → Deliver` 送入货舱；货舱需通电才能存储，但预订先于供电（`LootDrop.cs:21-23,295-324`；`CargoHold.cs:89-106,279-291`）。

返航只在按 P 或点击退出按钮时触发：`MainUIPanels.PlayEnd` 先 `CargoPersistence.SaveReturnCargo` 把存活货舱按部件 ID 覆盖写入当前设计文件，原子替换并保留 `.cargo.bak`；失败时显示原因并保留会话（`MainUIPanels.cs:287-313`；`CargoPersistence.cs:39-47`）。随后 `CaptureReturnCargo` 把结果同步到工坊原稿，`CompletePlayEnd` 卸载探索并回到建造态（`PlayDraft.cs:55-92`；`GameModeController.cs:360-402`）。死亡走 `PlayerDeath → respawn → PlayEnd(false)`，写回空货物（`DestroyManager.cs:203-206`；`MainUIPanels.cs:323-349`；`WorldReturnPlayerChecks.cs:127-134`）。`CoinManager` 是空壳，所有币都是货舱里的 `CargoItem`，科技消费者只有据点编辑调色板。

UE 只有攻城路径实现了回收：`ABTBSiegeStage::InitializeSalvage` 建货舱/采集机，`ConvertWreckBlock` 产掉落，`SaveReturnCargoNow` 写盘（`BTBSiegeStage.cpp:448-559,1037-1083`）。探索 `ABTBWorldStage` 没有任何 `Cargo`/`Loot`/`Wreck` 引用；Esc 直接 `ReturnToMenu` → `OpenLevel(L_FinchPreview)`，既不移交货物也不回工坊（`BTBWorldGameMode.cpp:561-579`）；`ReleaseExplorationWorld` 直接销毁载具（`:263-296`）；M 进 `EnterSiege` 也不调用 `SettleSiegeCargo`（`:501-525`）；探索没有死亡分支。

| 子项 | 状态 | Unity 证据 | UE 现状与缺口 | 完成判据 |
|---|---|---|---|---|
| R01-1 探索残骸→掉落 | 部分 | `DestroyManager.cs:134-137`；`WreckSalvage.cs`；`Settings.asset` | 探索 `UBTBSalvageSession` 订阅巡逻舰分裂和残骸到期，复用 8%/30% 转换规则和掉落信标。正式菜单 PIE 注入致命伤害验证真实残骸生成正确面额；玩家武器入口和双端残骸清理时机待对照 | 探索实战击毁块产生掉落，8%/30%/2 枚与源一致；掉落不重复 |
| R01-2 探索货舱、吸附与采集机 | 部分 | `CargoHold.cs:89-154,279-291`；`LootDrop.cs:21-23,295-324` | 共用货舱、回收和采集机组件，探索 HUD 显示数量。正式菜单 PIE 验证金币与特殊部件入仓，100 m 边界、科技和无电失败路径待单独验证 | 载具货舱按类型/容量/供电工作；金币科技 100 m 吸附；特殊部件由采集机送达 |
| R01-3 探索返航结算与写盘 | 部分 | `MainUIPanels.cs:294-300`；`CargoPersistence.cs:39-47` | 探索退出和切攻城共用 `SettleExplorationCargo`。正式入口 PIE 验证坏档阻止切换，恢复原文件后重试成功并生成备份。P 独立入口待验 | 探索 Exit 走 `SaveReturnCargo`，按部件 ID 写回并保留 `.cargo.bak`；重读数量一致 |
| R01-4 返航入口、回工坊与现场恢复 | 部分 | `InputManager.cs:145-155`；`MainUIButtons.cs:92`；`PlayDraft.cs:55-92` | P/Esc 调用 `ReturnToWorkshop`，PIE 验证返回后加载原 Unicode 构型。镜头聚焦构型，原相机姿态待接 | P/退出按钮回建造态并恢复原稿与相机；取消/失败不卸载 |
| R01-5 死亡、重生与清货 | 已验 | `DestroyManager.cs:203-206`；`MainUIPanels.cs:323-349`；`WorldReturnPlayerChecks.cs:127-134` | `ABTBWorldGameMode` 检测驾驶舱死亡并进入失事状态。重生前原位保存空货舱，读取同一构型。正式 PIE 验证 HUD 动作和完整模块 | 驾驶舱被毁→死亡面板→重生→存档 cargo 清空，原模块保留 |
| R01-6 M 进攻城的货物交接 | 已验 | Unity 无此路径，必须先 `PlayEnd` 存盘再选攻城（`GameModeController.cs:188,214-218`） | `EnterSiege` 先保存探索货舱，攻城从同一构型重读。正式入口 PIE 确认攻城部署继承探索结束时的 19 枚金币 | 切攻城前先结算并写盘；攻城货舱初值等于探索结束时值 |
| R01-7 据点/建筑货仓回收 | 部分 | `CargoHold.cs:253-277`；`OutpostSalvagePlayerChecks.cs:19-37` | 流送建筑货舱爆破后掉落作者配置的货物 | 正式探索 PIE 验证据点货仓掉落、重访不重复、吸入载具货舱并随返航结算保存；测试将同一掉落移至载具附近 |
| R01-8 货物类型、币种与科技消费者 | 部分 / 范围另议 | 货舱三种类型；`CoinManager.cs:5-15` 空壳；科技只进据点编辑 | UE 已有 `ECargoKind` 与货舱核心；无独立钱包；科技消费随 W01/S01 缺 | 记录“币在货舱、无钱包”的等价性；科技在据点编辑/建造中有实际用途 |

待运行确认：探索场景是否有额外返航触发体；`CargoHold` Prefab 的容量/掉落开关；坏档/重名/覆盖行为；UE `L_Exploration` 是否手摆了可回收 Actor；M 切换同一帧旧载具是否被二次处理。

### W01 玩家建筑流送与据点生命周期

Unity 的世界建筑在**存盘后**注册：世界只读 `persistentDataPath/BuildingBlueprints`，`BlueprintStructureLibrary` 载入模板并校验，建造本身只写 JSON（`SaveManager.cs:13,84-87`；`BlueprintStructureLibrary.cs:19-49,99-106`）。每列按 `seed + 列哈希` 选模板，站点要求界内、间距、避开出生圈，20% 概率生成，并按同种子压平地形、blend 平台（`BlueprintStructureStreaming.cs:34-59`；`StreamingWorldTerrain.cs:85-137`）。实例 ID 为 `world-{seed}-{x}-{y}`，阵营为敌方；同列 `generated.Add` 保证只生成一次（`:15,36,49-57`）。

跨区时 `UnloadDistantRoutine` 把超出 `UnloadRadius` 或地面列缺失的建筑 `Capture()` 成 `blocks + durability + cargo + anchored` 并记录线/角速度，放入 `dormant`；重访且 footprint 覆盖列全部加载、容量允许时 `RestoreBuildingRoutine` 分帧重建并恢复耐久/速度（`BlueprintStructureStreaming.cs:105-144`；`BlueprintStructureRegistry.cs:127-174`）。活动实例上限 64，装载 2 ms/帧，残骸 12 片/32 块/12 s；`OptimizeVisuals` 关逐块 renderer，`BlueprintStructureRenderCache` 合并模块/材质/尺寸（`BlueprintStructureRegistry.cs:18-32,176-201`）。

据点数据在建筑 JSON 内：1–8 名驻军、每名恰好一个驾驶舱、本地部署点、激活距离 20–200 m（`EnemyOutpostData.cs:13-57`）。首个 operational 建筑建 Encounter；未激活显示无碰撞静态机体，进入 120 m 或部署点 160 m 且列齐后每帧最多 1 台、最多 16 台换成真 AI 并恢复耐久；>180 m 或地形卸载则休眠，保留 blocks/health/cargo/姿态，不算击败；只有驾驶舱死亡算击败，本次出征重访不复活；剩余 0 且炮台 0 显示 CLEARED；退出/失败 `Clear()` 丢弃全部状态（`OutpostEncounterDirector.cs:51-168,170-246,291-361`）。HUD 0.2 s 刷新最近据点距离/剩余/总数/炮台/清剿数，无清剿奖励，只有货仓掉落。

UE 正式探索只有体素列流送：`ABTBWorldStage` 持 `ColumnActors`，`SpawnColumnActor` 只建地形列；`BTBWorldGameMode` 只初始化世界与玩家载具（`BTBWorldStage.cpp:26-101,129-155,324-369`；`BTBWorldGameMode.cpp:222-261`）。`FWorldGenerationSettings::BuildingChance` 与 `LoadingFrameBudgetMilliseconds` 是死字段（`WorldStreaming.h:21,25`）；`FStreamingStep` 只有列（`:98-125`）。所谓“前哨”是 `AuthorExplorationOutpost` 烘进地图的三组 ISM 地标（中继、维护台、航标），`AddMeshBatch` 强制 NoCollision（`ExplorationOutpost.cpp:173-245`）。工坊可存 `BuildingDesigns`/`BaseDesigns`，探索没有消费者；Unity 的 `outpost`/`foundation` 仅作不透明字段保留。

| 子项 | 状态 | Unity 证据 | UE 现状与缺口 | 完成判据 |
|---|---|---|---|---|
| W01-1 模板库读取与校验 | 已验证 | `SaveManager.cs:84-87`；`BlueprintStructureLibrary.cs:19-49` | 探索启动读取 BuildingDesigns，单文件限制 4 MB | 正式探索启动建模板库；坏档跳过并给出原因，不阻断世界 |
| W01-2 站点选择与地形平台 | 已验证 | `BlueprintStructureStreaming.cs:34-59`；`StreamingWorldTerrain.cs:85-137` | 按种子与列选择，地形统一取样；建筑 Actor 由 W01-3 接入 | 同种子同列同模板/姿态/平台；不同种子不串位 |
| W01-3 注册、活动实例与休眠流送 | 已接入 | `BlueprintStructureStreaming.cs:61-144`；`WorldRegionStreaming.cs:32-98` | 正式入口 PIE 验证卸载和同站点恢复 | 大型建筑的实机预算待采样 |
| W01-4 快照恢复 | 部分 | `BlueprintStructureStreaming.cs:105-144`；`BlueprintStructureRuntime.cs:182-230` | 正式入口验证受损模块和已销毁货舱复原状态，掉落不重放 | 重访按地形重查地锚。动态碎片的速度、位姿及其他货物变更待做 |
| W01-5 渲染合并与预算 | 部分 | `BlueprintStructureRegistry.cs:18-32,176-189`；`BlueprintStructureRenderCache.cs` | 每栋共用一批绘制，逐块碰撞与耐久保持 | 正式 PIE 验证销毁实例隐藏；同负载帧预算与残骸待验 |
| W01-6 据点 schema 与工坊编辑 | 正式工坊 PIE 通过 | `EnemyOutpostData.cs:13-57`；`BuildingOutpostEditor.cs` | 建筑工坊可从敌机构型库复制守军，编辑部署点、朝向及激活距离，禁用后保留配置；无效部署点不改原文件 | 工坊能建 1–8 驻军据点并原子保存；坏数据拒绝且不改文件 |
| W01-7 驻军激活、休眠与击败 | 部分 | `OutpostEncounterDirector.cs:51-168,170-246,291-326` | 正式 PIE 验证停泊外观切真 AI、远离休眠、回返保留损伤及驾驶舱击毁后重访不复活 | 未激活静态、近距换真 AI、远距休眠、仅驾驶舱死亡算击败、重访不复活 |
| W01-8 HUD、货仓与退出清理 | 部分 | `OutpostHud.cs:31-44`；`OutpostSalvagePlayerChecks.cs:19-37`；`OutpostEncounterDirector.cs:337-361` | DX12 验证据点距离、驻军与炮台计数；PIE 验证清剿模型及货物交接；退出清理待专项断言 | HUD 显示距离/剩余/总数/炮台/清剿；货仓可回收；退出/切模式无泄漏 |

待运行确认：Unity `OutpostAuthoring` 文档写 10%，而 `WorldGeneration.asset` 实配 `buildingChance: 0.2`；本机 `BuildingBlueprints` 的实际模板集；`L_ExplorationOutpost` 的 Actor 数与变换；64 栋/2 ms 的实机成本；静态地标是否应随距离流送。

### U01 战斗 HUD、击杀信息、状态图标与推进器面板

Unity 的共享战斗 HUD 是 `Assets/Art/CombatHud/SharedCombatHud.prefab`：5 条战报、12 个威胁标记、24 个名牌、F1 推进器抽屉和 F2 调试抽屉；`MainUIPanels` 持有 `CombatHud` 并在战斗/攻城绑定（`MainUIPanels.cs:29-35`；`CombatHud.cs:67-88`）。状态图标是 `DebugManager.StatusIconRoot` 上的世界投影覆盖层，只有 F2 打开对应类别且状态非 Normal 时显示（`StatusIcon.cs:204-236`；`DebugManager.cs:63-66`）；状态灯、货舱视图和推进器喷焰是默认可见的 3D 表现。UE 的正式探索/攻城 HUD 是 `ABTBSiegeHUD` 的 Canvas 文本，UMG `UBTBHudWidget` 只在飞行试炼创建（`BTBWorldGameMode.cpp:84`；`BTBSiegeGameMode.cpp:52`；`BTBPlayablePlayerController.cpp:32`），因此没有战报、名牌、威胁标记、状态图标、状态灯、货舱视图、推进器面板或工具抽屉。

- **战报与击杀**：`CombatNotifications.Push` 把新消息插到 5 行战报顶部，行距 62 px、存活 5 s；中央庆祝提示 2.8 s，队列上限 4，溢出合并成“N ADDITIONAL TARGETS”（`CombatNotifications.cs:60-88,112-145`；`CombatFeedItem.cs:45-60`；`CombatHudTheme.cs:17-33`）。玩家击杀由 `DestroyManager` 调 `ShowPlayerKill` 并累计 `KILLS nn`；攻城由 `SiegeSession.OnAttackerResolved` / `SiegeCombatHud.AttackerResolved` 显示受害舰、攻击者、奖励和 `PENDING`（`DestroyManager.cs:194-198`；`CombatHud.cs:116-138`；`SiegeSession.cs:240-243`；`SiegeCombatHud.cs:114-117`）。
- **名牌与威胁**：名牌最多 24 个、220 m、0.1 s 采样、整舰/延迟损伤/核心三条，80 m 内或关注舰显示数值，带遮挡、互斥避让和 UI 排除区；威胁标记最多 12 个，屏内定位框、屏外箭头、后方/精英/距离、64 px 同向聚合、150 ms 文本限频（`CombatHud.cs:174-298`；`CombatNameplate.cs:47-82`；`CombatThreatMarkers.cs:35-168`；`CombatThreatView.cs:50-101`；`Theme.asset`）。
- **推进器面板**：F1 打开，主/通用/悬浮三页签，0.1 s 刷新，每行显示 `thrust / maxThrust N | PWR efficiency`，按效率变色，显示 owner 与驾驶/导引/AI 状态，空态“NO THRUSTERS IN THIS CATEGORY”（`ThrusterInfoPanel.cs:102-175`；`CombatHudPanels.cs:124-127`；`SiegeCombatHud.cs:201`）。推进器喷焰按 `thrust / maxThrust` 在 0.05 s 间隔驱动 6 种推进器喷嘴（`ThrusterVisualEffect.cs:24-45`；`Thruster.cs:286-304`）。
- **状态显示**：状态图标 42 px、3 类（连接/耐久/供电）、5 张图（Broken/Damaged/NoConnection/NoPower/UnderPower），带世界投影、遮挡、7/s 淡出和脉冲；默认只在 F2 对应开关打开且状态非 Normal 时出现（`StatusIcon.cs:95-181,204-379`；`Assets/Art/Icons/Status`）。状态灯覆盖发电机/采集机/维修容器（就绪/工作色、1.4 强度）、悬浮控制器（红/绿镜片与 1.3/0.5 灯光）和货舱（空/半/满灯、液位、特殊部件模型）（`BlockStatusLight.cs:20-34`；`HoverControllerStatusLight.cs:26-49`；`CargoHoldView.cs:33-95`）。
- **抽屉与观察 HUD**：F1/F2 互斥，F2 六个开关（供电范围、供电连接、连接状态、耐久状态、供电状态、飞行轨迹）加阵营过滤，Esc/暂停关闭，打开时释放镜头/光标并接管战斗输入，战报向右让位（`CombatHudPanels.cs:80-205`；`InputManager.cs:73,165,261`）。攻城观察 HUD 另有核心精确血量、关注舰船体/控制状态、下一舰/TAB、修基地报价、阶段/倒计时、金币增减/PENDING/HOSTILES、MOVEMENT CHECK、失败面板和 1.8 s CLEAR（`SiegeCombatHud.cs:128-227,297-300`）。
- **UE 现状**：`UBTBHudWidget` 只有船体/目标数/悬浮/目标读数/胜负横幅/提示；`BTBPlayableHUD` 与 `BTBSiegeHUD` 只有聚合计数和状态文本；没有战报、中央击杀、名牌、威胁标记、状态图标、状态灯、货舱视图、F1/F2 或逐台推进器数据（`BTBHudWidget.cpp:54-152`；`BTBPlayableHUD.cpp:21-50`；`BTBSiegeHUD.cpp:135-178`；`BTBSiegeStage.h:52-53`）。

| 子项 | 状态 | Unity 证据 | UE 现状与缺口 | 完成判据 |
|---|---|---|---|---|
| U01-1 正式 HUD 容器与图层 | 缺实现 | `MainUIPanels.cs:29-35`；`SharedCombatHud.prefab`；`CombatHud.cs:67-88` | 探索/攻城用 `ABTBSiegeHUD` Canvas 文本（`BTBWorldGameMode.cpp:84`；`BTBSiegeGameMode.cpp:52`）；UMG 只在飞行试炼创建（`BTBPlayablePlayerController.cpp:32`），没有承载战报/名牌/抽屉的正式图层 | 探索与攻城有可命名区域的 HUD 层，能同时承载状态卡、战报、名牌和抽屉；飞行试炼的 UMG 不直接当生产 HUD |
| U01-2 战报 Feed | 部分 | `CombatNotifications.cs:60-88`；`CombatFeedItem.cs:45-60`；prefab feed 5 条 | `BTBHudWidget.cpp:54-69` 与 `BTBSiegeHUD.cpp:135-178` 原有聚合计数之外，攻城 HUD 已显示 5 条带淡出的战报 | 5 行、5 s、62 px 行距、补位和淡入淡出；F1/F2 打开时整体让位 |
| U01-3 中央击杀提示与计数 | 缺实现 | `CombatNotifications.cs:112-145`；`CombatHud.cs:116-138`；`CombatHudTheme.cs:17-33` | 无中央提示、无 `KILLS nn`、无队列/合并 | 2.8 s 提示；队列 4，溢出合并为“N ADDITIONAL TARGETS”；玩家击杀计数正确 |
| U01-4 击杀事件接入 | 部分 | `DestroyManager.cs:194-198`；`SiegeSession.cs:240-243`；`SiegeCombatHud.cs:114-117` | `BTBSiegeStage.cpp:1236` 只加 `DefenderHitCount`，`:445` 只加 `CockpitBurstCount`；攻城按最终命中归属记录击杀方、目标和奖励，探索待接 | 玩家击毁敌舰、攻城 `AttackerResolved` 都产生一条带名称/奖励/待结标记的消息；同一击杀只记一次 |
| U01-5 敌舰名牌 | 部分 | `CombatHud.cs:174-298`；`CombatNameplate.cs:47-82`；`Theme.asset` 24/220 m | 正式攻城显示盟友及敌舰名牌，舰体、延迟损伤和驾驶舱耐久条按距离与焦点采样，DX12 验证颜色、数值及击毁后消失 | 最多 24 个、220 m；整舰/延迟损伤/核心三条；遮挡、互斥避让和 UI 排除区生效 |
| U01-6 威胁标记 | 缺实现 | `CombatThreatMarkers.cs:35-168`；`CombatThreatView.cs:50-101`；Theme 12 个 | 无屏内框/屏外箭头/聚合 | 最多 12 个；屏外箭头按方向、后方/精英/距离，64 px 同向聚合，150 ms 文本限频 |
| U01-7 F1 推进器面板 | 缺实现 | `ThrusterInfoPanel.cs:102-175`；`CombatHudPanels.cs:124-127`；`SiegeCombatHud.cs:201` | 无 F1、无面板；`BTBHudWidget` 没有推进器页签 | F1 打开/关闭，三页签，0.1 s 刷新；每行名称、N 值、PWR 百分比和填充条；owner 与 PILOT/GUIDANCE/AI 状态；空态 |
| U01-8 逐台推进器运行数据 | 部分 | `Thruster.cs:13-18,213,286-304` | `BTBVehicle.h:210-219` 的 Hover/Universal 挂点为私有，`BTBVehicle.cpp:971-1007` 只逐帧算命令不保存逐台当前推力；Main 推进器未进入 `PropulsionMounts`（`:295-307`）；`FUnitOutput.HoverForces` 与 `PowerStates` 可提供部分数据 | 暴露只读逐台数据（kind/名称/最大/当前/供电效率/挂点），Main/Universal/Hover 都能列；0.1 s 更新 |
| U01-9 推进器喷焰 | 缺实现 | `ThrusterVisualEffect.cs:24-45`；`Thruster.cs:286-304`；6 个推进器 Prefab | `VehicleVisuals.cpp:22-47` 只有静态色块，无喷嘴/喷焰/VFX | 6 种推进器按推力比在 0.05 s 间隔驱动喷焰；关闭/失电归零 |
| U01-10 方块状态图标 | 缺实现 | `StatusIcon.cs:95-181,204-379`；`DebugManager.cs:63-66`；`CombatHudPanels.cs:158-205` | 无世界投影状态图标；`BTBHudWidget` 只有船体条 | F2 开启后按连接/耐久/供电显示；仅非 Normal；世界投影、遮挡、7/s 淡出和脉冲 |
| U01-11 状态图标资源 | 完成资源接入 | `Assets/Art/Icons/Status` 五张图；`IconManager.cs` | 可编辑映射用于 F2 Canvas，UMG 可读，缺图回退文字 | Standalone DX12 确认受损与失电。其余状态的画面待验 |
| U01-12 方块状态灯 | 部分 | `BlockStatusLight.cs` | 发电机与机器人容器已接入 | DX12 确认发电机供电与断电，机器人任务画面待验 |

| U01-13 悬浮控制器状态灯 | 部分 | `HoverControllerStatusLight.cs` | 按控制器和载具绑定切换红/绿 | 专门近景待验 |

| U01-14 货舱视图 | 缺实现 | `CargoHoldView.cs:33-95`；Cargo/Coin/Technology 3 个 Prefab | `VehicleVisuals.cpp` 不显示货物；`BTBLootDrop` 只有世界掉落包 | 空/半/满灯色，未供电变暗；金币/科技液位；特殊部件模型数量与容量对应 |
| U01-15 F1/F2 工具抽屉与阵营过滤 | 缺实现 | `CombatHudPanels.cs:80-205`；`InputManager.cs:73,165,261` | 无 F1/F2 绑定、无六个调试开关、无阵营过滤；探索控制器只有 Z/X/M/N/Esc | F1/F2 互斥打开；Esc/暂停关闭；打开时释放镜头/光标并接管战斗输入；战报让位；阵营过滤生效 |
| U01-16 攻城观察 HUD 摘要/失败/CLEAR | 部分 | `SiegeCombatHud.cs:128-227,297-300` | 正式 PIE 验证盟友、敌舰和全景切换、自由相机移动及复原、敌舰死亡回退与败北后重试同一基地。DX12 确认精确耐久、AI、PENDING/HOSTILES、交战计时、MOVEMENT CHECK、CLEAR 和独立败北面板。战间修缮报价已接入 | 正式 PIE 验证双击接管、拒绝敌舰及 Tab 交还。HUD 区分 PILOT、GUIDANCE、AI。DX12 确认 RECOVERY 和 MOVEMENT CHECK。实际鼠标输入及 Unity 实时对照待验 |
| U01-17 掉落标签/信标 | 部分 | `LootDrop.cs:10-45,327-368`；`Assets/Resources/Salvage/LootDrop.prefab` | Meridian HUD 投影标签和信标，避让重叠，掉落散开并悬浮自转。Standalone DX12 截图确认金币、部件文字可读，探索接入和跨引擎动画对照待验 | 掉落显示名称/数量、信标和爆闪；屏幕内可读、屏幕外/遮挡隐藏，100 m 内自动吸附；散落/悬浮/自转与源一致 |

待运行确认：Unity 状态图标只在 F2 打开对应类别时显示，需确认用户是否要默认常显；F1/F2 抽屉是否属于正式玩家功能还是调试工具；24 名牌/12 标记的实际帧成本；推进器面板在移动母舰/攻城观察时的 owner 切换；`SharedCombatHud` 在探索场景的绑定时机。

### 证据附录：未展开组

M01/M02、B01–B03、B06、F01/F02、P01、C02、K01、S02、R02、W02、X01、V01 仍沿用上一轮目录级盘点，未在本轮逐代码展开。C01、T01、S01、R01、W01、U01 已在本轮展开。它们与本轮展开组的交叉点已在表中标注：B06 需补爆炸字段；W02 需承接爆炸/流星的地形球形破坏；X01 的探索返回目标与 R01-4 共用；S02/B04 的机库改造与 S01-5 共用；R02 的采集机与 R01-2 共用；K01/F02/P01/R01 的相关 HUD 与表现由 U01-2..17 分项承接，U01-1/U01-15/U01-16 另管 HUD 容器、工具抽屉和攻城摘要。下一轮逐组核对时按同样格式补入，不以本表六组替代其余组。
