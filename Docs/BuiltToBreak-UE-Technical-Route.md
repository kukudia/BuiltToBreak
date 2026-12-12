# Built to Break UE 迁移：技术路线

**版本**：1.1
**日期**：2026-12-03
**配套**：[`BuiltToBreak-UE-Migration-Charter.md`](BuiltToBreak-UE-Migration-Charter.md)（纲领、预算、门禁、权限）
**定位**：本文保留移植阶段的架构方案与工具规划，模块表、CI 和共享子模块不代表当前已实现能力，也不是必须补建的架构。当前源码与验证入口见 [UE 开发说明](../DEVELOPMENT-UE.md)，日常要求以 [协作手册](BuiltToBreak-Collaboration-Standards.md) 为准。

---

## 0. 本次审查修正清单

| # | 问题 | 修正 |
|---|---|---|
| 1 | **成本模型重复计数**：v1.5 把 AI 推进 6.460 + 重叠 4.496 + 包围盒 1.160 + 导航 1.260 相加得 0.781ms/舰，但这些标记互相嵌套，原文档明确"不能相加" | 只用总量：20 舰 9.767/20 = **0.488 ms/舰**；目标预算 0.150，需降 **3.25×**（不是 5.2×） |
| 2 | 线程预算被当作可相加 | 最终门禁采打包版帧间隔，线程耗时用来查关键路径与等待 |
| 3 | GPU 各 pass 相加等于 13.5，却写 14.0 | 拆成 13.5 小计 + 0.5 同步预留 |
| 4 | 应用层逻辑阶段与 Chaos 时序混写 | 明确引擎步进、版本化结果与渲染快照边界（§3） |
| 5 | 缺少加载、确定性、数据迁移、CI 度量、模块顺序、P0 PoC | 本文 §7–§12 补齐 |
| 6 | **装配成本被高估**：Unity 的 74–108 秒是逐个 GameObject 实例化的开销 | UE 侧 1081 块 = 1081 条实例记录，装配应 **<0.3s**；10s 预算主要给资产流式 |

---

## 1. 模块与依赖

### 1.1 模块表

| 模块 | 职责 | 允许依赖 | 禁止 |
|---|---|---|---|
| `BTBCore` | 容器、CSR、网格、图算法、供电/损伤/推力公式 | 仅标准库 | **禁止 include 任何 Engine 头** |
| `BTBRuntime` | Subsystem、激活集、相位调度、池、实例管理 | Core | 反向依赖 Render/Gameplay |
| `BTBRender` | HISM、合并网格、GPU 缓冲、LOD 选择 | Core, Runtime | 直接改仿真状态 |
| `BTBGameplay` | Siege、天气、世界、菜单 | Core, Runtime, Render | 直接操作 GPU 资源 |
| `BTBAudio` | 总线、并发、音乐状态机、动态混音 | Core, Runtime | 影响仿真状态 |
| `BTBInput` | 输入帧、映射上下文、改键、AI/回放输入源 | Core | 直接改仿真状态 |
| `BTBCompat` | Preview 易变 API 封装 | 全部 | 承载业务逻辑 |
| `BTBEditor` | Commandlet、Editor Utility、校验 | 全部（Editor 构建） | 出现在 Runtime 构建 |
| `BTBTests` | Automation Spec、Functional Test | Core, Runtime | 依赖 Gameplay |

### 1.2 依赖图

```
   BTBGameplay    BTBAudio    BTBInput
        │           │          │
   BTBRender ── BTBRuntime ── BTBCore
            │           │
            └───────────┴── BTBCompat（横切，不承载逻辑）

BTBEditor  → 所有（仅 Editor 目标）
BTBTests   → Core, Runtime（不依赖 Gameplay，保证测试快）
```

### 1.3 CI 如何强制

- 每个 `Build.cs` 显式列 `PublicDependencyModuleNames` / `PrivateDependencyModuleNames`；
- `BTBCore` 的 `Build.cs` 不列 `CoreUObject`/`Engine`（只留 `Core`），一旦有人引入 UObject 立刻编译失败；
- 额外脚本扫描 `Source/BTBCore/**` 中的 `#include "*.h"`，命中 `Engine/`、`UObject/` 即失败；
- 反向依赖用 `BTBEditor`/`BTBRuntime` 的 include 白名单检查。

---

## 2. 数据模型

```cpp
// 定义（DataAsset，只读，全局唯一）
struct FBlockDesc {
    uint16 DescId;
    float  Mass, DurabilityMax, PowerOutput, PowerDraw;
    uint8  ThrustMask, VisualId;
};

// 实例（POD，≤32B）
struct FBlockInstance {
    uint16 DescId; int16 CellX, CellY, CellZ;
    uint16 Durability; uint8 Flags; uint8 Pad;
};

// 单位（舰/基地/残骸）
struct FUnitData {
    TArray<FBlockInstance> Blocks;
    TArray<uint8>          Powered;
    TArray<int32>          AdjacencyOffsets, AdjacencyIndices;  // CSR
    TArray<FCluster>       Clusters;         // 合并网格单元
    uint32                 GraphVersion;
    EUnitState             State;            // Active/Sleeping/Static
    float                  SleepTimer;
    FBox3f                 Bounds;
    FRandomStream          Rng;              // 每单位独立
};
```

**索引约定**：紧凑索引用于同一数据版本内的遍历。跨步事件、命中、定时任务与渲染快照使用稳定 ID + 世代/拓扑版本，避免 swap-remove 和断裂后陈旧索引指向另一部件。补齐旋转、实例 ID、耐久量化及 256 以上视觉类型的数据契约后，再锁定热结构尺寸。冷字段独立存放。

---

## 3. 帧结构与相位

### 3.1 调度与所有权

| 阶段 | 职责 | 边界 |
|---|---|---|
| A. Sim | 汇总输入与 AI，缓存宽相，生成力和运动命令 | 以最近已完成的物理快照为输入，使用预物理入口或已验证的 Chaos 回调 |
| B. Resolve | 收集 Chaos 结果并提交损伤、连接重组、供电与刚体变更 | 引擎拥有物理步。应用层在明确的同步边界消费结果，使用物理步序号和事件 ID 去重。 |
| C. BuildDraw | 从版本化只读快照提取根姿态与局部变化 | 文档 §12 的原生实例路径作为起点 |
| D. Submit | UE Render/RHI/GPU 与交换链提交 | 通过计时跟踪检查等待和背压 |

### 3.2 固定步与插值

- 目标物理步长 1/60 s。P0 核验同步子步和固定异步步的设置、命令可见时机及冲突。同步路径用 `TG_PrePhysics` 提交命令、`TG_PostPhysics` 消费已完成结果。异步路径用实测确认的物理步回调和版本化队列，不在游戏 Tick 内再次推进 Chaos。
- 固定步补算上限从 2 起测，记录请求/执行步数、欠债或丢步、快照滞后以及每渲染帧步数。L1 有丢步或采样未覆盖目标负载时该轮无效。展示使用前后两个已完成、同拓扑版本的快照插值。
- 断裂只提交一次。旧部件 ID 到新所有者、质量与惯量、速度、形状及供电在同一逻辑版本提交。在下一次物理步前核对命令发布与引擎应用时机。可视几何可稍后更新，但用版本拒绝过期结果。

### 3.3 并行粒度规则

先测串行批处理，再比较按舰分组的任务。以实际计算/调度/等待成本和 P99 决定粒度。部件遍历尽量保持连续内存。任务只读已发布快照，写私有结果或明确独占区，跨舰结果以稳定键合并。预算队列记录积压年龄、处理量及饱和时的降级。便宜但必须完整的候选生成保留全集，近场接触、断裂及玩家交互不受任意候选上限截断。

---

## 4. 数据流

输入与 AI → 命令 → Chaos 步 → 收集物理快照与事件 → 提交权威拓扑/供电 → 发布表现快照 → 渲染。

一次渲染帧可对应零个、一个或多个 Chaos 步。按物理步序号关联命令、结果和拓扑发布。物理形状命中通过稳定部件 ID 或舰内局部查询回到权威部件。渲染只读已发布的姿态和局部数据。

---

## 5. 核心类清单

| 模块 | 类 | 职责 | 可单测 |
|---|---|---|---|
| Core | `FBlockGraph` | CSR 构建、BFS、连通分量 | ✅ |
| Core | `FPowerSolver` | 单位内供电分配、连通组 | ✅ |
| Core | `FDamageResolver` | 爆炸半径判定、断边、受损 | ✅ |
| Core | `FThrustModel` | 六向推力预算、加速度 | ✅ |
| Core | `FClusterBuilder` | 8³ 簇划分、共面合并 | ✅ |
| Core | `FUnitGrid` / `FBlockGrid` | 宽相/窄相空间索引 | ✅ |
| Runtime | `UBTBSimulationSubsystem` | 唯一 Tick 入口、相位、固定步 | ⚠️ 需世界 |
| Runtime | `FActivationSet` | 睡眠/唤醒、事件队列 | ✅ |
| Runtime | `FBudgetScheduler` | 分帧摊销队列（M12） | ✅ |
| Runtime | `FStepCache` | 按步共享缓存（M6） | ✅ |
| Runtime | `FUnitPool` | 实例池、回收 | ⚠️ |
| Render | `FBTBInstanceBuffer` | 常驻 GPU 缓冲、脏区上传 | ❌ |
| Render | `FBTBCullPass` | compute 剔除、indirect 参数 | ❌ |
| Render | `FBTBClusterMesh` | 合并网格生成与更新 | ⚠️ |
| Gameplay | `UBTBSiegeDirector` | 波次、天气、状态机 | ✅ 纯逻辑部分 |
| Audio | `UBTBAudioSubsystem` | 总线、并发、优先级、虚拟化 | ✅ 部分 |
| Audio | `FBTBVoiceLimiter` | 同类上限、丢弃策略、虚拟态 | ✅ |
| Audio | `FBTBCombatMixer` | CombatIntensity → 混音参数 | ✅ |
| Audio | `FBTBMusicDirector` | 状态机、Quartz 节拍、stinger | ⚠️ 需引擎 |

`BTBCore` 全部 6 个类都能在 `BTBTests` 里毫秒级跑——这是对"0 测试"最直接的纠正。

---

## 6. LOD 表（数据驱动，可在编辑器调）

| Tier | 距离 | AI 频率 | 索敌 | 物理 | 渲染 | 统计 |
|---|---|---:|---|---|---|---|
| Near | <120m | 60Hz | 60Hz | 全量 | 全 LOD | 否 |
| Mid | 120–300m | 20Hz | 每 3 帧 | 全量 | 中 LOD | 否 |
| Far | 300–600m | 5Hz | 关 | 简化（无子步） | 低 LOD | 否 |
| Stat | 超过模式距离（300 m / 600 m），同时离屏且无近场交互 | — | — | — | 不渲染 | **是** |
| Static | 静止建筑/残骸 | — | — | 保留查询与碰撞形状 | 低 LOD | 否 |

- 阈值全部放 DataAsset，**禁止硬编码**；切换带 20m 滞回防抖。
- **统计阈值是玩家设置（Q3）**：性能模式 300m、观感模式 600m，距离、离屏和交互条件必须同时满足，回到可观测范围之前完成唤醒。模式计入回放 hash（§8）。

---

## 7. 加载路线（大舰 ≤10s）

**先修正一个认知**：Unity 的 74–108 秒主要是**逐个 GameObject 实例化 + 组件初始化**的开销。UE 侧一块 = 一条实例记录，装配本身应 **<0.3s**。所以 10s 预算的绝大部分不是"装配"，而是**资产流式**。

| 阶段 | 预算 | 手段 |
|---|---:|---|
| 构型 JSON 解析 + 校验 | 0.3s | 纯逻辑，`BTBCore` |
| 资产引用解析（网格/材质/贴图） | 1.5s | `PrimaryAssetLabel` 预声明 + 异步加载 |
| 资产流式（纹理/网格驻留） | 5.0s | IoStore + 异步 + 预热缓存 |
| 装配（1081 块 → 实例记录） | 0.3s | 数组填充，分帧 ≤200 块/帧 |
| 首次 GPU 上传 + 着色器预热 | 2.0s | 与流式重叠 |
| 余量 | 0.9s | |

**硬规则**：装配与上传必须分帧（每帧上限），禁止同步阻塞；加载期显示进度并允许取消。

---

## 8. 确定性规格

| 项 | 规则 |
|---|---|
| 步长 | 固定 1/60，物理子步固定 |
| 随机 | 每单位 `FRandomStream(seed = WorldSeed ^ UnitId)`，禁止全局 `FMath::Rand` |
| 遍历 | 一律按索引升序；**禁止依赖 `TMap` 迭代顺序** |
| 浮点 | 不开 fast-math；纯逻辑用同平台同构建的状态 hash 验证。Chaos 回放比较事件顺序、所有权和位置/速度容差。若需 bitwise，须先证明所选物理解算路径满足该目标。 |
| 跨平台 | **不承诺**；回放/校验只在同平台同构建内有效 |
| 回放 | 输入事件流 + 种子 + 构建 ID + 引擎 CL 号 + **统计模式设置** |
| 设置参与 | 影响仿真的设置（统计模式、LOD 阈值档位）必须进 hash，否则同录像不同结果 |

回放是验证体系的底座：`BTBBench` 的确定性场景、统计模式的一致性对比、Bug 复现都依赖它。

---

## 9. 数据与存档迁移

| 数据 | 迁移方式 | 校验 |
|---|---|---|
| BlockCsv | 列名不变 → DataTable 导入 | 行数、每列类型、量纲（质量 kg / 推力 N） |
| 构型 JSON | `BTBMigrateDesign` Commandlet → DataAsset | 块数、连接数、供电总量、包围盒 |
| 旧存档 | **弃用（Q7）**：不迁移，发布公告 | — |
| 新存档 | `UBTBSaveGame` v1，带版本号与迁移函数 | 加载后校验 GraphVersion 与块数 |

CSV 列名保持不变是对 `AGENTS.md` 里"CSV 列名不变"的延续，避免一次迁移引入两个变更源。

---

## 10. CI 度量

### 10.1 采集与归档

原始报告按夹具、档位、轮次独立保存。包含 schema 版本、项目提交、引擎 CL、机器与驱动、打包配置、画质和实际分辨率/帧率上限、样本哈希、模拟步数、有效负载计数、帧间隔序列及单独的 Insights 定位记录。分析按未四舍五入的毫秒值比较。

### 10.2 判定

- 同档每轮以采集窗口的实际帧间隔取最近秩 P95/P99，单独报告平均 FPS、最大帧时间和超预算比例。每轮先用有效负载、步数和场景状态校验，任何无效轮都需说明并重跑。
- L1 的 P95 分档门槛取纲领 §3.1。40 舰另用 §13.1 的尾部门槛。跨轮不合并原始帧，单轮越线单独报告。
- 档间成本用各档有效轮 P95 的中位数 `T(N)`。每相邻两档的边际耗时 `s=(T(Nb)-T(Na))/(Nb-Na)`，与 0.25 ms/舰比较。相邻正斜率之比只在变化超过同档测量波动时用于比较纲领的 1.15×。跨档比值取 `T(40)/T(2)`。
- 幂指数 `p` 保留为扩展诊断，只有独立匹配的空载测得 `T0` 且各档 `T(N)-T0` 大于噪声时，才对 `log(T-T0)` 与 `log(N)` 拟合。报告拟合区间和重复波动，口径验证前不用旧例值阻断 CI。

---

## 11. 17 模块的技术依赖与验收阶段

本节用于核对模块依赖和阶段出口。具体玩法的开工顺序见 [HY-Sandbox 主线功能顺序](Migration/Feature-Chronology.md)。

按依赖与风险分批，每批结束跑一次扩展性回归。

| 批 | 模块 | 理由 |
|---|---|---|
| **B1 地基** | Bootstrap、Building、Power、**Input** | 建造、供电与输入抽象是根基；`BTBCore` 的大部分算法与 `FInputFrame` 在此落地 |
| **B2 运动** | Flight、Navigation、Units | 依赖 B1 的单位与部件数据；推进与避障决定 20 舰档性能 |
| **B3 战斗** | Combat、Bots、Turrets* | 依赖 B2 的姿态；索敌是第二热点 |
| **B4 表现** | Presentation、MainMenu | UI 与 HUD；UMG 生命周期规范在此确立 |
| **B5 模式** | Siege、Simulation、Weather、World、Salvage | 编排型模块，依赖前面全部 |
| **B6 辅助** | Diagnostics、Performance、Player | 调试与度量，最后接 |

\* Turrets 属于 Combat 子模块。

**并行策略**：B4 可与 B2/B3 并行（不同模块边界清晰），B6 全程可增补。

---

## 12. P0 PoC 任务书（2 周）

**目标**：用最小工程定位渲染提交、候选增长和 Chaos 接触/断裂成本。

| 任务 | 内容 | 通过标准 |
|---|---|---|
| T1 | 40 舰静态 HISM 对照 | 同一镜头、实例数和画质可复现 |
| T2 | 原生动态路径对照（按舰根变换的 ISM/HISM、舰队级 ISM 批更新） | 量化更新量、组件/剔除和实际提交成本，再按纲领 §5.5 决定是否试 Compute |
| T3 | Catamaran 1081 块单舰装配 | **<0.3s**（验证"装配不再是瓶颈"的判断） |
| T4 | 2/10/20/40 舰四档采样（无玩法、纯渲染 + 变换） | 产出第一版曲线 |
| T5 | GPU 侧采集：base pass、VSM、显存 | GPU ≤14ms 且 ≤6.5GB |
| T6 | Chaos 接触、部件命中、断裂重建最小探针 | 压力计数、碰撞保真、ID/速度继承通过，选出 P1 后端数据布局 |

**交付**：对照结果与原始采样、原生路径选择及 Compute 启动判据、Chaos 形状方案与断裂成本、风险清单。

P0 用不含完整玩法的场景验证渲染、查询内核、Chaos 接触与断裂发布。AI、完整伤害规则、UI 和存档留给迁移阶段。

**独立对照组**：渲染测静态/逐帧更新，查询测同一候选集的 V0 成对遍历和 V1 宽相/预算/批处理。现行 Unity 基线已启用舰体粗筛。使用旧路径和对齐的查询输入才与 UE V0 比较，详见 [P0 运行说明](Migration/P0-Runbook.md)。

---

## 13. 验收夹具参数（对齐 Unity 基线）

| 参数 | Unity 基线 | UE 对应 |
|---|---|---|
| 分辨率 | 1280×720 | 1280×720 |
| VSync | 关 | 关 |
| 帧率上限 | 历史夹具 120 | 门禁运行解除帧率限制并确认运行值 |
| 镜头位置 | (0, 104, −155) | `(-15500, 0, 10400)`（UE 单位 cm） |
| 看向 | (0, 20, 0) | `(0, 0, 2000)` |
| FOV | 垂直 64° | 16:9 水平约 96.0° |
| 随机种子 | 4721 | 4721 |
| P0 每档时长 | 6 秒暖机 + 22 秒稳定窗口 | P0 按此口径新跑。历史实战与 P3 满编交火分别记录。 |
| 重复 | 3 轮 | 3 轮 |
| 构型 | Finch（95 模块、4 炮塔） | 同名同参数 |

位置映射为 `(z,x,y) × 100 cm`，旋转和格数按 [构型格式](Migration/DesignFormat.md) 变换。完整夹具、画质和历史基线边界见 [P0 运行说明](Migration/P0-Runbook.md)。

---

### 13.1 验收负载：满编交火（L1，已锁定）

### 定义（可复现）

| 项 | 值 |
|---|---|
| 舰数 | 40（每方 20） |
| 每舰模块 | 95（Finch 构型） |
| **驱动方式** | **AI 通过模拟输入入口驱动（Q11），与玩家同路径** |
| 部件总数 | 3,800 |
| 炮塔 | 160，全部在射程内，持续开火 |
| 伤害 | 保留命中和扣血路径，稳定采样前后核对活跃部件、开火和命中计数 |
| 重组 | 在独立断裂突发场景验证，按固定输入触发生产拓扑与碰撞重建路径 |
| 特效 | 全开（命中火花、爆炸、尾迹），PC 画质 |
| **耐久夹具** | **×100**，保证 60 秒内不因击毁降低负载 |
| 窗口 | 暖机 6 秒后完整采样 60 秒 |
| 轮次 | 3 轮，种子 4721 |
| 相机 | 固定 `(-15500, 0, 10400)` → `(0, 0, 2000)` cm，16:9 水平 FOV 约 96.0° |

×100 用来维持稳态负载，是否有效由实例、活跃单位、开火与命中计数验证。用独立断裂突发场景记录固定数量的同时断裂，检查当帧和随后帧的耗时、逻辑一致性和积压。普通耐久下的交战可另录作玩法基线。

### 判定（全过才算 L1 通过）

| 指标 | 上限 |
|---|---|
| P95 | 16.67 ms |
| P99 | 报告值，用于定位尾部延迟 |
| 单帧最大 | 33 ms |
| 超过 1000/60 ms 的帧占比 | <0.5% |
| 边际成本（20→40） | ≤0.25 ms/舰 |
| 扩展指数 p | 诊断参考，计算口径见 §10.2 |
| 稳态高频路径里的玩法 UObject 分配 | 0；断裂场景另外记录对象 churn 和 GC |
| 显存 | ≤6.5 GB |

### L2 / L3（不计入门禁，P4/P5 参考）

| 级别 | 内容 | 目标 |
|---|---|---|
| L2 压力 | L1 + 天气、残骸、10 座建筑；探索另跑高速跨流送边界 | P95 ≤20 ms。另报流送、PSO、GC 和队列积压的峰值与恢复时间。 |
| L3 长稳 | L2 连续 15 分钟 | 内存/显存/对象数无上升趋势 |

---

## 14. 性能检测工具链（P0–P3 交付物）

### 14.1 为什么要当工程做

Unity 期的性能工具是散落的：1805 行的 `IndustrialArtGenerator`、1018 行的 `MainMenuPlayChecks`、每个功能一套 Probe、外加 PowerShell 脚本。后果是每次对比都要人肉对齐口径与种子、探针不能复用、历史数据格式不一致无法画趋势。

**所以工具是产品**：有 owner、有版本、有 schema、有自测。工具本身不合格视为阶段不达标。

### 14.2 工具清单

| 工具 | 类型 | 解决什么 | 输出 | 阶段 |
|---|---|---|---|---|
| `BTBBench` | CLI 夹具 | 可复现的多档场景 | `scaling.json` | P0→P1 |
| `BTBBudgetGuard` | 运行时 | 预算是否真被执行 | `budget.csv` + 退出码 | P1 |
| Insights 通道 | 引擎集成 | 定位到系统 | `.utrace` | P1 |
| `BTBStat` | 运行时 HUD | 现场观察 | 屏幕/日志 | P1 |
| `BTBWakeAudit` | 运行时 | 睡眠单位是否该醒 | `wake.csv` + 断言 | P1 |
| `BTBPerfCapture` | 自动化 | 尖峰抓帧 | Insights + RenderDoc | P2 |
| `BTBMemProbe` | 运行时 | 内存/显存/对象数 | `mem.csv` | P2 |
| `BTBScreenshotDiff` | 离线 | 视觉回归 | 差异图 + 分数 | P2 |
| `BTBDeterminism` | 离线 | 回放一致性 | hash 对比 | P2 |
| `BTBSoak` | 长稳 | 趋势与泄漏 | `soak.json` | P3 |
| `BTBTrend` | CI | 曲线与回归 | 图 + PR 评论 | P3 |

### 14.3 关键接口

**`BTBBench`**

```
BTBBench.exe -Scenario=FullEngagement -LoadLevel=L1 -Ships=40 -Seed=4721 ^
            -Seconds=60 -Warmup=6 -Runs=3 -Out=scaling.json -Strict
```

退出码：`0` 通过 / `2` 预算越线 / `3` 确定性失败 / `4` 负载不成立（舰数、炮塔数与 L1 定义不符）。
`-Strict` 时同时校验 §13.1 的全部判据，不满足即非零退出。

**`BTBBudgetGuard`**

- 逐帧把各相位、各系统耗时写入环形缓冲（默认 600 帧），结束时落 `budget.csv`（frame, phase, system, ms）；
- `-BudgetStrict` 下任一帧超纲领 §3.5 预算即退出码 2；
- counter 命名固定，不许改名：
  `BTB.Sim.AI`、`BTB.Sim.Interaction`、`BTB.Sim.Nav`、`BTB.Sim.Physics`、`BTB.Sim.Damage`、`BTB.Render.Submit`、`BTB.Gpu.Base`。

**`BTBWakeAudit`**

- 每 10 帧扫描 `Sleeping` 单位，用**与唤醒逻辑独立的规则**重算"是否应当唤醒"；
- 不一致即写 `wake.csv` 并断言失败。
- 独立实现是关键：用同一份代码判断，永远发现不了"漏唤醒"。

**`BTBPerfCapture`**

- 监听帧时间环形缓冲，P95 越线或单帧 >25ms 时自动起 trace，保留前后各 30 帧；
- 同一事件只抓一次（去重），防止刷爆磁盘。

**`BTBTrend`**

- 读历史 `scaling.json`，画 P95 / 边际成本 / p 三条曲线；
- 与上一版比任一项劣化 >10% → PR 评论置红。

### 14.4 工具自身的验收

| 要求 | 判据 |
|---|---|
| 版本化 | 带 `schemaVersion`；格式变更必须升级版本并保留旧解析 |
| 自测 | 工具有单测；`BTBBench` 必须能拒绝不符合 L1 定义的场景 |
| 可复现 | 同构建同种子两次运行，P95 差异 <3% |
| 低开销 | 审计/HUD 关闭时开销 ≈0；开启时 <0.2ms |
| 文档 | `Docs/Migration/Tools.md` 记录用法与已知限制 |

### 14.5 工作量估算

| 阶段 | 工具 | 人日（估） |
|---|---|---:|
| P0 | `BTBBench` 骨架 + 场景加载 | 3 |
| P1 | `BTBBudgetGuard` + Insights 通道 + `BTBStat` | 4 |
| P1 | `BTBWakeAudit` | 3 |
| P2 | `BTBPerfCapture` + `BTBMemProbe` + `BTBScreenshotDiff` + `BTBDeterminism` | 5 |
| P3 | `BTBSoak` + `BTBTrend` + CI 接入 | 4 |

合计约 **19 人日**，是 P0–P3 的固定成本。这笔投入必须前置：没有它，之后每次"改完到底快了还是慢了"都只能靠感觉——Unity 期就是这么走到"10v10 只剩 36 FPS 才发现"的。

---

## 15. 音频系统（UE 新增，不是迁移）

### 15.1 现状核实

实测 Unity 工程：**0 个音频资产**（`*.wav`/`*.mp3`/`*.ogg`/`*.bank`/`*.mixer` 全为 0）；引用 `AudioSource`/`AudioClip` 的只有 6 个文件，且全是检查脚本与菜单（`MainMenuPlayChecks`、`PresentationResourceChecks`、`PauseMenu`、`MenuSettings`、`PresentationAssetIndex`、`EnemyAvoidanceLabAuthoring`）。

结论：**没有音频管理器，也没有音频内容**。这既是便利（不必对齐旧混音），也是负担（没有历史基线，一切从零建立标准）。

### 15.2 核心矛盾：160 座炮塔持续开火

满编交火下，若每座炮塔每次射击都播一个 3D one-shot：

- 160 炮塔 × 约 2 发/秒 ≈ **320 次/秒**
- 每次还要叠加命中音、爆炸音

单帧就有 5–10 个新声源，稳态并发轻易破百，音频线程与总线都会过载。

**所以音频的第一原则和渲染一样：先减少声源，再谈混音。**

### 15.3 音频 LOD

| 层级 | 距离 | 炮塔音 | 命中音 | 引擎音 |
|---|---|---|---|---|
| Near | <80 m | 逐炮塔 3D | 逐命中 | 逐舰 |
| Mid | 80–250 m | 按舰聚合 loop（强度参数驱动） | 抽样 1/4 | 聚合 |
| Far | >250 m | 战场 bed（单条循环） | 无 | 无 |
| Stat / 离屏 | — | 无 | 无 | 无 |

**"战场 bed" 是关键手段**：把远处整片交火压成一条由强度参数驱动的循环音，观感上仍有"远处在打"，成本恒定。这与渲染侧的 M10 合并网格是同一个思路的两个投影。

### 15.4 架构

```
UBTBAudioSubsystem (GameInstanceSubsystem)
 ├─ FBTBVoiceLimiter      同类上限 / 优先级 / 虚拟化
 ├─ FBTBCombatMixer       CombatIntensity → 混音参数
 ├─ FBTBMusicDirector     状态机 + Quartz 节拍
 └─ Bus: Master ─┬─ Music
                 ├─ SFX (3D / 2D)
                 ├─ UI
                 ├─ Ambience
                 └─ Voice / Announcer
```

| 项 | 设计 |
|---|---|
| 总线 | 每总线挂 Submix 效果链（压缩/限幅/EQ）；Master 末端 limiter 防削波 |
| 并发上限（初值） | 炮塔射击 8、爆炸 4、命中 12、UI 4、音乐 2、氛围 3；**总上限 64** |
| 优先级 | 玩家所在舰 > 近处敌舰 > HUD 事件 > 远处；同级按距离 |
| 虚拟化 | 被限流的声音转虚拟态（继续计时、不混音），恢复时从中间接上，避免突然冒出 |
| 音乐 | 状态驱动（Menu / Exploration / Siege / 低强度 / 高强度）；stinger + 交叉淡化，不硬切 |
| 动态混音 | `CombatIntensity`（由近场敌舰数 + 开火密度算）驱动音乐 ducking、SFX 压缩阈值、氛围压低 |
| 3D | Attenuation + 遮挡；驾驶舱视角走低通滤波模拟"闷" |
| 输出 | **立体声**（Q9）；Master 后接 3 段 EQ，预设：平直 / 低频增强 / 清晰人声 / 自定义；不做 5.1 与 HRTF |
| 解耦 | 音频只读仿真状态，事件经无锁队列投递；**音频绝不回写玩法** |

### 15.5 预算

| 项 | 上限 |
|---|---|
| 音频线程 | ≤1.5 ms |
| 活跃 voice | ≤64 |
| 音频内存 | ≤200 MB |
| 同类丢弃率 | <5%（稳态） |
| 音乐/氛围 | 流式，不常驻 |

### 15.6 资产规范

| 项 | 规格 |
|---|---|
| 采样率 | 48 kHz |
| 格式 | 16-bit；短音 ADPCM，长音 Vorbis |
| 循环 | 无缝循环点，-60dB 对齐 |
| 命名 | `sfx_<系统>_<对象>_<变体>`、`mus_<状态>_<层>` |
| 变体 | 常用音 ≥3 变体，避免机枪感 |
| 授权 | 每个资产登记来源与许可，进 `AssetManifest.csv` |

### 15.7 工具与验收

- `BTBAudioAudit`：记录 voice 峰值、丢弃率、各总线电平、音频线程耗时 → `audio.csv`。
- P3 验收（满编交火 60s）：音频线程 ≤1.5ms、voice 峰值 ≤64、稳态丢弃 <5%、limiter 触发 <1%。

### 15.8 与统计模式的关系

统计模式下的舰队不出声。玩家靠近唤醒时，声音需在 200ms 内由 bed 平滑过渡淡入，不能"忽然炸响"。

---

## 16. 迁移范围：功能与操作

### 16.1 玩家可见功能

| 模块 | 功能 | 玩法要点 | 优先级 | UE 实现要点 |
|---|---|---|---|---|
| Building | 方块建造 | 网格吸附、旋转、热键栏 | P1 | ISM 实例 + 网格化 |
| Building | 构型存读 | 构型 JSON、命名、目录 | P1 | DataAsset + 转换器 |
| Building | 建筑编辑器 | 据点建筑、地基支撑、逐块耐久 | P2 | 复用建造管线 |
| Building | 机库 | 舰队编成、部署 | P3 | DataAsset |
| Power | 供电网络 | 发电机/负载/中继，按单位分配 | P1 | CSR + `FPowerSolver` |
| Flight | 悬浮飞行 | Space 切换悬浮，Q/E 升降，WASD 平移 | P1 | 6DOF 控制器 |
| Flight | 推力预算 | 六向推力、质量、余量 | P1 | `FThrustModel` |
| Combat | 炮塔索敌 | 射程内最近可见部件、遮挡、冷却 | P2 | 宽相 + 预算 |
| Combat | 伤害与断连 | 命中扣耐久、断连接、连通分量重组 | P2 | `FDamageResolver` |
| Combat | 敌舰 AI | 索敌、避障、编队、推进 | P2 | 行为树 + 预算 |
| Siege | 据点防守 | 波次、部署、返航、结算 | P3 | 状态机 + DataTable |
| Weather | 天气事件 | 陨石雨/龙卷风，15s 预警，40%/60s | P3 | Niagara + 物理风场 |
| World | 流式世界与本轮数据持久化 | 地形 chunk、建筑、敌人部署及改动重载 | P3 | World Partition + 本轮会话状态 |
| Salvage | 残骸回收 | 残骸寿命、货舱、返航结算 | P3 | 池 + 事件 |
| Presentation | HUD | 血量、威胁、通知、名条 | P2 | UMG + ViewModel |
| MainMenu | 主菜单/设置 | 场景选择、示例基地、画质 | P2 | UMG |
| Simulation | 双模式 | Exploration / Siege | P3 | 模式切换 |
| **Audio** | **音频系统** | 全新增，见 §15 | P2 起步 / P3 达标 | Submix + MetaSounds |

### 16.2 操作映射（以源码为准）

| 操作 | 当前（Unity） | 源码依据 |
|---|---|---|
| 移动 | W / A / S / D | `InputManager`、`CameraController` |
| 升降（飞行） | Q / E | `HoverFlightController:136,141` |
| 旋转选中块（建造） | Q / E | `BuildManipulation:244,249` |
| 切换悬浮 | Space | `ControlUnit:436` |
| 加速 | Shift | 代码内 `shiftKey` |
| 视角 | 右键拖拽 | `CameraController:79-80` |
| 缩放 | 滚轮 | `CameraController:113` |
| 选择 / 放置 | 左键 | `BuildManipulation` |
| 删除 | Delete | `BuildManager:214` |
| 撤销 / 重做 | Ctrl+Z / Ctrl+Y | `BuildManager:225,230` |
| 战斗接管 / 返回观察 | Tab / Alt | `InputManager:73,117,262` |
| 开发工具 | Ctrl+Alt | `InputManager:102` |
| HUD 面板 | F1 / F2 | `CombatHudPanels:124,130` |
| 菜单 / 返回 | Esc | `MainMenuController:95` |

**两个必须注意的细节**

1. **`Assets/InputSystem_Actions.inputactions` 是 Unity 默认模板**（Player/UI 两张表，Move/Look/Attack/Interact/Crouch/Jump…），**不是本项目真实绑定**。真实绑定写在代码里（46 处 `Keyboard.current`、26 处 `Mouse.current`）。迁移时不要照抄这个模板。
2. **Q/E 有双重语义**：飞行时是升降，建造时是旋转。Enhanced Input 里必须按上下文（Gameplay Mode / Build Mode）切映射上下文，不能绑成同一个 Action。

### 16.3 明确不在本次范围

| 项 | 原因 |
|---|---|
| 旧存档兼容 | 格式不迁移，见 §9 |
| 手柄 / 触屏完整支持 | 当前无绑定，属新增需求（见待确认 Q10） |
| 多人联机 | 现有 `com.unity.multiplayer.center` 仅装未用 |
| 移动平台 | 目标为 Windows x64 |

---

## 17. 输入抽象层（Q10 + Q11）

### 17.1 一条路径

**玩家、AI、回放三者都只产出 `FInputFrame`，仿真核只消费 `FInputFrame`。**

```
玩家设备 ──→ Enhanced Input ──┐
AI 决策   ──→ 模拟输入 ───────┼──→ FInputFrame ──→ 仿真核 Phase A
回放      ──→ 事件流 ─────────┘
```

这么做的四个理由：

1. **一致性**：AI 受与玩家相同的输入约束（量化、延迟、可用性），不会出现"AI 能直接改状态"的隐性作弊。
2. **可回放**：输入流即完整回放，不需要记录 AI 内部状态。
3. **可测试**：单测直接喂 `FInputFrame`，不用启动 AI 或模拟设备。
4. **夹具合法**：L1 满编交火用 AI 驱动，但走同一路径，验收结论对玩家同样成立。

### 17.2 数据结构

```cpp
struct FInputFrame {                 // 每单位每固定步一份，POD
    int8  MoveX, MoveY;              // -127..127
    int8  LookX, LookY;
    uint8 Throttle;                  // 0..255
    uint16 Buttons;                  // 位掩码：悬浮/开火/交互/加速…
    uint8 Mode;                      // Gameplay / Build
    uint8 Pad;
};                                   // 8 字节
```

- **量化到整数**：保证跨平台与回放的位一致，避免浮点输入差异。
- 每单位一个环形缓冲（深度 4），支持 2 帧输入延迟与回滚。

### 17.3 输入源

| 源 | 实现 | 约束 |
|---|---|---|
| 玩家 | Enhanced Input → 量化 | 键鼠默认；Action 与物理键解耦，可在 UI 改键（Q10） |
| AI | 决策输出 → 量化 | **禁止直接改 `FUnitData`**，只能产出 `FInputFrame` |
| 回放 | 记录帧 → 顺序喂入 | 用于调试、验收与 bug 复现 |

### 17.4 模式与映射上下文

| 模式 | 绑定 |
|---|---|
| Gameplay | WASD 平移、Q/E 升降、Space 悬浮、左键开火、Shift 加速 |
| Build | WASD 移动光标、Q/E 旋转、左键放置、Delete 删除、Ctrl+Z/Y 撤销重做 |

- 两个 Mapping Context 互斥切换；`FInputFrame.Mode` 参与确定性（同一输入在不同模式下语义不同，必须记录）。
- **改键**：存 `UBTBInputSettings`（SaveGame），UI 可改，重启保留。

### 17.5 验收

| 项 | 判据 |
|---|---|
| 同源性 | AI 与玩家走同一 `FInputFrame` 路径（代码审查 + 单测） |
| 回放一致性 | 纯逻辑状态 hash 一致，Chaos 用 §8 的事件和容差检查 |
| 成本 | 40 舰的 AI 输入生成 ≤0.3ms/帧（计入 §3.3 的 AI 预算 2.4ms） |
| 改键 | 任意 Action 可重绑，重启后保留 |

---

## 18. 跨引擎共享数据（技术约定）

纲领 §12 定了"什么同步"的策略，这里定"怎么同步"。

### 18.1 单一数据源

`built-to-break-shared/` 作为**独立仓库**，两端以 submodule 引入，不放任一引擎工程内：

```
built-to-break-shared/
├── blocks.csv          # 方块定义（质量/耐久/推力/耗电）
├── damage.csv          # 伤害与爆炸参数
├── waves.csv           # Siege 波次编成
├── economy.csv         # 资源与成本
├── designs/*.design.json # 玩家构型（双端可读）
└── schema/*.json       # 列定义与校验规则
```

### 18.2 导入与校验

| 端 | 导入器 | 校验 |
|---|---|---|
| Unity | Editor 脚本（现有 `BlockCsvAuthoring` 改造） | 按 schema 校验列与类型 |
| UE | `BTBImportShared` Commandlet | 同一份 schema 校验 |

**一致性判据**：两端导入后各自计算内容 hash（行数 + 关键列校验和）。hash 不一致 → CI 红，不允许合并。

### 18.3 禁止事项

- ❌ 把数值硬编码进任一端代码
- ❌ 在两端各维护一份 CSV（必然漂移）
- ❌ 为了"先跑起来"临时改一份再补回（会产生静默分叉）
