# Siege 结构、Mesh 批次与陨石雨排查

## 在 PIE 中观察

从主菜单进入 Siege → Crown。点击游戏视口，按 ~ 输入 `btb.StructureDebug 7`，鼠标指向基地。控制台也可以在 Output Log 下方输入。默认半径 20 米，`btb.StructureRadius 5000` 改为 50 米，0 取消距离过滤。关闭用 `btb.StructureDebug 0`。仅在允许 ENABLE_DRAW_DEBUG 的构建中提供。

| 位值（可相加） | 图层 |
|---|---|
| 1 | 绿：完好合并组。橙：受损后重建的存活盒。使用世界轴对齐包围盒，旋转基地请结合 show collision 看精确形状。 |
| 2 | 黄球：最近一次爆炸的查询半径。青色：候选区域实际包围盒，区域内不一定每块都受伤。 |
| 4 | 红：上次支撑检查中成功脱落的砖块原位，不随碎片移动。 |

鼠标没有命中时回退到上次爆心或基地原点。每帧最多画 512 个框，优先脱落、爆炸、碰撞。packed boxes 是当前合并组启用的盒数，不含孤砖、核心。rebuilt 是最后一批重算的组数；cells、candidates 是最近爆炸的候选区和候选砖数；BFS、detached 是最近支撑检查的出队数、脱落砖数。这些不是累计值，也不一定属于同一帧。统计性能请关闭绘制，使用 stat unitgraph。

## 运行路径（源码推导）

```mermaid
flowchart TD
  A[DeployBaseDesign] --> B[BuildModuleVisualBatches]
  A --> C[BuildBaseCollision]
  D[Meteor HandleHit] -. 下一 Tick .-> E[ApplyEnvironmentBlast]
  E --> F[DamageBaseSphere]
  F --> G[ApplyModuleBlast]
  G --> H[ApplyModuleDamage]
  H --> I[SetModulePresent]
  I --> J[FlushStructureChanges]
  F --> K[RefreshSupport]
  K --> L[SpawnDebris]
  L --> I
  M[RestoreModules] --> I
  N[Stage Tick] --> O[DrawStructureDebug]
```

1. [部署](../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp)保留每个 Design 索引。碰撞与美术分离；同 Mesh、同表面处理的显示实例共用 ISM，源模型通过 FitMesh 对齐。隐藏原组件保留身份，不用碰撞盒代替美术。
2. [碰撞](../Source/BuiltToBreak/Private/Siege/BTBStructureCollision.cpp)将对齐到厘米网格的实体方块按 X、Y、Z 排序，仅合并相邻且另两轴范围完全相同的盒。初建 O(N log N)，每组上限 64。命中沿法线向内 0.1 cm 转局部空间，找最近存活砖。破坏、维修和读档标记脏组，嵌套批次在最外层作用域退出时统一提交。每个脏组重新合并存活成员，复用备用盒，空组关闭碰撞。单组排序 O(k log k)，k ≤ 64；每批还要检查一次组件类型以兼容 Water。碰撞组不是支撑连通组。
3. [陨石](../Source/BuiltToBreak/Private/Weather/BTBMeteor.cpp)首次撞击后延迟到下一 Tick 处理，避免 Chaos 分发碰撞时修改物理对象。[爆炸与支撑](../Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp)按世界中心向下取整到 800 cm 哈希格；查询范围扩展最大包围盒外伸量，避免长件漏伤。查询格数过大时遍历已占用格。候选按原索引排序，保持断开抽样顺序；距离由实际包围盒算。该索引适用于部署后静止的基地。
4. 断边两端开始 BFS，找到有效地基或已证明有支撑的区域即停止。地形改变时全查。脱落连通块沿用独立刚体，每个刚体内部按 Mesh 与槽 0 材质合为实例批次，保留其余模型材质槽和局部变换。这里合并的是渲染提交，没有焊接顶点或删除内面。极端坍塌仍有逐砖物理形状、碎片和地形重算成本。
5. [调试层](../Source/BuiltToBreak/Private/Siege/BTBStructureDebug.cpp)读取运行时结果。检查门洞能穿过、受损组重新贴合、维修后射线命中原索引。关闭 PIE 时组件随 Actor 注销。

## 复现与判读

在 Session Frontend → Automation 搜索 [BTB.Editor.CrownMeteorStress](../Source/BuiltToBreak/Private/Siege/Tests/BTBSiegeSceneHangarTest.cpp)，或执行 `Automation RunTests BTB.Editor.CrownMeteorStress`。六个机库部署 Swift，预警 1 秒，强制 55 秒陨石雨，采样 65 秒墙钟时间。Output Log 搜索 Crown storm、Crown frames 和 Test Completed。撞击计数包含地面与其他目标，不等于直接命中基地次数。配合 HangarEnvironmentDamage 验证定向撞击、WorldEntry 检查修复命中。旧的 SiegeCrownFrameTime 仅部署四船，不能替代压力场景。崩溃时保留同次 Saved/Crashes 下的 CrashContext.runtime-xml、minidump 和 Saved/Logs 日志，区分 GPU device removed、内存耗尽和游戏线程断言。
