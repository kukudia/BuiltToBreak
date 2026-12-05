# P3 当前状态（2026-12-03）

P3 首个可玩关卡 [L_MeridianSiege](../../Content/BTB/Maps/L_MeridianSiege.umap) 已从 HY-Sandbox 的 Meridian Airworks 构型烘焙。它保存了 612 项基地布局，包括核心与四座机库。模块以 UE 基础体块表达，机库尺寸、入口方向、槽位和位置可在 Details 中修改。

环境采用冷色工业晨景。天空大气、体积云、高度雾、暖色主光、冷色补光和后处理都保存在场景的 `Environment` 文件夹。远景地面使用独立的无光照材质，并关闭碰撞。镜头调低后可同时看到天空、机库与出库的舰艇。

在 UE 中打开该地图后按 Play。按 **1–4** 指定机库部署，按 **D** 在首个适配的空位部署 Finch，按 **Space** 开始一波，失败后按 **R** 重开。重库可部署 Finch，升库净空不足，每次成功部署花费 475 币。

两艘 Finch 开门出库后，在固定战位通过视线命中敌舰。第一波清空后，两艘舰艇通过各自的入口航线回到泊位，结算奖励只发一次。机库航线使用预设路径，战位启用 Chaos，敌舰对核心仍使用简化伤害规则。

| ParityMatrix | 当前结果 | 剩余 |
|---|---|---|
| B04 机库 | 源布局、前/顶门、净空、扣费和泊位可在 UE 验证 | 运行时改造/换购，升库实际舰型，Unity 对照 |
| S01 攻城 | 部署、战斗、返航、结算、失败已通过 UE 冒烟 | 真实基地模块、敌舰编成、自主导航和 Unity 对照 |
| X01 模式 | Additive 切换、旧场景释放与返回已通过模式冒烟；M/N 可手动切换 | Unity 运行时对照、共享服务与存档交接 |
| T01 天气 | 流星/龙卷场景、预警、物理与清理已接；强制事件冒烟通过 | 陨石伤害、正式 VFX/音效、Unity 运行时对照 |
| R01/R02 回收及 Bot | 货舱、残骸掉落、采集机与返航写盘已在 UE 跑通；2 特殊部件 + 84 金币入库，二次写盘不翻倍 | Unity 运行时对照、据点残骸、维修 Bot、自由飞行母舰 |
| W01/W02 世界 | 可玩探索世界已接：49 列体素地形与碰撞、环序流送、边防护卫、Z/X 地形编辑；跨 8 列往返与卸载重载编辑保留通过 | 建筑/敌人装载、正式地形材质、Unity 运行时对照 |
| A01 与阶段门禁 | 40 舰 3×60 s、15 min 长稳、16 舰断裂突发、音频线程/voice/丢弃预算、M9 核心+世界层、Parity 22/22 均已通过 | 无 P3 门禁剩余；Unity 运行时数值对照仅作证据强度备注 |

验证见 [DX12 报告](Results/2026-12-03-p3-meridian/index.md)，重新烘焙入口见 [P3 工具](Tools.md#p3-攻城冒烟)。回收/Bot 的自动化与运行时冒烟见 [P3 回收归档](Results/2026-12-03-p3-salvage/index.md)，探索世界见 [P3 世界归档](Results/2026-12-03-p3-world/index.md)，天气见 [P3 天气归档](Results/2026-12-03-p3-weather/index.md)，双模式切换见 [P3 模式归档](Results/2026-12-03-p3-mode/index.md)，性能门禁见 [L1](Results/2026-12-03-p3-l1/index.md)、[Soak](Results/2026-12-03-p3-soak/index.md)、[断裂](Results/2026-12-03-p3-fracture/index.md)、[音频](Results/2026-12-03-p3-audio/index.md)、[Parity 覆盖](Results/2026-12-03-p3-parity/index.md)、[M9 世界](Results/2026-12-03-p3-m9-world/index.md)；工坊复验的当前 checkout `BTB.*` 为 57/57 Success，见[记录](Results/2026-12-04-build-workshop/acceptance.md)。Unity 对照依据为提交 `a07efb538dd96963cad2bf084ca840326cdeeade` 的 `MeridianSiegeScenario.cs` 和 `MeridianAirworks.json`。场景内布局按 `UE(X,Y,Z) = (Unity Z,X,Y) × 100` 转成厘米。P3 门禁已通过。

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

### 回收与货舱（`BTB::Salvage`）

- 货舱：类型（特殊部件/金币/科技）、容量、预订占位、供电后入库；预订先于供电，和源一致；特殊部件逐件保存，金币/科技合并。
- 残骸：仅敌方、未转换模块参与；先判定特殊部件（8%），未命中再判金币（30%），金币数量 `max(1, coinsPerBlock)`；路径归一化兼容 `Assets/Resources/...prefab` 与 `Blocks/...`。
- 返航：按部件 id 覆盖写回 `cargo`，缺失/损坏/锁定/备份失败四类故障保留原文件并返回可操作原因；原子替换并保留 `.cargo.bak`。
- 世界层：`ABTBSalvageStage` 逻辑并入 `ABTBSiegeStage`；`ABTBLootDrop` 负责散落/吸附/认领，`ABTBCollectionBot` 执行采集任务。返航在机器人全部停靠且附近无可回收特殊部件后才结算，避免结算抢在下一轮扫描前丢货。

### Bot 导航与采集（`BTB::Bots`）

- 速度无固定上限，只用 `sqrt(2·a·d)·0.8` 制动曲线与 48 m/s² 加速度预算；急转时优先保留纵向制动能力。
- 移动母舰：每次以 home 最新位姿计算接近点，捕获距离随相对速度扩大到 `max(20 cm, |v|·dt·1.5)`；停靠用 300 cm/s、540°/s 收敛到 8 cm / 8°，取消时保留暂存速度供调用方恢复。
- 采集任务：0.5 s 扫描、60 m 范围、1.2 m 拾取、45 s 超时；只在停靠后交付；供电只限制停靠起飞，空中任务继续完成。
- 世界层：`CollectionBotContainer` 部件驱动的灰盒采集机已完成起飞/拾取/返航/停靠/入库；`TechnologyHold`、`CoinHold`、`CargoHold` 分别映射到对应货舱类型。

### 世界流送与体素编辑（`BTB::World`）

- 体素：16..128 × 16..128 × 16..64（X/Y 水平、Z 高度）的确定性高度场 + 6 处金属遗迹；`Get`/`Set` 维护实体计数，FNV-1a 指纹作为编辑基线。
- 编辑：捕获与种子的差量；恢复前校验版本、种子、尺寸、基线指纹、重复单元、越界与材质范围，失败不改目标世界。
- 流送：按 Chebyshev 环序选择下一列，先卸载超出 `unloadRadius` 的列再加载，焦点与列版本不变时限流；卸载只清加载位，保留本次会话的列数据，因此同轮重载保留编辑、重复生成计数不增加。
- 边防护卫：水平边界钳制、单步速度限制、预测包围盒就绪检查；地形未就绪时冻结并记住目标位姿/速度，就绪后传送并恢复，取消时保留暂存数据。
- 可玩世界：`ABTBWorldStage` 以 `ProceduralMeshComponent` 生成每列地表与侧面、开启复杂碰撞；开场同步装载 49 列后生成 Finch，`ABTBWorldGameMode` 每帧用守卫推进焦点，`ABTBWorldPlayerController` 复用统一输入帧并以 **Z 挖 / X 填** 编辑视线命中的地表。编辑只重建本列与四邻列网格；`-BTBWorldSmoke` 验证跨 8 列流送、旧列卸载、无重复生成与卸载重载后的编辑保留。
- 表现：场景动态生成天空大气、太阳光与实时 SkyLight；地形使用灰盒顶点色/单色材质，当前仍有部分背面阴影偏黑，正式地形材质留待美术阶段。

### 天气场景（`ABTBWorldGameMode` + `ABTBMeteor`/`ABTBTornado`）

- 调度仍由 `FWeatherDirector` 负责；新增 `BeginEvent` 供脚本/场景强制流星或龙卷，保留同一套预警、时长与流星间隔。
- 流星：`ABTBMeteor` 按 `FMeteorSpawn` 无重力飞行，未命中寿命为 7 s。首次命中关闭发光，刚体继续保留约 5 s。天气结束时立即清除在途流星。探索地形命中与残留见 [DX12 验证](Results/2026-12-05-meteor-impact.md)。
- 龙卷：`ABTBTornado` 为旋转圆柱漏斗，事件开始时在玩家焦点生成；对 40 m 内的玩家刚体施加切向与上升风力，事件结束销毁。
- 预警：`WarningSeconds` 为正时在屏幕显示倒计时，0 表示事件进行中；世界冒烟记录到 1 s 预警。
- 冒烟：`-BTBWeatherSmoke` 先强制流星（1 s 预警、2 s 事件），验证生成与清理；再强制龙卷，验证生成、风力与结束清理。

### 模式切换（`ABTBWorldGameMode::EnterSiege`/`ExitSiege`）

- 进入：探索状态 → `RequestReturn`/`NotifyExplorationEnded` → 释放探索 Stage、玩家、天气与动态光照 → `NotifyReturnFinished` → Choosing → `Select(Siege)` → `ULevelStreamingDynamic::LoadLevelInstance` 装载 `L_MeridianSiege`。
- 加载：流送层 `OnLevelLoaded` 后查找并初始化 `ABTBSiegeStage`，把视图切到 `SiegeOverview` 相机；关卡实例的 Actor 注册可能晚于加载回调，世界层会逐帧重试直到 Stage 就绪。
- 返回：`RequestReturn` → 卸载流送层 → `OnLevelUnloaded` → 重建探索世界并重新进入 Exploring；模式核心记录单场景数 0/1。
- 输入：探索控制器按 **M** 进入攻城、**N** 返回探索；攻城模式下玩家载具已释放，移动输入不会误操作。
- 冒烟：`-BTBModeSmoke` 验证 Exploring → Siege → Exploring、Siege 期间探索 Stage 无效、返回后旧 Stage/玩家弱引用失效且新的探索世界可用。

### 性能、长稳与音频门禁

- **L1 40 舰**：`-BTBL1` 固定 L1 相机，40 舰/160 炮塔、3,800 部件、×100 耐久、6 s 暖机 + 60 s×3。P95 6.425–7.404 ms、P99 7.198–8.347 ms、单帧最大 29.030–30.312 ms、尾部帧 0.008–0.019%、显存 560.8–629.6 MB；3 轮全过。20→40 P95 边际成本 0.057 ms/舰。
- **长稳**：`-BTBSoak` 20 舰 15 分钟，稳态 878.9 s；显存 +69.6 MB 后稳定、UObject 0 增长、开火/命中 144,880；`soak.json` 通过。
- **音频**：`BTBAudioAudit` 60 s 以 160/160/4 事件率驱动，19,437 请求、活跃 voice 峰值 24（≤64）、硬丢弃 0%、`PlaySfx` 提交最大 0.927 ms；选中真实 `AudioMixerRenderThread(1)`，60 s 音频线程 CPU 1.078 s / 2,813 次回调 = **0.383 ms/回调**（≤1.5 ms）。
- **断裂突发**：`-BTBFractureBurst` 16 舰同帧断裂，299 个碎片、1,316 个保留部件，当帧重建 5.695 ms，2 s 后 UObject 增量 300（≤1,000），全部 16 舰逻辑一致。
- **趋势/CI**：`run-p3-l1.ps1` + `trend-l1.mjs` 与 `run-p3-soak.ps1` 已写入 `.github/workflows/ue-perf.yml`（手动/每周），L1 对比已提交基线，超过 10% 退出码 2；15 分钟 soak 产物随 workflow 上传。
- **M9**：`BTB.Sim.FleetAbstraction` 覆盖 600 m 进入/300 m 退出滞回、离屏/交互禁用、5 Hz 期望值积分、时间跳跃补算与同状态确定性；10 舰全步进对照位置/生命一致。世界层探索世界生成 4 艘真实巡逻舰（-350 m），抽象 2 s 位移 801.9 cm（10 个 5 Hz 步），玩家靠近 120 m 后恢复 tick/物理；`-BTBM9Smoke` 通过。
- **ParityMatrix**：`parity-check.mjs` 校验 22/22 行 `UEStatus` 已填写（100% 覆盖）、9/9 个 P3 行含 UE 验收证据；Unity 运行时数值对照仍作为证据强度限制标注，不阻塞覆盖门禁。
- **剩余**：无 P3 门禁剩余；Unity 运行时数值对照与正式资产/打包复核作为证据强度备注。

