# Siege 结构、Mesh 批次与陨石雨排查

## 在 PIE 中观察

Exploration 和 Siege 按 F2 → 结构。指向建筑或飞船，再点锁定目标，观察点跟随目标局部坐标。移到面板上会保留上次目标。半径依次切换 5、20、50 米和全部。关闭面板保留图层，“全部关闭”清除图层并解除锁定。

16 为洋红色网格实例边界，32 为白色残骸包围盒，63 开启六层。载具显示存活 Connector 边、最近自身爆炸球、脱落时的世界位置。统计中的节省比例按实例槽与逻辑部件数量估算，包含建筑备用槽；建筑盒数只计合并组。毫秒值为上次支撑查询或载具解体规划耗时，脏区和访问数来自最近一次连通图更新和查询。

从主菜单进入 Siege → Crown。点击游戏视口，按 ~ 输入 `btb.StructureDebug 7`，鼠标指向基地。控制台也可以在 Output Log 下方输入。默认半径 20 米，`btb.StructureRadius 5000` 改为 50 米，0 取消距离过滤。关闭用 `btb.StructureDebug 0`。仅在允许 ENABLE_DRAW_DEBUG 的构建中提供。

| 位值（可相加） | 图层 |
|---|---|
| 1 | 绿：完好合并组。橙：受损后重建的存活盒。使用世界轴对齐包围盒，旋转基地请结合 show collision 看精确形状。 |
| 2 | 黄球：最近一次爆炸的查询半径。青色：候选区域实际包围盒，区域内不一定每块都受伤。 |
| 4 | 红：上次支撑检查中成功脱落的砖块原位，不随碎片移动。 |
| 8 | 蓝框表示 8 米分区，彩点代表区内连通块，有直接地基的块用绿色。连线从代表点指向跨区连接的目标砖。 |

用 `btb.StructureDebug 8` 单看基地连通图，`btb.StructureDebug 15` 叠加所有图层。鼠标未命中时回退到上次爆心或基地原点。绘制预算 512，图层拥挤时缩小半径。packed boxes 是当前合并组启用的盒数，不含孤砖、核心。rebuilt 是最后一批重算的碰撞组数。cells、candidates 是最近爆炸的候选区和候选砖数。dirty chunks、cluster BFS、detached 分别统计重建区数、连通块出队数和脱落砖数。各项可能来自不同帧。测性能时关闭绘制，使用 stat unitgraph。

## 运行路径（源码推导）

```mermaid
flowchart TD
  A[DeployBaseDesign] --> B[BuildModuleVisualBatches]
  B --> P[Bricks::Pack]
  V[InitializeResolvedDesign / RebuildVisuals / Fragment] --> S[FVehicleVisualBatch::Submit]
  S --> P
  J --> R[FlushVisualRuns]
  R --> P
  A --> C[BuildBaseCollision]
  D[Meteor HandleHit] -. 下一 Tick .-> E[ApplyEnvironmentBlast]
  E --> F[DamageBaseSphere]
  F --> G[ApplyModuleBlast]
  G --> H[ApplyModuleDamage]
  H --> I[SetModulePresent]
  I --> J[FlushStructureChanges]
  F --> K[RefreshSupport]
  X[Island DamageSphere] --> Y[GroundRemoved] --> K
  K --> U[FChunkConnectivity::Update] --> Q[Collect]
  Q --> I
  Q --> RQ[DrainDebris] --> L[SpawnDebris]
  L --> PH[InitializeDebris]
  L --> EX[Schedule / BeginDissolve]
  T[Vehicle FractureDestroyedParts] --> W[FFracturePlan::Plan] --> U
  Q --> Z[Vehicle ApplyRetainedParts]
  M[RestoreModules] --> I
  N[Stage Tick] --> O[DrawStructureDebug]
```

1. [部署](../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)保留每个 Design 索引。碰撞与美术分离；同 Mesh、同表面处理的显示实例共用 ISM，源模型通过 FitMesh 对齐。隐藏原组件保留身份，不用碰撞盒代替美术。
2. [碰撞](../Source/BuiltToBreak/Private/Siege/BTBStructureCollision.cpp)将对齐到厘米网格的实体方块按 X、Y、Z 排序，仅合并相邻且另两轴范围完全相同的盒。初建 O(N log N)，每组上限 64。命中沿法线向内 0.1 cm 转局部空间，找最近存活砖。破坏、维修和读档标记脏组，嵌套批次在最外层作用域退出时统一提交。每个脏组重新合并存活成员，复用备用盒，空组关闭碰撞。单组排序 O(k log k)，k ≤ 64；每批还要检查一次组件类型以兼容 Water。碰撞组不是支撑连通组。
3. [陨石](../Source/BuiltToBreak/Private/Weather/BTBMeteor.cpp)首次撞击后延迟到下一 Tick 处理，避免 Chaos 分发碰撞时修改物理对象。[爆炸与支撑](../Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp)按世界中心向下取整到 800 cm 哈希格；查询范围扩展最大包围盒外伸量，避免长件漏伤。查询格数过大时遍历已占用格。候选按原索引排序，保持断开抽样顺序；距离由实际包围盒算。该索引适用于部署后静止的基地。
4. [分区连通图](../Source/BTBRuntime/Private/Assembly/ChunkConnectivity.cpp)按部件局部中心除以 800 cm 向下取整。区内沿真实 Connector 边搜索存活件，每个连通块收缩为一个节点。同区可以有多个节点。跨区出口记录目标部件索引，邻区分裂后再解析目标所属节点。更新成本取决于脏区的部件和邻接边数。查询成本取决于访问的节点、出口和展开的脱落成员，最坏仍可遍历全图。
   - 建筑从断边两端重建受影响的分区，沿上层图搜索，遇到地基或本轮已确认的支撑即停止。[岛屿](../Source/BuiltToBreak/Private/Siege/BTBSiegeIsland.cpp)只报告实际移除的地形格，部署时建立的地形格到锚点部件反向索引给出待查起点。全局失效仍会重算所有分区。
   - [Vehicle](../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)沿用[断裂规划](../Source/BTBRuntime/Private/Assembly/ShipAssembly.cpp)的快速判断。需要分组时遍历上层图，按原索引展开存活件，计算保留船体和碎片。首次构图、爆炸显式断连和整备会标记全部分区，普通损毁与脱落只标记相关区。
5. [调试层](../Source/BuiltToBreak/Private/Siege/BTBStructureDebug.cpp)读取运行时结果。检查门洞能穿过、受损组重新贴合、维修后射线命中原索引。关闭 PIE 时组件随 Actor 注销。

## 建筑与 Vehicle 共用的 Mesh 合并

[BrickPacking.h](../Source/BuiltToBreak/Private/Build/BrickPacking.h) 在合并前记录每块砖旋转后的轴向尺寸 TileCm。按局部厘米坐标做三次排序扫描，仅合并同材质、同颜色、同原砖尺寸、截面相同且首尾相接的砖，每组最多 64 块。每个实心长方体只提交一个 Cube，组内 k 个方块的 12k 个三角形变成 12 个。组间仍有内面，门洞不会被包住。初建 O(N log N)，分散或交错涂色时可能仍有 N 个实例。碰撞合并独立于材质和砖格。

默认砖的每个实例携带 RGB 和三个轴的重复次数，重复次数为合并尺寸除以 TileCm。例如两块 2 米立方砖沿 X 拼接得到 (2, 1, 1)，正侧面各按所在平面取两轴。材质在顶点阶段根据原始立方体位置和法线生成连续 UV，像素阶段取小数再画边框。单砖沿用原 UV。开洞和修复时同步更新槽位的重复次数。用 [BTBBakeVehicleFinish](../Source/BuiltToBreak/Private/Sim/Presentation/Editor/BTBBakeVehicleFinishCommandlet.cpp) 生成或升级材质，已升级的图保留后续手调。回归用 BTB.Editor.StructureSharedBrick 检查两块砖合并、损毁和恢复。

[建筑](../Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp) 按 Mesh 和材质分桶。正尺度、厘米对齐的不透明标准方块允许旋转 90° 后仍与坐标轴对齐。核心、玻璃和专用模型独立保留。损毁、读档、修复在批次结束时只重算脏组，空余槽缩到零并留作复用。mesh slots 显示已分配实例槽 / 逻辑模块数，包含备用槽。碰撞、存档、支撑、耐久和裂纹仍逐砖寻址。

Vehicle、Building 与 Base 共用[四种基础砖判定](../Source/BTBRuntime/Private/Design/StructuralMaterials.cpp)。默认砖从 VehicleVisuals 的 HullFinish 和 BrickTint 获取 M_HullFinish 与线性 RGB (0.33, 0.38, 0.39)，以后在这一处维护。Design 明确指定的金属、木、石和玻璃优先。Vehicle 使用完整 Design 变换显示基础砖和裂纹，碰撞代理仍可内缩。材质 UV 的面板线可能仍可见。隐藏的建筑碰撞组件关闭投影和距离场照明，可见批次继续承担渲染。

[VehicleVisuals](../Source/BuiltToBreak/Private/Sim/Presentation/VehicleVisuals.cpp) 在组装、断裂、整备和载具碎片生成时，按结构材质或相同 RGB 分桶。保留炮塔、喷口和专用 Mesh 的独立路径。载具按当前部件集合重新提交，未引入逐帧重排。建筑脱落碎片仍按原模型实例化。

## 坍塌和物理残骸

[RefreshSupport](../Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp) 当场移除脱落组的耐久、显示和固定碰撞。单个不超过 16 件的小组在没有积压时立即生成，保证探索模式可以同帧查询。其他组按成员数从大到小分批生成。每个建筑一次最多处理 4 组，每完成一组检查 2 ms 软预算，单个超大组仍可能超时。队列最多保留 96 组，同时存在的物理残骸达到 96 时丢弃剩余表现，逻辑损毁仍有效。整修和卸载取消待生成任务。Structure Debug 的 debris 是上次处理后跟踪的残骸条目数，pending 是待处理组数。

[InitializeDebris](../Source/BuiltToBreak/Private/Sim/BTBHullBody.cpp) 供建筑和载具碎片共用。仅对标称尺寸和碰撞尺寸每轴相差 0–4 cm、轴对齐且整面贴合的同规格基础砖合并碰撞盒。按首块砖保留外沿内缩，消除内部窄缝，保留门洞、逻辑索引和总质量。完整载具保留逐件形状。建筑默认砖碎片沿用逐砖面板合并，关闭残骸批次投影。建筑残骸等待 30 秒后启动[溶解](../Source/BuiltToBreak/Private/VFX/BTBDebrisDissolve.cpp)，等待期间不运行溶解组件 Tick。

## 复现与判读

整合版六机库 Crown 测试：96 次撞击、3,379 帧，P50 17.20、P95 26.91、P99 31.56、最大 599.01 ms。唯一超过 100 ms 的记录在开始后 0.662 秒，已观察到的撞击数为 0。搜索 Crown long frame 查看时间和累计撞击。该次记录不能证明开战尖峰或 VSM 队列溢出已经解决。

2026-12-18 UE 5.9 D3D12 离屏 PIE 单次记录。Crown 32,259 个模块使用 1,507 个实例槽，Citadel 25,415 个模块使用 1,360 个槽。Crown 压测录得 169 次撞击、2,704 帧，中位数 22.31 ms，P95 33.42 ms，P99 40.67 ms，最大 529.77 ms。撞击位置和数量会波动，仍有长帧。实例槽数无法直接预测 VSM 非 Nanite 队列或 Lumen Surface Cache 的占用。

在 Session Frontend → Automation 搜索 [BTB.Editor.CrownMeteorStress](../Source/BuiltToBreak/Private/Siege/Tests/BTBSiegeSceneHangarTest.cpp)，或执行 `Automation RunTests BTB.Editor.CrownMeteorStress`。六个机库部署 Swift，预警 1 秒，强制 55 秒陨石雨，采样 65 秒墙钟时间。Output Log 搜索 Crown storm、Crown frames 和 Test Completed。撞击计数包含地面与其他目标，不等于直接命中基地次数。配合 HangarEnvironmentDamage 验证定向撞击、WorldEntry 检查修复命中。旧的 SiegeCrownFrameTime 仅部署四船，不能替代压力场景。崩溃时保留同次 Saved/Crashes 下的 CrashContext.runtime-xml、minidump 和 Saved/Logs 日志，区分 GPU device removed、内存耗尽和游戏线程断言。
