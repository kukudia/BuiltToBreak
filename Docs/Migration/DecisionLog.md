# 迁移决策记录

## D-01 构型命名与 Unity 兼容（2026-12-03）

玩家可保存并重建的设计称为「构型（Design）」。UE Blueprint 沿用引擎名。UE 项目文档、后续 UI 和新接口统一用 Design。现有 Unity 源路径、代码符号和序列化字段作为导入契约保留。Finch 交换样本采用可扩展的 v1 外壳，并留存源字段供旧读取器使用。旧世界和进度存档仍按迁移纲领 Q7 处理。

## D-02 P0 渲染与查询基准（2026-12-03）

渲染基准固定摄像机、实例数、变换轨迹和画质。查询基准使用固定候选和穿透场景，记录候选路径成本与检测结果。Unity 固定提交默认包含分区粗筛，查询 V0 参考其既有 legacy 开关，默认配置单独记录。仅在跨引擎夹具、窗口、场景语义和统计方法一致时比较同类结果。现有 Unity 的 D3D11 实战采样用于历史对照。

## D-03 本机引擎与回退前置条件（2026-12-03）

当前使用 Launcher 安装 `5.9.0 / CL 60738873`。受版本关联 GUID 影响，新机器按 CL 安装并重新关联项目。技术纲领记录的 5.8 回退方案属于独立实验。回退前需获得准确安装来源与原方案归档，使用独立分支和工程副本进行兼容判断。

## D-04 性能路线开工复核（2026-12-03）

本机 UE 5.9.0 / CL 60738873 的 `HierarchicalInstancedStaticMesh.cpp` 显示，实例位置变化会将树标为过期，非就地路径可请求异步重建。P0 先跑静态对照与三种原生动态路径。自建 Compute 的依据是实际提交瓶颈与同机收益。Chaos 的接触数、碰撞形状数和断裂重建进入 P0，P2 仍负责手感和生产参数标定。

稳态帧用打包版的实际 Present 间隔验收。保留既定 40 舰 0.5% 超预算帧门槛与 33 ms 最大帧，P99 和扩展指数用于解释回归。解除 120 FPS 限制后才能验证 2 舰的 8.00 ms P95。满编稳态与断裂峰值分开采集。Unity 最新空间分区单项成本下降，密集档超预算占比仍为 100%，因此不据此推断 UE 的 40 舰结果。实测状态与后续判据见 [P0 运行说明](P0-Runbook.md)。

## D-05 模块边界偏差（2026-12-03）

保留 `BTBRuntime` 的名称，以其当前的 Core + Json 依赖承担纲领中的 `BTBCore` 职责。构型和图算法继续留在该纯逻辑模块。P0 通过后补 `BTBTests` 和 `BTBRender`，分别承载独立自动化测试与渲染管线。其余模块在出现具体调用者和依赖边界时按需建立。


## D-06 唤醒审计推迟到 M8 之后（2026-12-03）

`BTBWakeAudit` 需要对一个真实的激活集做"独立规则重算"。当前工程尚无 M8 激活集实现，此时建工具只能审计空集合，会产出假通过。

决定：M8 落地前不实现，先在 ParityMatrix 登记依赖；工具接口在 M8 实现时同步确定。

> 落地（2026-12-03）：M8 激活集与 `FWakeAudit` 已实现（见 D-11）。接口固定为 `Verify(Set, Inputs, OutViolations)` + `WriteCsv`；世界子系统已接入每 10 个运行帧的审计（见 D-12）。

## D-07 P0 严格门禁与预算记录（2026-12-03）

`BTBBench` 增加 `-BTBStrict`，用退出码表达结论：0 通过 / 2 预算越线 / 3 一致性失败 / 4 参数非法。

预算由 `BTB::Budget::FGuard`（`BTBRuntime`，仅依赖 Core）逐帧记录，输出 `Saved/BTBBench/<场景>-budget.csv`。GPU 与显存门槛从 JSON 字段单独判定，不混入帧预算——两者量纲不同，混在一起会让"帧预算通过但显存爆"漏检。

JSON 增补 `strict`、`budgetCsv`、`budgetViolations`、`worstFrameMs`、`worstFrameAtSeconds`、`worstFrameIndex`，用于定位单帧尖峰（batch-ism 曾出现 39.46ms 单帧）。

### 补充：单帧尖峰的归因与退出码口径（2026-12-03 实测）

- 40 舰 `batch-ism` 在 Editor `-game` 下最慢帧 **32.87ms**（t=0.93s，第 88 帧），该帧 `instanceUpdate` 仅 **0.152ms**；而上传最慢的帧（0.298ms）帧时间正常。结论：**尖峰不来自实例上传**，来自本探针未覆盖的渲染/RHI/系统调度；打包版 39.46ms 尖峰同属此类，需用 Insights 抓该帧才能进一步归因。
- Editor `-game` 模式下 `RequestExitWithStatus` 的进程退出码不总被传出（实测 JSON 记 `exitCode=2` 而进程返回 0）。因此 `run-p0.ps1` 以**报告中的 `exitCode` 为准**，进程码仅在非零时优先。打包版仍以进程码为准。

## D-08 无线供电移植（2026-12-03）

Unity 的供电以 `ControlUnit` 为单位：`PowerGeneratingUnit`、`PowerTransmissionDevice` 和 `Power` 组件按世界坐标盒范围连成电网，再按已启动负载的剩余需求比例分配。UE 以单单位电网为边界移植，不跨舰连接；代码在 `BTBRuntime/Power`。

| 决策 | 内容 |
|---|---|
| 数据来源 | 功率参数由固定 Unity 提交 `a07efb53` 的 Prefab 导出到 [旧目录快照](Fixtures/LegacyPartCatalog.json) 的 `power` 字段，`export-design-parts.mjs --check` 校验。 |
| 范围语义 | 中继覆盖与互连都按世界坐标轴对齐盒判断，含边界；中继互连取两端 `connectionRangeCm` 的较小值，发电机只受中继连接范围约束。 |
| 分配 | 同一电网输出累加；覆盖负载按 `max(minWorkingPower, standardWorkingPower)` 的剩余需求比例分配；空闲负载不占功率，只有登记可用性时才累计 `PotentialPower`。 |
| 确定性 | 负载按节点顺序收集并升序处理。Unity 用 `HashSet` 顺序，差异只影响浮点舍入；UE 不复制不确定顺序。 |
| 重建时机 | 按脏标记重建，不逐帧。当前复杂度 `O(R² + R(G+L))`；暂不移植 Unity 的 `PowerPositionIndex`，大舰实测越线后再做空间索引 A/B。 |
| 交接 | 负载的 `bWorkRequested` 由后续飞行/武器控制设置。F01/F02 接入时只改请求标志，不直连电网。 |
| 未覆盖 | Unity 运行时同一场景的分配数值、真实控制驱动、40 舰重建耗时。 |

> 更正：D-10 将覆盖与互连改为单位局部坐标盒，本节的世界坐标 AABB 不再代表 UE 语义。

## D-09 悬浮飞行核心与 F02 源修正（2026-12-03）

Unity 固定提交 `a07efb53` 中 `Assets/Scripts/Features/Flight/Hover/ThrusterAllocator.cs` 没有被任何脚本引用。实际运行的是 `HoverFlightController.DistributeThrust`（按最大推力比例分配升降推力并叠加倾斜助力）与 `Thruster.GetPoweredThrust / ApplyThrustChangeRateLimit`（供电缩放、最大值夹紧、变化率）。UE 因此按运行中的实现移植，并把 ParityMatrix F02 的 UnitySource 改为 `HoverFlightController.cs`。

| 决策 | 内容 |
|---|---|
| 源修正 | 若 Unity 以后接线 `ThrusterAllocator`，用新夹具重开 F02 对照；当前不移植未运行的求解器。 |
| 单位 | 核心统一用厘米、kg、kg·cm/s² 与 rad/s。误差与重力同比例缩放，源 PID/补偿常数可直接沿用。 |
| 分配 | 升降需求先夹在 `[0, totalMaxThrust]`，再按各推进器 `maxThrust/totalMaxThrust` 分配；停用推进器份额不重分配；倾斜项按力臂、`cross(positionFromCOM, up)` 与倾斜方向的投影加权，并逐推进器夹紧。 |
| 供电 | `PowerEfficiency = isWorking ? efficiency : 0`。先缩放目标推力并夹到组件最大值，再按最大变化率从上次输出逼近；移除工作请求后的残余推力仍按变化率衰减。 |
| 坐标系 | 航向用 UE 的 XY 平面（Unity 用 XZ），固定 90° 轴差在差角里抵消；角速度用 rad/s，`FQuat::ToAxisAndAngle` 的角度 >180° 时折算为负角以对齐 Unity。 |
| 未实现 | 刚体施力、输入（Q/E、WASD）、失电退出与 AI 巡航状态机（`FlightPropulsionControl` 的油门/制动迟滞）。六向推力预算与航迹步进已由 `FThrustModel`、`FFlightControlMath` 补上。F01/F02 的飞行验收需 P2 载具集成后才能签。 |

## D-10 供电覆盖改用单位局部坐标（2026-12-03）

用户要求：供电不得使用世界轴对齐盒，因为舰体原地转向会改变覆盖。世界 AABB 把船体局部几何与世界朝向耦合，同一对角偏移会随转向进出范围，表现为供电无故中断。此项有意偏离 Unity（Unity 使用世界坐标 AABB）。

| 决策 | 内容 |
|---|---|
| 坐标 | `FPowerNode` 只保存单位局部坐标（cm）；`FPowerNetwork` 不接收世界位姿，覆盖、互连和分配全在船体坐标系计算。 |
| 语义 | 盒仍按轴对齐，但轴向固定在船体局部轴。转向与平移不改变任何电网成员或负载覆盖。 |
| 偏差登记 | Unity 仍用世界 AABB。跨引擎对照必须固定同一船体姿态，或先把 Unity 参与点转到局部再比较；差异登记在 ParityMatrix P01。 |
| 反转条件 | 若将来需要世界空间供电场（外部供电塔等），另建世界查询层，不改变单位内电网语义。 |
| 影响 | `BuildNodes` 去掉根变换参数；`BTB.Power.Network` 增加对角覆盖回归与世界盒反例。 |

## D-11 激活集与唤醒审计（2026-12-03）

按纲领 §4.3 实现 L1 激活集：单位状态 `Active / Sleeping / Static`，六类唤醒条件全部落地，检查粒度为单位。代码在 `BTBRuntime/Sim`。

| 决策 | 内容 |
|---|---|
| 状态 | `Static` 不模拟、不隐式唤醒，保留查询与碰撞数据；清除静态后显式回到 `Active`。新注册单位为 `Active`，安静达到延迟后才睡。 |
| 六类唤醒 | 受损、玩家进入阈值、进入他舰射程、指令变更由单位输入直接判定；邻舰状态变化与时间跳跃结束走延迟事件队列。记录原因与计数，便于测试与审计。 |
| 阈值 | 速度、睡眠距离、唤醒距离与睡眠延迟放在 `FActivationSettings`，不硬编码；睡眠与唤醒阈值差 20 m 滞回，防止边界抖动。Q3 的 300/600 m 由上层填值。 |
| 检查粒度 | 每单位每步一次比较，不按部件轮询；不做空间查询，射程与邻舰信息由单位网格/武器系统提供。 |
| 审计 | `FWakeAudit::Verify` 用独立代码重算"睡眠但应醒"，不调用 `Step`；`WriteCsv` 输出 `slot,state,expectedReason`。世界子系统挂钩见 D-12。 |
| 反转条件 | 若 M9 统计模式需要睡眠单位继续低频仿真，另加 `Statistical` 状态，不改六类唤醒条件。 |
| 未覆盖 | M9 可见但远覆盖、回放哈希。 |

## D-12 世界仿真子系统骨架（2026-12-03）

Game / PIE 世界使用单个 `UBTBSimulationSubsystem::Tick` 调度。60 Hz 固定步依次推进激活集、活动单位的脏供电和悬浮命令。每帧最多补两步，丢弃的整步时间可读取。审计每 10 个运行帧在固定步之后独立检查，只有违反唤醒规则时写报告。世界自动化驱动真实 Tick。正式 Chaos 相位和载具绑定保留为集成边界。接口与流程见 [开发日志](../../DEVELOPMENT-UE.md#p1-仿真子系统)。

## D-13 部件目录扩展为生产属性（2026-12-03）

装配、伤害与飞行需要 Prefab 上的物理属性。`export-design-parts.mjs` 现在同时导出它们，`--check` 校验全部字段；任何字段缺失或非法都会拒绝整份目录，不保留半份定义。

| 字段 | 来源 | 用途 |
|---|---|---|
| `role: cockpit` | `Cockpit` 组件 | 断裂时保留驾驶舱所在分组；同一单位只允许一个。 |
| `gridSizeCells` | `Block.x/y/z` 按 UE 轴序 | 建造吸附、占用与重叠检查。 |
| `massKg` | `Block.RefreshMass`（自定义质量或格体积） | 刚体质量、质心、转动惯量与推力预算。 |
| `durability` | `Durability.maxDurability` | 部件当前/最大耐久。 |
| `collision.sizeCm` | BoxCollider `m_Size` | 部件碰撞代理；连接探测盒与装配盒共用同一尺寸。 |
| `collision.speedThresholdCmPerSec` / `damagePerJoule` | `Durability.collisionSpeedThreshold` / `damageMultiplier` | 碰撞伤害阈值与每焦耳伤害。 |
| `thrust` | `HoverThruster` / `UniversalThruster` 的 `maxThrust` 与 `maxThrustChangeRate` | 悬浮绑定与六向预算。目录保存牛顿，消费方按 `1 N = 100 kg·cm/s²` 换算。 |
| `hover` | `HoverFlightController` 的序列化字段 | 高度/倾斜/航向参数与目标高度。 |

`HeightP` 在 Unity 中是未序列化的私有常数 0.5，按质量缩放（`currentHeightP = mass × 0.5`）；绑定方按同一规则计算，不写入目录。Unity 的 `_collisionDamageScale`、`_maximumCollisionHealthFraction` 与冷却仍是运行时字段，默认 1 / 1 / 0。

## D-14 碰撞伤害与耐久核心（2026-12-03）

按 `Durability`、`ImpactPhysics` 与 `CollisionDamageResolver` 移植到 `BTBRuntime/Combat`。

| 决策 | 内容 |
|---|---|
| 单位 | 内部用厘米与 kg·cm/s²；伤害能量按焦耳计算，速度先换算成 m/s，再乘 `damageMultiplier`。 |
| 能量 | `0.5 × 折合质量 × max(0, v² − 阈值²)`；阈值以下不扣耐久。 |
| 分摊 | 一次碰撞的法向求解器能量按接触点分摊：折合质量、`effectiveMass = min(reducedMass, 法向冲量 / (v(1+e)))`，每个受击部件按接触数占比，同一帧只保留最强一次。 |
| 上限 | 单次伤害夹到 `maxDurability × maxHealthFraction`；冷却按部件记录；爆炸保护期内不受伤。 |
| 跳过 | IgnoreCollision 层、运动学刚体、双方爆炸保护期；无耐久归属的接触仍参与速度与冲量统计。 |
| 遥测 | 玩家载具在法向速度超过 1 m/s 时上报焦耳与牛顿秒，供后续冲击反馈使用。 |
| 未覆盖 | 碰撞事件接线（由载具 Actor 完成）、`DestroyManager` 的销毁表现、攻城阶段门控、UI 血条。 |

## D-15 网格建造与撤销（2026-12-03）

按 `BuildPlacementGeometry`、`CreateBlockAction` / `DeleteBlockAction` / `RotateBlockAction` 与 `ActionManager` 移植到 `BTBRuntime/Build`。

| 决策 | 内容 |
|---|---|
| 锚点 | 放置、移动与旋转共用“最小角所在整数格”的锚点公式；奇数尺寸中心落在半格，偶数尺寸落在整格。 |
| 舍入 | Unity 的 `Mathf.Round` 是银行家舍入，UE 用 `FMath::RoundHalfToEven` 复现；直接写 `FMath::RoundToInt` 会把半格情况整体偏移一格。 |
| 旋转 | 每轴欧拉角吸附到 90° 整数倍；非对称尺寸转向会按新朝向的奇偶重新锚定半格。 |
| 占用 | 轴对齐盒重叠检查；只共面不算占用（吸附块之间本身留 10 cm 间隙）。这是对 Unity `OverlapBox` 的明确化，避免贴面误判。 |
| 撤销 | 创建、删除、旋转、移动四种动作保存前后完整姿态与稳定实例 ID；撤销/重做同时还原格位与部件数，重做栈在新动作时清空。 |
| 校验 | 同一单位只允许一个驾驶舱，最后一个驾驶舱不可删除；未知部件与重叠放置被拒绝且不改状态。 |
| 导出 | 会话可导出为 v1 构型并由 `FDesignStore` 存读，实例 ID 稳定，便于 B02 与编辑器互通。 |
| 未覆盖 | Ghost 预览、建造距离、连接点对齐放置、材质与存档目标切换、建筑与机库规则。 |

## D-16 生产刚体装配与断裂计划（2026-12-03）

`BTBRuntime/Assembly` 把构型解析成物理装配：每个部件的碰撞盒、质量、耐久、质心、转动惯量、局部包围盒，以及驾驶舱与悬浮控制器索引。断裂计划按连接图求连通分量，驾驶舱所在组保留单位位姿，其余组成为碎片并携带质量与质心；驾驶舱已毁时保留最大分组（同质量取最小根索引）。

| 决策 | 内容 |
|---|---|
| 盒代理 | 使用目录导出的 BoxCollider 尺寸与中心；`FBlockGraph` 也改为读取同一字段，保证连接与装配不出现两套尺寸。 |
| 惯量 | 以均匀长方体解析计算并做平行轴移项，单位 kg·cm²。UE Chaos 会按形状与质量覆盖自行计算，解析值用于校验、断裂与调试，不作为刚体覆盖值写入。 |
| 失败 | 未知部件、缺失盒代理、非正质量/耐久、多个驾驶舱都拒绝整次装配并保留调用方旧数据。 |
| 碎片 | 计划只描述部件集合、质量与质心；世界侧负责新建刚体、继承质心速度（`v + ω×r`）与角速度。 |
| 未覆盖 | 地基合并（建筑）、爆炸保护继承、碎片生命周期与网络同步。 |

## D-17 推进控制油门与制动迟滞（2026-12-03）

`FlightPropulsionControl` 已移植为 `BTB::Flight::FPropulsionControl`：参考速度转成朝向与油门，含制动迟滞（超速 75 cm/s 进入、20 cm/s 退出）、转向判定（25° 进入、8° 退出）、阻尼前馈与 0.08 s 能力缓存。阈值按 1 m/s = 100 cm/s 换算。

| 决策 | 内容 |
|---|---|
| 能力查询 | 调用方传入 `TFunctionRef`，内部用 `FThrustModel` 计算；缓存按方向点积 0.995 与时间双重失效。 |
| 制动 | 制动加速度至少 10 cm/s²；制动时油门直接取请求值，不走响应斜坡。 |
| 偏差 | Unity 的阻尼前馈按 PhysX 的 `v ×= 1/(1+d·dt)` 拟合；UE Chaos 阻尼公式不同，载具集成时用同一稳态速度复测，再决定是否保留该项。 |
| 未覆盖 | 玩家输入映射、悬停/巡航模式切换、AI 航迹闭环。 |

## D-18 固定 BTB 计数器通道（2026-12-03）

P1 工具链要求 Insights 通道可跑。`BTB::Diag::FStatChannel` 维护固定计数器集合，名称以 `BTB.` 开头（舰数、活动/睡眠/静态、步数、丢弃毫秒、供电重建、悬浮单位、碎片数），提供本地快照、确定性 CSV 与 `TRACE_INT_VALUE` / `TRACE_FLOAT_VALUE` 上报。

| 决策 | 内容 |
|---|---|
| 名称 | 枚举顺序即 CSV 行序；名称是仪表盘契约，只追加不改名。 |
| 上报 | 引擎宏要求字面量名称，因此 `Emit()` 用 switch 逐项上报，避免运行时拼名导致通道里出现重复计数器。 |
| 写入时机 | 世界子系统在每 10 帧审计点发布一次，稳态每帧开销为一次数组写。 |
| 实测 | `-trace=cpu,counters` 采到的 trace 中可检出全部 9 个 `BTB.*` 名称（见装配归档），通道在运行时生效。 |
| 未覆盖 | 编辑器仪表盘、图表定义、自动化基线的趋势回归（`trend.mjs` 仍只读 P0 JSON）。 |

## D-19 §5.5 原生路径选择与 A/B 记录（2026-12-03）

P0 已有 40 舰四条原生路径的实测：变换更新 p95 ≤0.666 ms，GPU p95 3.8–5.0 ms，单帧尖峰与本探针的实例上传无相关性（见 D-07）。据此决定 P1 不引入自定义 Compute/GPU 路径，继续使用 ISM/HISM 原生路径，把预算留给 P2 的簇重建对照。

| 项目 | 结论 |
|---|---|
| 触发条件 | 原生路径超预算，且归因确认瓶颈在实例更新或提交，才进入 A/B。 |
| 现状 | 变换更新与 GPU 均在预算内；40 舰最大帧尖峰归因于未覆盖的渲染/RHI/系统调度。 |
| 反转条件 | 满编交火或大舰内容后 P95 超 16.67 ms，且 Insights 抓到实例更新/提交为热点；或簇重建使原生路径收益低于自定义路径。 |
| 曲线 | 2/10/20/40 舰各 3 次 DX12 打包采样（[归档](Results/2026-12-03-curve/index.md)）：实例更新 p95 0.023→0.139 ms（5.8×），GPU 5.93→7.53 ms（1.26×）。 |
| 环境偏差 | 本会话帧间隔被 60 Hz 虚拟显示器压在 16.5 ms；用 P0 旧包复跑同一组数字，确认是显示状态而非代码。绝对门槛需恢复 P0 显示配置后重跑。 |
| 待补 | Present 间隔（ETW/PresentMon 权限）；恢复显示刷新率后的绝对帧时。 |

## D-20 Siege/天气调度核心（2026-12-03）

纲领 §2.5 的第 6 步要求 Siege/天气。两者的完整场景属 P3，本轮先移植**不依赖角色与 UI 的调度核心**，与损伤、飞行在 P1 的处理方式一致。

| 决策 | 内容 |
|---|---|
| 天气 | `FWeatherDirector` 复现 `WeatherEventDirector`：探索波次间隔 90 s、事件概率 0.4、预警 15 s、流星 40 s、龙卷 60 s；预警期只倒计时，事件开始后才生成请求。流星按 0.3 s 间隔生成，且剩余时间不足 1.7 s 时不再生成。 |
| 流星参数 | 半径 42 m、水平速度 36 m/s、发射高度 85 m、下落速度 85/1.7 m/s、尺寸 1.6–3.8、质量 = 尺寸 × 65 kg、角速度 2 rad/s、寿命 7 s。距离与速度按 UE 厘米换算，方向按轴置换 (16,0,9)→(9,16,0)。 |
| 随机 | 时序与条件逐项对齐；随机流用 `FRandomStream`，与 Unity 的 `System.Random` 序列不同，因此同种子不会得到同一事件/同位流星。跨引擎对照比时序和条件，不比具体随机结果。 |
| 攻城 | `FPhaseClock` 复现 `SiegePhaseClock`：准备期不占战斗时限、战斗 180 s、返航 60 s、逐舰停滞 15 s、位移阈值 2 m。阶段切换重置剩余时间与逐舰记录；返航超时以 `ShipId=INDEX_NONE` 上报，停滞按舰上报。 |
| 边界 | 核心不持有 Actor、舰队或 UI；生成请求与失败列表由世界侧消费。 |
| 未覆盖 | 龙卷本体与视觉、流星实例化、波次导演、舰队部署/返航、MeridianSiegeTest 场景、Unity 运行时对照。 |

## D-21 M10/M11 簇重建对照与原生路径决策（2026-12-03）

P2 要求“根据簇重建与原生路径对照决定是否启用 M10/M11”。本轮实现 `BTB::Render::FClusterBuilder`（8³ 簇 + 按材质贪心共面合并）与 `FClusterDirtyQueue`（去重、FIFO、单帧预算），并用 Finch 95 部件构型做数据侧对照。

| 项 | 实测 |
|---|---:|
| 占用格 | 592 |
| 簇数/舰 | 16 |
| 三角面/舰 | 856 |
| 逐块三角面/舰 | 7,104 |
| 三角面降幅 | 88.0% |
| 构建耗时 | 0.797 ms |
| 20 舰投影 | 320 簇 / 17,120 三角面 |

决策：**本轮不启用簇网格渲染，保留原生 ISM/HISM**。20 舰满编三次 60 s 采样 P95 10.666–10.724 ms、GPU 4.75–4.78 ms，均未触发“实例更新/提交是瓶颈”的 §5.5 条件；簇网格的收益不足以抵消材质/裁剪/重建复杂度。M10 目标与 70% 降幅已通过，数据保留为 P3 触发预案。

反转条件：20 舰 P95 >12.00 ms、40 舰 P95 >16.67 ms、draw call >400，或 Insights 证明瓶颈在实例更新/提交，才进入簇网格 A/B；A/B 必须同时验证阴影、裁剪和损伤边界。数据与命令见 [P2 验收归档](Results/2026-12-03-p2/index.md#3-m10m11-簇重建对照与决策)。

## D-22 P2 UI 采用 C++ UMG ViewModel/路由/样式（2026-12-03）

P2 要求“UI 架构定稿（ViewModel/路由/样式）+ 关键界面升级”。选择 **C++ 构造的 UMG 控件 + UObject ViewModel + GameInstance 路由子系统**，不先制作 Blueprint 资产：

| 项 | 决策 |
|---|---|
| ViewModel | `UBTBViewModel` 播发变更；`UBTBHudViewModel` 只接收 `FBTBHudSnapshot` 并输出文本/百分比，不访问世界 |
| 路由 | `UBTBRouterSubsystem` + 纯逻辑 `FScreenStack`，MainMenu/Gameplay/Pause 以栈管理；暂停返回不重建任务 |
| 样式 | `UBTBUISettings : UDeveloperSettings`（Config=Game, DefaultConfig）驱动颜色与字号，Project Settings 可改 |
| 控件 | `UBTBHudWidget`、`UBTBMainMenuWidget` 在 `RebuildWidget` 中构造 Canvas/Border/Text/ProgressBar/ComboBox/Button；无需 .uasset |
| 菜单 | 扫描 `Docs/Migration/Fixtures/*.design.json` 与 `Saved/BTBBench/*.design.json`；画质预设写入 `GameUserSettings` 并 `ApplySettings` |
| 取舍 | C++ 控件保证可测试、可回滚、无资产依赖；代价是美术迭代需要后续 UMG 资产化 |

HUD 的 Canvas 版本保留为历史代码但不再挂载（`HUDClass=AHUD`），避免 Canvas/UMG 双份显示。

## D-23 音频总线与合成 SFX（2026-12-03）

新增 `BTBAudio` 模块。Unity 版没有音频资产，因此 P2 先建立可验收的架构而非导入来源不明素材：

| 项 | 决策 |
|---|---|
| 总线 | Master/SFX/UI/Music/Ambience/Voice 六条 `USoundSubmix`，子总线动态连接到 Master |
| 限流 | `FVoiceLimiter` 默认炮塔 8、爆炸 4、命中 12、UI 4、音乐 2、氛围 3、Voice 4，总 64；按优先级抢占，超额转虚拟态 |
| 混音 | `FCombatMixer` 由 `CombatIntensity` 压低音乐/氛围并提高 SFX 压缩；总线增益写入 Submix |
| SFX | 64 槽 `UBTBSynthWave` 池，48 kHz 单声道，5 种确定性合成波形（D-38 增至 9 种）；不引入外部音频资产 |
| 预算 | P2 只验证可用与限流；P3 按 ≤1.5 ms / ≤64 voice / 稳态丢弃 <5% 验收，正式资产须登记 `AssetManifest.csv` |

## D-24 统一输入帧与运行时断裂语义（2026-12-03）

| 项 | 决策 |
|---|---|
| 输入 | `FInputFrame`（8 字节）是玩家、AI、回放唯一命令入口；`ABTBVehicle::ApplyInputFrame` 解析移动/升降/刹车/开火边沿。悬停是边沿量，避免“按住”反复切换 |
| 结构 | 玩家控制器逐帧组帧；`FFleetPilot` 产出同结构；回放后续按输入流喂入，不再出现第二套命令 API |
| 断裂 | `FFracturePlan` 保留驾驶舱组；碎片用 `FShipBody::Subset` 重编号，`ABTBFragment` 继承源位姿、质心线速度 `v + ω×r` 与角速度；保留体用 `InitializeSubset` 缩体重建，并重新注册供电/悬浮绑定 |
| 碰撞 | Chaos `OnComponentHit` → 最近存活部件 → `FContactPoint` → `FContactDamageResolver` 分摊 → 耐久；保留 `-BTBCollisionSmoke` 作为真实事件证据 |
| 边界 | 碎片生命周期有限；未实现供电跨碎片继承、碎片间损伤、网络同步（P3+） |

## D-25 编辑器 PIE 退出断言：运行时 Submix 的 Outer 与 Root（2026-12-03）

现象：在 UE 编辑器中结束 PIE 时稳定触发 `Assertion failed: !IsRooted()`（`UObjectBaseUtility.h:209`，`MarkAsGarbage`）。

根因：`BTBAudio` 在 GameInstance 子系统内创建运行时 `USoundSubmix`。音频设备注册 Submix 时会 `IncrementLoadRefCount()` 并 `AddToRoot()`；PIE 清理在 `PlayLevel.cpp` 中遍历 GameInstance 的所有子对象并调用 `MarkAsGarbage()`，对仍处于 Root Set 的 Submix 触发断言。

| 项 | 决策 |
|---|---|
| Outer | 运行时 Submix 改挂 `GetTransientPackage()`，不再位于 PIE GameInstance 的对象树中 |
| 总线连接 | 使用 `SetParentSubmix(Master, false)` 直接建立父子关系；不在子系统初始化阶段依赖尚未创建的 AudioDevice 做 `DynamicConnect` |
| 生命周期 | `Deinitialize` 中若 Submix 仍处于 Root Set 则 `RemoveFromRoot()`，让下一次 PIE/GC 回收 |
| 回归 | 新增 `MigrationEditor.PIEExit`：真实 PIE 启动 → 2 s → 扫描 GameInstance 下 rooted 对象 → 请求结束 PIE；要求 rooted 数 = 0、PIE 正常结束、无崩溃 |
| 边界 | 不改变 P3 的音频预算/池化；每次 SFX 仍创建一个 procedural wave，P3 再池化 |

## D-26 P3 规则核心与机库部署口径（2026-12-03）

P3 先落可自动化的规则核心，再接场景与表现。四套核心放在 `BTBRuntime`，世界层（`BuiltToBreak`）持有 Actor、关卡与生成，核心只消费快照并发布请求。

| 项 | 决策 |
|---|---|
| 分层 | `FSiegeMatch`/`FWaveDirector`/`FHangarRules`/`FGameModeFlow` 不依赖 UWorld；世界层回填 `FAttackerSnapshot`、执行生成/销毁、加载关卡 |
| 随机 | 用 `FRandomStream(SpawnSeed=14741)` 取代 `System.Random`。两者序列不同，因此跨引擎对照只比时序/数量/奖励，不逐值比较随机数 |
| 结算 | 击毁即时发奖；开启返航结算后改为待结，`CompleteReturn` 只入账一次；清波奖励跟随同一规则 |
| 孤舱退场 | 仅“有船体、只剩驾驶舱、无推进/武器”的敌舰，2 Hz 扫描、2 m 位移窗口、12 s 超时；`0` 关闭。核心发布 `bStranded` 的零奖励 `FAttackerResolution` 供世界销毁 Actor；Unity 的 HUD 击杀横幅不触发，保持一致 |
| 失能清波 | 来袭者与友舰都无可用推进/武器并持续 `disabledGrace`（默认 5 s）后整波无奖励释放；友舰恢复能力则重置窗口 |
| 机库轴 | `FHangarSize` 保留 Unity 的 width/height/depth 语义；UE 设计网格是 `(X=depth, Y=width, Z=height)`，只经 `FromDesignGrid`/`ToDesignGrid` 转换，禁止在调用点手换轴 |
| 外壳费用 | 瓦片数 × 4 × 金属单价（`BlockMaterialCatalog` metal `coinsPerCell`=5）+ authored 外表面积 × 每平方米装配费；数量上限按 `HangarLimits` 钳制 1–6 |
| 净空 | 用 `FShipBody::BoundsCm`（碰撞代理，1 m 方块按 90 cm）而非网格尺寸：Finch 17.9×7.4×17.9 m，可进 Meridian 重库（20×10×30 内空），不可进升库（12×8×16） |
| 部署顺序 | 选槽只做校验与定位，不改金币与编成；世界层生成成功后再 `TrySpend`，失败保持余额与编成（与 `SiegeFleet.DeployAt` 顺序一致） |
| 模式流 | 把 `GameModeController` 的协程拆成显式通知：`Select` → `NotifyLoadSucceeded/Failed` → `Returning` → `NotifyReturnFinished`；探索返回委托世界 play-end，`NotifyExplorationEnded` 才进入返航；单场景计数 0/1 由核心断言 |
| 夹具 | 新增 `Fixtures/MeridianHangars.json`，从 Unity `MeridianAirworks.json` 的 4 个 `Hangars/Hangar` 方块提取尺寸与入口，作为净空与泊位样板 |
| 边界 | 本轮不含 Meridian 场景、舰队生成/返航飞行、机库外壳实例化、Additive 关卡加载、40 舰/音频/M9/Soak |

验证：`./Tools/CI/verify.ps1` 42/42 `BTB.*` 成功；证据见 [P3 规则核心归档](Results/2026-12-03-p3-rules/index.md)。

## D-27 P3 运行时攻城场景（2026-12-03）

`ABTBSiegeStage` + `ABTBSiegeGameMode` 把本轮的纯规则接进真实世界，先用灰盒验证“部署→波次→返航→判负”的时序，再补正式基地资产。

| 项 | 决策 |
|---|---|
| 宿主 | 场景逻辑在 `ABTBSiegeStage` Actor，环境/镜头/冒烟状态机在 `ABTBSiegeGameMode`；沿用 bench 的地图 URL 覆盖 `?game=/Script/BuiltToBreak.BTBSiegeGameMode`，不新增关卡资源 |
| 基地 | 按 `MeridianHangars.json` 放 4 个泊位地板与 8×8×8 m 核心立方体；不生成机库外壳、滑门或建筑模块，避免把未完成的 B03 世界建筑伪装成已验收 |
| 部署 | `FindDeploymentSlot` 选槽 → `GetHangarDockTransform` 落位 → 生成 → `TrySpend`；实测重库 0/2 成功、升库 1/3 以净空拒绝且余额不变，单价 95×5=475 |
| 敌舰 | 真实 `ABTBVehicle` + 悬浮 + `FFleetPilot` 追踪核心；击毁走 `ApplyWeaponHit`→耐久→驾驶舱销毁的真实路径，冒烟不做调试删 Actor |
| 核心伤害 | 敌舰在 90 m 内每 2 s 对核心造成 600 伤害的简化模型，不是炮塔弹道；核心血量归零 → `LoseBase`、清空来袭者、`Defeat` |
| 返航 | 清波进入 `Returning` 后 2 s `CompleteReturn` 入账，验证待结与单次结算；Unity 的返航飞行航线与停靠留到下一批 |
| 冒烟断言 | 4 机库/2 可用、2 部署、升库拒绝不改余额、2 艘来袭、真实击毁、待结不变、结算 2,640、只结算一次、第 2 波、核心归零判负；报告 `Saved/BTBSiege/siege-smoke.json` 并归档到 Results |
| 确定性 | 固定 `SpawnSeed=14741`，但真实 Chaos 位置不逐值断言；冒烟只断言数量、金币、阶段与时序 |
| 运行约束 | 交互式编辑器占用 Live Coding 时 UBT 拒绝编译；运行脚本前需关闭编辑器，或用 `-NoHotReloadFromIDE` 但仍可能遇到 DLL 占用。本轮构建前关闭了 20:06 打开的编辑器（无未保存地图） |

## D-28 P3 回收、Bot 与世界核心（2026-12-03）

P3 剩余四行 R01/R02/W01/W02 先按“纯核心 + 世界接线 + 自动化”拆分。回收与 Bot 已接到可玩攻城场景；世界流送目前只到核心与自动化，探索场景留到下一批。

| 项 | 决策 |
|---|---|
| 分层 | 货舱、残骸转换、返航写盘、Bot 导航、采集任务、体素/编辑/列流送/边防护卫全部在 `BTBRuntime`，世界层只持有 Actor 和副作用 |
| 货舱 | 类型/容量/预订/供电与源一致；`CanReceive` 无视供电（预订先于供电），`Store` 才检查供电；特殊部件逐件保存 |
| 设计兼容 | `FDesignPart::Cargo` 为可选类型化数组；Unity JsonUtility 的数字 kind 与名称均可读；无 `kind` 的旧数组按不透明字段原样保留。空数组视为“显式清空”，确保死亡返航能写回 `[]` |
| 目录 | 新增 `CargoHold`/`CoinHold`/`CollectionBotContainer`，由 `export-design-parts.mjs` 从 pinned prefab 导出，不手填连接/功率/碰撞 |
| 夹具 | `SalvageFinch.design.json` 用同尺寸方块替换：2×2×2 → CargoHold、1×1×1 → CoinHold、Rack → CollectionBotContainer；95 部件、质量/耐久/碰撞不变 |
| 残骸随机 | 固定 `FRandomStream(14741)`；先特殊（仅列表内路径、8%）、未命中再金币（30%）；非敌方或已转换不掷骰 |
| 返航写盘 | 目标文件必须已存在；读/解析失败映射缺失/损坏，写失败映射可操作原因；先写临时文件，再生成 `.cargo.bak`，最后 `MoveFileExW` 原子替换；任一步失败保留原文件并删临时文件 |
| Bot 单位 | 策略常量按 1 m = 100 cm 换算：加速度 4800 cm/s²、预测 1500 cm、停靠 300 cm/s、8 cm/8°；移动母舰捕获距离用相对速度放大 |
| 采集机 | 灰盒 Actor 执行核心命令；`CollectionBotContainer` 部件生成 1 台；`CargoHold`/`CoinHold`/`TechnologyHold` 映射到三类货舱；供电节点按设计顺序计数 |
| 返航等待 | 返航在 3 s 宽限后仍要求所有采集机停靠无任务、且附近 60 m 内没有可收特殊部件；否则结算会抢在下一轮扫描前丢货 |
| 世界核心 | 体素生成/编辑指纹、列环序流送、会话内保留卸载列、玩家边防护卫；编辑恢复做版本/种子/尺寸/基线/重复/越界校验 |
| 边界 | 采集机无避障与维修 Bot；据点/建筑残骸、货舱 UI、Unity 运行时对照未做；W01/W02 的可玩场景与区域 Actor 未接；40 舰/音频/M9/Soak 仍未做 |

验证：`BTB.*` 52/52 Success；回收冒烟 `passed=true`（2 特殊部件、84 金币、2 次交付、二次写盘不翻倍）。证据见 [P3 回收归档](Results/2026-12-03-p3-salvage/index.md)。

## D-29 可玩探索世界：轴序、流送网格与地形编辑（2026-12-03）

W01/W02 从核心推进到可玩场景：`ABTBWorldStage` 持有流送会话和列 Actor，`ABTBWorldGameMode` 生成玩家与光照，`ABTBWorldPlayerController` 复用统一输入帧并处理编辑。场景入口沿用 `L_FinchPreview?game=/Script/BuiltToBreak.BTBWorldGameMode`，不新增二进制地图。

| 项 | 决策 |
|---|---|
| 轴序 | 世界核心从 Unity 的 X/Z 水平、Y 高度改为 UE 的 X/Y 水平、Z 高度。体素索引、噪声、列坐标、边防护卫和测试同步改写；越界/流送测试全部在新轴序下通过 |
| 网格 | 每列生成高度场地表：逐格顶面 + 与四邻高度差形成的侧面；`ProceduralMeshComponent` 开启 `bCreateCollision`、复杂碰撞、WorldStatic。列 mesh 只在加载或编辑时重建 |
| 接缝 | 高度缓存多取一圈邻格，列边界使用相邻列数据，避免列与列之间出现空隙；编辑后重建本列与四邻列 |
| 背面 | 体素侧面从不同相机方向都可能可见，单绕序会在部分角度露出天空；侧面同时写入正反两种绕序，可见副本仍使用朝外法线 |
| 流送 | 开场同步装载 49 列（半径 3）后再生成玩家，保证出生点有碰撞；运行期每帧由 `FRegionStreaming::LoadNext` 装载一列、卸载超出 5 列的列，`ColumnActors` 随加载/卸载创建/销毁，会话数据保留 |
| 守卫 | `ABTBWorldGameMode` 每帧用 `FPlayerStreamingGuard` 推进焦点：目标区域未加载时冻结刚体在最后安全位姿，加载完成后传送并恢复速度；这也覆盖测试中的瞬移 |
| 编辑 | `Z` 挖、`X` 填：控制器沿视线向下 trace 到地形，`EditTerrainAt` 对 3×3 单元取地表并改一格，标记本列与四邻列重建；会话内卸载/重载保留编辑，离开会话即丢弃 |
| 光照 | 场景无光照资产时动态生成 SkyAtmosphere、方向光与实时 SkyLight；地形用 `BasicShapeMaterial` 的 Color 参数着色，保持灰盒可读性 |
| 冒烟 | `-BTBWorldSmoke`：初始 49 列 → 东移 8 列（旧列卸载、新列装载）→ 挖一格 → 西移 8 列卸载 → 返回；断言编辑值、列 Actor 回归、`generatedColumns` 不增加，并输出报告 |
| 边界 | 建筑/敌人/据点装载、磁盘持久化、正式地形材质与 Unity 运行时对照未做；地形是高度场，不支持洞穴/悬垂；编辑只改表层单元 |

验证：`BTB.*` 52/52 Success；世界冒烟 `passed=true`（49 列、编辑 1→0 并在卸载重载后保留，编辑列 generation serial 不变）。证据见 [P3 世界归档](Results/2026-12-03-p3-world/index.md)。

## D-30 天气场景：强制事件、流星物理与龙卷风力（2026-12-03）

T01 的调度核心已在 P1/P3 规则阶段完成。本轮把它接到可玩探索世界，并新增脚本可控的强制事件。

| 项 | 决策 |
|---|---|
| 强制事件 | `FWeatherDirector::BeginEvent(Event, Now)` 绕过概率掷骰但沿用预警、时长、下一颗流星时间与龙卷单次生成规则；`BeginWave` 掷骰后调用同一入口，原有测试不变 |
| 所有权 | `ABTBWorldGameMode` 持有 `FWeatherDirector`、流星数组与龙卷指针；正常模式用 `TickExploration` 按 90 s 波次推进，冒烟用 `Tick` 手动推进 |
| 流星 | `ABTBMeteor` 用引擎球体、`BasicShapeMaterial` 橙色、按 spawn 的缩放/质量/线速度/角速度初始化；物理模拟、命中后 0.1 s 销毁、最长 7 s 自动销毁 |
| 龙卷 | `ABTBTornado` 用缩放圆柱、自转；在 40 m 内对玩家 hull 施加切向与上升力，力度随距离衰减；事件结束由世界层销毁 |
| 预警 | 正的 `WarningSeconds` 显示屏幕倒计时，0 表示事件进行中，`INDEX_NONE` 清空；世界冒烟记录到 1 s |
| 冒烟 | `-BTBWeatherSmoke` 先强制流星（1 s 预警、2 s 事件、0.3→0.1 s 间隔、0.8 s 寿命），再强制龙卷（1 s 预警、2 s 事件），断言生成、峰值、预警、结束清理 |
| 边界 | 陨石不结算伤害、不破坏方块；龙卷只有简单力和灰盒外观；没有正式 Niagara/音效；未与 Unity 运行时逐项对照 |

验证：`BTB.*` 52/52 Success；天气冒烟 `passed=true`（8 颗流星、峰值 4、龙卷生成、预警观察、事件结束）。证据见 [P3 天气归档](Results/2026-12-03-p3-weather/index.md)。

## D-31 双模式切换：释放探索世界并用关卡实例装载攻城（2026-12-03）

X01 的规则核心已在 P3 规则阶段完成。本轮把 `EnterSiege`/`ExitSiege` 接到可玩世界，采用“返回 → 选择 → 加载/卸载”的显式流程，而不是同时保留两个 GameMode。

| 项 | 决策 |
|---|---|
| 流程 | 探索 → `RequestReturn`（EndExploration）→ `NotifyExplorationEnded` → 释放探索 → `NotifyReturnFinished` → Choosing → `Select(Siege)` → Loading；退出反向执行 |
| 释放 | 进入攻城前销毁探索 Stage（连带列 Actor）、玩家 Finch、流星/龙卷与动态天空/太阳/SkyLight，重置边防护卫与天气；旧 Stage/Player 用弱引用记录，供冒烟验证已释放 |
| 攻城关卡 | `ULevelStreamingDynamic::LoadLevelInstance` 装载 `/Game/BTB/Maps/L_MeridianSiege` 为实例关卡，名字带递增序号；不新增二进制地图 |
| Stage 就绪 | 关卡实例的 `OnLevelLoaded` 可能早于 Actor 注册；世界层在 Loading 期间逐帧查找 `ABTBSiegeStage` 并重试 `InitializeStage`，成功后 `NotifyLoadSucceeded` 并切到 `SiegeOverview` 相机 |
| 返回 | `RequestReturn` → `SetShouldBeLoaded(false)`/`SetShouldBeVisible(false)` → `OnLevelUnloaded` → 重建探索世界（含 49 列地形、玩家、光照）→ 重新 Selecting/Exploring |
| 输入 | 探索控制器 M/N 手动切换；攻城时玩家载具为空，控制器移动/编辑逻辑自然停用 |
| 冒烟 | `-BTBModeSmoke`：检查起始 Exploring → Siege 时探索 Stage 无效、攻城 Stage 有效、单模式场景=1 → 退出 → Exploring 时新世界有效、旧弱引用失效、流送层为空 |
| 边界 | 共享服务/存档交接、攻城中的玩家自由驾驶与返航、Unity 运行时对照未做；加载失败会停在 Failed，不会自动恢复探索 |

验证：`BTB.*` 52/52 Success；模式冒烟 `passed=true`（Exploring↔Siege、旧场景释放、单模式场景）。证据见 [P3 模式归档](Results/2026-12-03-p3-mode/index.md)。

## D-32 P3 性能、长稳与音频工具（2026-12-03）

P3 的 40 舰、长稳和音频门禁需要可复现的夹具与趋势工具。本轮把 `BTBFleetEngagementGameMode` 扩成 L1/Soak 夹具，并新增音频审计与 CI 入口。

| 项 | 决策 |
|---|---|
| L1 | `-BTBL1` 固定 §13.1 相机 `(-15500,0,10400)→(0,0,2000)`、P95 16.67 ms，并校验舰数/炮塔数、单帧 33 ms、尾部帧 <0.5%、显存 ≤6.5 GB；舰数按 `BTBShips` 推导，允许同配置跑 20 舰做边际成本 |
| 抖动 | 采样前 `ForceGarbageCollection(true)` 并 `PauseGarbageCollection()`，避免 GC 尖峰污染尾部；使用 `-RenderOffscreen -nosound` 降低窗口合成/音频设备噪声。这是夹具行为，不改变游戏运行策略 |
| 结果 | 40 舰 3×60 s：P95 6.425–7.404 ms、P99 7.198–8.347 ms、max 29.030–30.312 ms、尾部 0.008–0.019%、显存 560.8–629.6 MB；20→40 边际 0.057 ms/舰 |
| Soak | `-BTBSoak` 允许 900 s、耐久 ×10000；`run-p3-soak.ps1` 采样 `BTBMemProbe`，剔除加载/退出样本，检查物理/显存/对象增长并写 `soak.json`；15 分钟运行显存 +69.6 MB 后稳定、对象 0 增长 |
| 音频 | `BTBAudioAudit` 以 160/160/4 事件率驱动 60 s；`FVoiceLimiter` 分离虚拟化/抢占/硬丢弃，音频子系统默认关闭审计，开启后记录 voice/虚拟峰值、清权、`PlaySfx` 提交耗时 |
| 音频边界 | 60 s：19,437 请求、voice 峰值 24、虚拟峰值 871、硬丢弃 0%、提交 max 0.657 ms；**音频渲染线程耗时仍未直接采样**，是 P3 音频门禁剩余项 |
| 趋势/CI | `trend-l1.mjs` 对比基线汇总（P95/P99/max/VRAM，>10% 退出 2）；`.github/workflows/ue-perf.yml` 手动/每周运行 L1 与 15 min soak，上传产物 |
| 边界 | 离屏帧时不能直接等同窗口 Present；断裂突发场景、M9 统计模式、音频渲染线程采样未完成；灰盒资产会改变绝对帧时 |

验证：`BTB.*` 52/52；L1 3/3、Soak、AudioAudit 均 `passed=true`。证据见 [L1](Results/2026-12-03-p3-l1/index.md)、[Soak](Results/2026-12-03-p3-soak/index.md)、[音频](Results/2026-12-03-p3-audio/index.md)。

## D-33 断裂突发夹具（2026-12-03）

P3 要求独立断裂突发场景，记录固定数量同时断裂的当帧耗时、逻辑一致性和积压。本轮新增 `ABTBFractureBurstGameMode`。

| 项 | 决策 |
|---|---|
| 规模 | 16 艘 Finch（95 部件/舰）；每舰用连接图寻找一个会分裂的关节部件，致命伤害后同帧调用生产 `FractureDestroyedParts` |
| 物理 | Chaos 复合体，碎片继承质心线速度/角速度；保留体缩体重建，不伪造删除 Actor |
| 观测 | 当帧重建耗时、碎片数、保留部件数、`GUObjectArray` 前后计数与 2 s 后增量 |
| 判定 | 16/16 断裂、碎片/保留部件 >0、当帧 ≤33 ms、2 s 对象增量 ≤1,000 |
| 结果 | 299 碎片、1,316 保留部件、当帧 5.695 ms、2 s 对象增量 300，`passed=true` |
| CI | `run-p3-fracture.ps1` 加入 `ue-perf.yml`，产物随性能 workflow 上传 |
| 边界 | 固定 16 舰而非 40 舰满编中断裂；2 s 时碎片未全部到期；无 Unity 位姿/速度对照 |

验证：`BTB.*` 52/52；断裂突发 `passed=true`。证据见 [P3 断裂归档](Results/2026-12-03-p3-fracture/index.md)。

## D-34 M9 统计模式核心（2026-12-03）

M9 要求远端、离屏、无交互的舰队按期望值抽象，并在回场时按同一公式补算。本轮先落规则核心与一致性测试，世界层接线仍待真实远端舰队场景。

| 项 | 决策 |
|---|---|
| 启用 | 距离 > `EnterDistanceCm`（默认 600 m）且离屏且无交互；`bInteractive` 为真时一律不抽象 |
| 滞回 | `ExitDistanceCm`（默认 300 m）以下才恢复；450 m 仍保持抽象，避免边界抖动 |
| 模型 | 5 Hz 期望值推进：位置 `p += v·dt`、生命 `h = max(0, h − dps·dt)`；与 60 Hz 全步进共用 `IntegrateHealth` 公式 |
| 时间跳跃 | `AdvanceTimeSkip` 以 0.2 s 步长补算，最后不足一步按剩余时间积分；不发布中间可观测状态 |
| 确定性 | 无随机；同初始状态、同 delta、同 dps 的结果逐值一致 |
| 一致性 | 10 舰 10 s：位置误差 <1 cm、生命误差 <0.1；致死速率下生命为 0、存活部件清零 |
| 边界 | 世界层尚未把真实远端敌舰队切到统计模式；未抽象逐部件损伤分布、炮塔交互或资源消耗；没有 Unity 对照 |

验证：`BTB.*` 53/53，`BTB.Sim.FleetAbstraction` Success。证据见 [P3 M9 归档](Results/2026-12-03-p3-m9/index.md)。

## D-35 音频渲染线程采样（2026-12-04）

D-32 的音频审计只测了 game-thread 提交与 voice/丢弃，未覆盖音频渲染线程 ≤1.5 ms。本轮补上 OS 线程 CPU 采样。

| 项 | 决策 |
|---|---|
| 线程选择 | `CreateToolhelp32Snapshot` 枚举进程线程，`GetThreadDescription` 取名；优先 `AudioMixerRenderThread`，其次 `AudioDeviceThread`，拒绝 `Null` 与 `ServiceWatcher` |
| 计时 | `GetThreadTimes` 取 kernel+user，60 s 前后差值；回调数 = 时长 × 采样率 / `GetBufferLength()` |
| 结果 | 真实 WASAPI（Minifuse 2，48 kHz / 1024 帧）：音频线程 CPU 1.078 s、2,813 回调、**0.383 ms/回调**；voice 峰值 24、硬丢弃 0%、game-thread 提交最大 0.927 ms |
| 校验 | `run-p3-audio.ps1` 要求 `audioThreadMeasured=true`、线程名含 `Render`/`Device`、每回调 ≤1.5 ms；Null 设备会被拒绝 |
| 边界 | 是每回调平均 CPU，不是 P99；未覆盖单个回调尖峰、遮挡/混响变化；合成 SFX 无外部资产差异 |

验证：`BTB.*` 53/53；AudioAudit `passed=true`。证据见 [P3 音频归档](Results/2026-12-03-p3-audio/index.md)。

## D-36 ParityMatrix 覆盖率门禁（2026-12-04）

P3 要求 ParityMatrix 100%。本轮把它定义成可自动校验的“每行 UEStatus 已填写”，避免口头声明。

| 项 | 决策 |
|---|---|
| 口径 | 22 个数据行、每行 9 字段、`UEStatus` 非空；P3 行（B04/S01/R01/R02/W01/W02/X01/T01/A01）还必须含“已实现/通过/已接/覆盖/已测”之一 |
| 工具 | `parity-check.mjs` 用引号感知的 CSV 解析，输出 `Saved/BTBMigration/parity.json`；缺失/空状态/字段数错误退出码 2 |
| 结果 | 22/22 填写（100%）、9/9 P3 行含 UE 证据、0 空状态、0 字段错误，`passed=true` |
| CI | `ue-ci.yml` 在 build/test 后执行；PR 缺状态即失败 |
| 边界 | 覆盖门禁不等于每行都做过 Unity 运行时数值对照；B04/S01/U01/U02 等仍标注 Unity 对照待采样，作为证据强度限制保留 |

验证：`node Tools/Migration/parity-check.mjs` PASS。证据见 [P3 Parity 归档](Results/2026-12-03-p3-parity/index.md)。

## D-37 M9 探索世界巡逻队（2026-12-04）

M9 核心一致性已通过，但世界层没有真实远端舰队。本轮在探索世界加入可观察的远巡逻队，并把距离/离屏切换接到真实 Actor。

| 项 | 决策 |
|---|---|
| 生成 | `ABTBWorldStage::SpawnFarPatrol` 在出生点西侧 350 m 用 `EnsureSurfaceZAt` 生成 4 艘真实 Finch，关闭 tick/物理 |
| 模式 | 进入 300 m / 退出 150 m、5 Hz；远 + 离屏 + 无交互才抽象，低于退出距离或回到视野/交互即恢复 |
| 推进 | 抽象中按 0.2 s 步长积分位置（400 cm/s），每帧写回 Actor 位置；恢复时打开 tick/物理、重新请求悬浮 |
| 验证 | `-BTBM9Smoke`：4 舰、起始抽象、2 s 位移 801.9 cm、10 步、传送到 120 m 后恢复；`run-p3-m9.ps1` 校验并归档 |
| 结果 | `passed=true`；世界冒烟仍 49 列/编辑保留 |
| 边界 | 巡逻队不参与战斗，伤害/资源公式由 `BTB.Sim.FleetAbstraction` 对照；探索世界用 300/150 m，600/300 m 由核心测试覆盖 |

验证：`BTB.*` 53/53；M9 world `passed=true`。证据见 [P3 M9 世界归档](Results/2026-12-03-p3-m9-world/index.md)。

## D-38 建造工坊与四类目标（2026-12-04）

Unity `BuildManager` / `SaveManager` 的建造流程原本依赖 Main 场景的相机、面板单例和逐帧加载器。本轮把它拆成独立工坊地图、纯 C++ 核心和 Actor 表现层，便于当前 UE 架构复用与自动化。

| 项 | 决策 |
|---|---|
| 分层 | `FBuildWorkshop` / `FBuildLibrary` / `FBuildSession` 不依赖 Actor；`ABTBBuildStage` / `ABTBBuildPlayerController` / `ABTBBuildGameMode` 负责渲染、输入、UI 和音效 |
| 目录 | `Saved/BTB/Workshop` 下 `Designs/EnemyDesigns/BuildingDesigns/BaseDesigns`，后缀 `.design.json`；空构型写 v1 占位 |
| 目标切换 | 每类记住最近名称；缺失 Player/Enemy 创建空文件，结构缺失打开空编辑器不落盘；加载失败不替换当前构型 |
| 编辑 | Place/Delete/Move/Rotate 都先做非变更校验；单驾驶舱；结构禁驾驶舱；每次成功编辑自动写盘 |
| Ghost | 命中块时按面法线+包络半宽吸附，否则地面半格；范围 15 m、结构 30 m；连接器精确配对和自动朝向后续补 |
| UI | C++ UMG 页签/库 CRUD/部件/工具/统计/动作计数/DrawDebug；行按钮用 `UBTBBuildEntryButton` 携带 payload |
| DrawDebug | 网格、范围环、占用盒、连接点法线、选中轴、Ghost 合法性、拒绝原因；统计留在 HUD 防止覆盖 |
| 音效/特效 | 新增 `BuildPlace/BuildDelete/BuildRotate/BuildError`；放置/删除/移动/旋转触发线框脉冲和地面环 |
| 地图 | `BTBBakeWorkshop` 生成 `L_BuildWorkshop`；主菜单 BUILD WORKSHOP 进入，Esc 回 `L_FinchPreview` |
| 结果 | `BTB.*` 55/55；`-BTBBuildSmoke` passed（Design 2 / Enemy 1 / Building 1 / Base 1、驾驶舱拒绝、往返、UI、Ghost）；渲染截图在 `LocalArtifacts/BuildWorkshop/workshop.png` |
| 边界 | 鼠标轴拖拽、连接器配对/自动朝向、foundation/outpost 持久化、正式美术与 Unity 运行时对照未做 |

验证：`Automation RunTests BTB` 55/55 Success；`./Tools/Migration/run-build-workshop.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render` passed。证据见 [建造工坊归档](Results/2026-12-04-build-workshop/index.md)。
## D-33 L1 证据目录与尾部峰值记录（2026-12-04）

L1 脚本改为每次运行使用独立输出目录，并在汇总中记录 checkout revision、Editor 退出码、样本完整性和门槛结果；采样数组按 480 Hz 预留容量，减少验收器自身扩容对帧间隔的干扰。2026-12-04 当前 checkout 的三轮复测 P95 为 10.127–13.209 ms、显存 559–564 MB、开火/命中有效，但 33 ms 尾部门槛出现 34.376–36.078 ms 偶发峰值，故该轮不能宣称 L1 通过。补充单轮复测仍出现 60.449 ms 峰值、0.976% 尾部帧，进一步说明当前机器/编辑器环境不能作为稳定 L1 门禁证据。该问题连续两条独立路线（禁用光追、预留采样数组）均未消除，保留原始 JSON/日志供后续在打包或固定性能环境定位，不调整性能预算。

追加 trace 复现 `Saved/BTBBench/L1-trace-142204/` 显示慢帧期间 `ConditionalCollectGarbage`/`FRealtimeGC_PerformReachabilityAnalysis` 约 19 ms，RenderThread/GPU 同步等待；驾驶与炮塔阶段峰值均低于 2 ms。尝试 `-DisablePlugin=PythonScriptPlugin` 仍会挂载该 Editor 插件，单轮 max 36.288 ms、tail 0.00693，仍未通过且不能作为修复证据。

复测先确认普通命令行参数未覆盖设备配置优先级，随后改用 `-ForceDPCVars=gc.PauseGCTimeLimitSeconds=0`，并把生效值与结束时暂停状态写入报告。三轮正式复测全部通过：P95 10.628–12.715 ms、P99 13.990–14.156 ms、max 16.913–17.563 ms、tail 0.00023–0.00039、显存 559.4–561.5 MB，开火/命中有效。证据：`Saved/BTBBench/L1-effective-gc/`；GC 采样状态为 limit 0 且 paused。L1 通过结论仅适用于该固定 Editor 夹具和当前机器/RHI。

## D-39 C01-5 径向耐久伤害不启用（2026-12-06）

Unity `ExplosionDamageSession.ApplyTargets` 的唯一正式调用者是 `BlueprintStructureRegistry.DamageSphere`，而该函数在运行时没有调用者（仅 `Assets/Editor` 的基准/验证代码调用）。正式爆炸的可见范围效果是概率断边、冲量和地形坑，不直接扣邻近部件或建筑的耐久；UE 因此维持单目标 `FDamageModel::ApplyDamage`，不为爆炸添加半径扣血。

| 项 | 决策 |
|---|---|
| 默认行为 | 爆炸不扣邻近耐久，避免把 Unity 的编辑器专有路径当成正式玩法 |
| 后续入口 | 若产品确认启用，再按 `center/parts/radius/base/falloff` 实现，并单独验收半径边界、衰减与遮挡 |
| 记录 | Feature-Backlog C01-5 标记为按决定关闭；ParityMatrix C01 行同步 |

## D-40 M02 BattleAttract 不重建（2026-12-06）

Unity 的 `BattleAttract.unity` 是主菜单的纯展示背景：`BattleAttractStage` 用内置基地与四舰槽位跑 65 s 一轮的演出，炮塔伤害与射程被调低，阵亡/越界舰按槽位替换，不读玩家蓝图、不结算金币、不写存档；主菜单按钮 `battleAttract` 进入，Esc 退出（`MainMenuController`）。

UE 主菜单已经用 `BTBMenuDesignPreview` 展示当前选中构型的实时 3D 预览，攻城/探索的 AI 与武器链也能被正式入口复用。重建演出场景需要独立关卡、固定镜头、专用灯光与美术布置，并额外隔离一条不写存档的 AI 战斗循环；它不携带玩法规则，属于纯表现层。

| 项 | 决策 |
|---|---|
| 是否重建 | 不重建。保留主菜单的构型预览作为背景；不把 Attract 战斗塞进正式攻城 Stage，避免存档/结算路径被误用 |
| 差异 | 主菜单没有循环战斗演出；玩家看到的仍是所选舰的静态轮廓/实时预览 |
| 若产品重启 | 新增 `ABTBBattleAttractGameMode` + 独立关卡，只读构型、专用相机、禁用写盘入口，再补演出编排与美术；不挂生产 PlayerController |
| 记录 | Feature-Backlog M02 按决定关闭；U02 行同步 |

## D-41 UE 部件目录以资产为准（2026-12-08）

背景：制作人员需要在同一个界面比较通用数据，也需要直接为每个部件换模型和编辑各自的功能参数。

选项：把全部数据放入单张 DataTable 会让嵌套连接点、资源引用和功能字段难以维护；只用 Data Asset 则需要逐个打开部件才能对比通用数据。

结论：通用数值由 DataTable 持有，每行引用一个单独的部件 Data Asset。构型继续按稳定 ID 解析，旧 Unity Prefab 路径继续用于历史数据导入。目录旧 JSON 只归档作迁移输入。

反转条件：如果将来有外部系统需要批量生成部件，新增受校验的 Editor 导入工具，仍以保存后的 UE 资产为运行真源。

影响：[部件目录的编辑入口及运行数据流](PartCatalogAuthoring.md)。
