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
| 数据来源 | 功率参数由固定 Unity 提交 `a07efb53` 的 Prefab 导出到 [部件目录](../../Config/DesignParts.json) 的 `power` 字段，`export-design-parts.mjs --check` 校验。 |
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
