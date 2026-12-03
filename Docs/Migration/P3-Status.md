# P3 当前状态（2026-12-03）

P3 首个可玩关卡 [L_MeridianSiege](../../Content/BTB/Maps/L_MeridianSiege.umap) 已从 HY-Sandbox 的 Meridian Airworks 构型烘焙。它保存了 612 项基地布局，包括核心与四座机库。模块以 UE 基础体块表达，机库尺寸、入口方向、槽位和位置可在 Details 中修改。

环境采用冷色工业晨景。天空大气、体积云、高度雾、暖色主光、冷色补光和后处理都保存在场景的 `Environment` 文件夹。远景地面使用独立的无光照材质，并关闭碰撞。镜头调低后可同时看到天空、机库与出库的舰艇。

在 UE 中打开该地图后按 Play。按 **1–4** 指定机库部署，按 **D** 在首个适配的空位部署 Finch，按 **Space** 开始一波，失败后按 **R** 重开。重库可部署 Finch，升库净空不足，每次成功部署花费 475 币。

两艘 Finch 开门出库后，在固定战位通过视线命中敌舰。第一波清空后，两艘舰艇通过各自的入口航线回到泊位，结算奖励只发一次。机库航线使用预设路径，战位启用 Chaos，敌舰对核心仍使用简化伤害规则。

| ParityMatrix | 当前结果 | 剩余 |
|---|---|---|
| B04 机库 | 源布局、前/顶门、净空、扣费和泊位可在 UE 验证 | 运行时改造/换购，升库实际舰型，Unity 对照 |
| S01 攻城 | 部署、战斗、返航、结算、失败已通过 UE 冒烟 | 真实基地模块、敌舰编成、自主导航和 Unity 对照 |
| X01 模式 | 规则核心已测，攻城可独立开图 | 进入探索、切换和世界卸载 |
| T01 天气 | 已有排程规则 | 场景接线、表现和物理 |
| R01/R02 回收及 Bot | 尚未移植 | 货舱、回收结算和移动母舰停靠 |
| W01/W02 世界 | 尚未移植 | 区域流送、会话内地形改动 |
| A01 与阶段门禁 | 已有音频骨架 | 40 舰满编、断裂、音频预算、M9 和长稳工具 |

验证见 [DX12 报告](Results/2026-12-03-p3-meridian/index.md)，重新烘焙入口见 [P3 工具](Tools.md#p3-攻城冒烟)。Unity 对照依据为提交 `a07efb538dd96963cad2bf084ca840326cdeeade` 的 `MeridianSiegeScenario.cs` 和 `MeridianAirworks.json`。场景内布局按 `UE(X,Y,Z) = (Unity Z,X,Y) × 100` 转成厘米。P3 出口仍待验收。

## 已有规则核心

### 攻城比赛（`BTB::Siege::FSiegeMatch`）

- 阶段沿用 `EPhase`：Deployment/Battle/Intermission/Defeat/Returning；只有整备期可开波、可部署、可维修。
- 波次配额 = `first + (wave-1) × growth`，上限 `maximumWaveSize`；蜂群波数量翻倍（×2），精英波不加量、只换更重的蓝图并翻倍击毁/清波奖励；两者同波时精英优先，倍率不叠加。
- 生成成功才扣名额；同一敌机只结算一次；击毁立即发奖，返航结算开启时改为待结，`CompleteReturn` 只入账一次。
- 天气是波次独立目标：敌舰清空但天气未结束时停在 Battle。
- 经济：整备期才可花费；换购先抵残值再扣价，溢出与负值拒绝；失败不改变余额。

### 波次导演（`BTB::Siege::FWaveDirector`）

- 固定种子 `FRandomStream` 决定角度与蓝图；首舰延迟 5 s、常规间隔 3 s、蜂群间隔 ×0.65（钳制 0.2–1.0）。
- 在场预算 `maximumActiveEnemies` 与波次配额双重门禁；先结算再生成，击毁释放的槽位当帧即可复用。
- 精英波取最重蓝图并忽略玩家选择；蜂群波缩短间隔但不叠加精英倍率。
- 孤舱退场：仅“只剩驾驶舱、无推进、无武器”的敌舰，2 Hz 扫描、2 m 位移窗口、12 s 超时；`0` 关闭。超出可玩边界立即退场。
- 失能清波：来袭者与友舰都无可用推进/武器并持续 `disabledGrace`（默认 5 s）后整波无奖励释放，避免占死名额。
- 世界层持有 Actor：导演只发 `FAttackerSpawnRequest` 与 `FAttackerResolution`，由世界生成/销毁并回填 `FAttackerSnapshot`。

### 机库（`BTB::Siege::FHangarRules`）

- 尺寸按 Unity 的 width/height/depth 语义保存，与 UE 设计网格 `(X=depth, Y=width, Z=height)` 显式互转，避免静默换轴。
- 偶尺码：`(m+1)/2×2`，钳制 4–64 m；外壳瓦片沿用源的“地板+顶棚、侧墙、后墙”布局，不重复角块，前/顶入口共用同一套瓦片。
- 外壳费用 = 瓦片数 × 4 × 金属单价（默认 5）+ 外表面积 × 每平方米装配费（默认 1）；数量上限按资源钳制 1–6。
- 校验：直立（local up · world up ≥ 0.999）、清晰空间 ≥3×2×3 m、入口仅前/顶、数量 ≤ 上限。
- 净空：蓝图包围盒三轴 ≤ 内空尺寸（内空 = 尺寸 − 2 m）；Finch 实测 17.9×7.4×17.9 m，Meridian 重库内空 20×10×30 m 可容、升库 12×8×16 m 不可容；吊舱中心对齐并与底板留出碰撞体内缩间隙。
- 泊位选槽：`-1` 取首个可用泊位；指定泊位只查该位；失败返回与源一致的原因且**不扣金币**。真实扣费仍由世界层在生成成功后按源顺序调用。

### 双模式流（`BTB::Sim::FGameModeFlow`）

- 七态：Building/Choosing/Loading/Exploring/Siege/Returning/Failed；同一时间只有一个模式场景。
- 守卫：仅 Building 可开选择面板；Choosing/Failed 可发起选择；Loading/Returning 拒绝并发选择与重复开启。
- 探索进入前检查可玩性（无驾驶舱则停留在 Choosing 并显示原因）；攻城跳过该检查。
- 加载失败 → Returning → Failed，失败原因保留；探索返回走世界的 play-end 路径（状态保持 Exploring），`NotifyExplorationEnded` 后才返航。
- `BlocksBuildInput`：除 Building 与 Exploring 外全部封锁放置与建造输入。
