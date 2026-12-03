# P3 当前状态（2026-12-03，运行时场景轮）

本轮在规则核心之上接通了**运行时攻城场景**：`ABTBSiegeStage` 在真实 UE 世界里搭起 Meridian 灰盒四机库基地，按净空选槽并扣费部署两艘 Finch，用 `FWaveDirector` 生成真实 Chaos 敌舰，击毁后走返航待结、入账与下一波，核心血量归零判负。`run-p3-siege.ps1` 冒烟在 4.2 s 内依次验证部署、两波、结算与失败。

P3 出口**未签**。仍缺跨引擎逐项对照、正式机库外壳/门、返航飞行航线、40 舰、音频预算、M9 与 `BTBSoak`/`BTBTrend`。规则核心与运行时冒烟的原始证据见 [P3 规则核心归档](Results/2026-12-03-p3-rules/index.md)；42 项 `BTB.*` 自动化全绿。

## P3 ParityMatrix 行状态

| ID | 内容 | 本轮 | 剩余 |
|---|---|---|---|
| S01 | 守波、部署、返航 | **运行时切片通过（灰盒）**：4 机库/2 可用、2 艘 Finch 净空部署、2 波真实 Chaos 敌舰、击毁→返航→待结入账、核心毁坏判负；脚本冒烟通过 | 正式机库外壳与门、返航飞行航线、Meridian 正式场景、Unity 运行时对照 |
| B04 | 机库部署 | **规则 + 实机部署**：偶尺码外壳/费用/校验、Finch 净空、泊位扫描；运行时重库通过、升库拒绝且不扣币（475/舰） | 机库外壳实例化、门/改造、真实机库模块、Unity 运行时对照 |
| X01 | 两种模式切换 | **模式流核心完成**；`ABTBSiegeGameMode` 已作为单图攻城宿主运行 | Additive 关卡加载/卸载、共享服务与旧场景对象释放、Unity 运行时对照 |
| T01 | 天气调度 | P1 已完成调度核心 | 天气表现与场景（P3） |
| R01 | 回收与货舱持久化 | 未开始 | 货舱容量/持久化、返航入账 |
| R02 | Bots 移动母舰返航 | 未开始 | 母舰接近/停靠/取消恢复 |
| W01 | 地形与建筑流送 | 未开始 | 区域出入与返回无重复生成 |
| W02 | 地形改动会话内持久化 | 未开始 | 同轮卸载重载保留、退出重置 |

## 本轮建立的规则核心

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

## 运行时攻城场景

`ABTBSiegeStage`（`Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp`）把四套核心接进真实世界，`ABTBSiegeGameMode` 负责环境、镜头与 `-BTBSiegeSmoke` 断言。

- **基地**：按 [MeridianHangars.json](Fixtures/MeridianHangars.json) 放置 4 个灰盒机库泊位与 8×8×8 m 核心；机库只画地板标记，不生成外壳与门。
- **部署**：用 `FHangarRules::FindDeploymentSlot` 对 Finch 包围盒选槽，`GetHangarDockTransform` 落位，生成后 `Match.TrySpend`；冒烟实测槽 0/2（重库）成功、槽 1（升库）以“净空不足”拒绝且余额不变；每舰 95 部件 × 5 = 475 币。
- **波次**：`BeginWave` 后导演按 1 s（冒烟配置）延迟/间隔在 130 m 环带生成真实 `ABTBVehicle`，`FFleetPilot` 追踪核心并按 2 s/600 伤害攻击核心；击毁经真实 `ApplyWeaponHit`→耐久→驾驶舱销毁。
- **返航**：清波进入 `Returning`，2 s 后 `CompleteReturn` 入账；冒烟为 2,050 + 2×120 + 350 = **2,640** 币，且只结算一次。
- **失败**：核心血量归零 → `Match.LoseBase()`、清空来袭者、`Defeat`；冒烟在第 2 波用 `ApplyBaseDamage` 走同一路径。
- **边界**：没有机库外壳/门/改造、返航飞行航线、炮塔对射与正式基地建筑；敌人武器是核心扣血的简化模型，不是炮塔弹道。

冒烟时间线（`siege-smoke.json`）：0.00 初始化 → 0.17 两舰部署 → 0.17 第 1 波 → 1.17/2.17 生成 2 艘 → 2.17 清波 → 4.17 结算 2,640 → 4.17 第 2 波 → 4.17 判负。

## 本轮验收命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

结果：42/42 `BTB.*` 自动化成功，0 Failed，0 Error（新增 `BTB.Siege.Match`、`BTB.Siege.WaveDirector`、`BTB.Siege.Hangar`、`BTB.Sim.GameModeFlow`）；攻城冒烟 PASS，报告见 [siege-smoke.json](Results/2026-12-03-p3-rules/siege-smoke.json)。日志与探针数据见 [P3 规则核心归档](Results/2026-12-03-p3-rules/index.md)。

## 明确剩余

1. **正式资产与场景**：机库外壳实例化与滑门、改造/换购、返航飞行航线与停靠、Meridian 正式基地蓝图与关卡；当前是灰盒泊位与 2 s 定时返航。
2. **跨引擎数值对照**：B04 的扣费与编成、S01 的波次时序/奖励、X01 的场景生命周期仍需固定 Unity 提交的运行时采样。
3. **X01 场景切换**：`ABTBSiegeGameMode` 是单图宿主；Additive 探索/攻城关卡加载、卸载与共享服务释放未接。
4. **P3 其余四行**：R01 货舱持久化、R02 Bot 母舰返航、W01 世界流送、W02 地形改动持久化均未开始。
5. **P3 预算门禁**：40 舰 60 s×3、断裂突发、音频 ≤1.5 ms/≤64 voice/丢弃 <5%、`BTBSoak`/`BTBTrend` 接入 CI、M9 统计模式与完整回放 hash 未测。
6. **天气表现（T01）**：调度核心已在 P1 完成，Niagara/物理风场与场景接线仍在 P3。

## 结论

- **P3 规则层 + 攻城运行时切片：可交付**。42 项自动化与攻城冒烟覆盖了部署、波次、返航结算与失败路径。
- **P3 出口：未签**。缺少正式机库/返航表现、跨引擎对照与预算门禁；下一批应补机库外壳与返航停靠，再跑 40 舰与音频预算。
