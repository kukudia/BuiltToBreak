> **【已归档 2026-12-03】** 本文件是 UE **5.8.4** 的 10 日 Spike 计划，写于引擎决策变更之前。
> 现行决策为 **UE 5.9 Preview**（见 BuiltToBreak-UE-Migration-Charter.md §0）。
> 保留原因（二合一）：
> 1. **回退预案**：若 5.9 Preview 出现严重问题，可退回 5.8.4 执行同一套 Spike。
> 2. **对照组设计**：其"V0 忠实复刻 / V1 数据导向"的 A/B 实验结构已抽入 P0 任务书（技术路线 §12）。
> 本文不再维护，引用时请注明版本。

---
# UE 5.8 舰队规模验证 Spike（10 个工作日）

> 目的：用最小代价回答一个问题——**UE 5.8 在 20 舰 / 1,900 模块 / 80 炮塔这一档，能不能稳定跑进 16.67 ms（60 FPS）？**
> 结论只用于「换不换引擎」的决策，不用于产出可玩版本。

---

## 1. 为什么测这一档

Unity 现有基线（`Docs/Validation/2026-12-02-fleet-scale.md`，同机 Ultra 5 225H + RTX 3070）：

| 规模 | P50 | P95 | 帧率 |
|---|---:|---:|---|
| 1v1（2 舰） | 8.33 | 9.24 | 120 上限 |
| 5v5（10 舰） | 9.93–11.33 | 13.31–14.77 | ~90 |
| 10v10（20 舰） | 24.8–25.2 | **39.65–41.19** | **36.6** |

主线程归因（20 舰，每物理步）：AI 推进 6.46 ms、重叠/脱困 4.50 ms、导航投射 1.26 ms、包围盒 1.16 ms。

**瓶颈是 CPU 成对检测，不是渲染。** 所以 Spike 只复刻这条 CPU 路径，不碰美术、UI、VFX、体素地形。

---

## 2. 范围

### 做
- 1 艘 Finch（95 模块、4 炮塔）→ 20 艘 = 1,900 模块、80 炮塔
- 悬停飞行 + 推进（移植 `FlightControlMath` / `HoverFlightController`）
- 近场避障：V0 忠实复刻 `NavigationObstacleQuery.TryGetOverlapEscape` 的成对精确检测；V1 数据导向版
- 炮塔索敌桩（共享包围盒 + 可见性射线，按 5.9 文档里的逻辑简化）
- 帧时间采样与分位数统计

### 不做
- 体素地形、世界流式、建筑、电力、天气、UI、音频、存档、材质质量、蓝图热路径
- 不以 Blueprint 实现任何热点逻辑（全部 C++）
- 不使用 UE 5.9 预览版（实验性 MCP、2027 才正式发布）

---

## 3. 测试场景（对齐 Unity 基线）

| 项 | 值 |
|---|---|
| 引擎 | UE **5.8.4**（`D:\Epic Installs\UE_5.8`） |
| 工程 | `D:\git_projects\UE\FleetSpike`（Blank C++，Git LFS） |
| 分辨率 | 1280×720 窗口化，VSync 关，`t.MaxFPS 120` |
| 画质 | 关闭 Lumen/Nanite/TSR 之外的高开销项，固定 Scalability 4，与 Unity PC 档对齐 |
| 相机 | 固定 `(0,104,-155)`，看向 `(0,20,0)`，FOV 64° |
| 双方 | 相距 48 m，横向展开 |
| 随机种子 | `FRandomStream(4721)` |
| 采样 | 预热 6 s + 稳定 22 s，每档 3 轮，轮换顺序 |
| 构建 | Shipping 与 Development 各一份；数据以 Shipping 为准 |
| 舰体 | 耐久放大 100 倍，避免提前击毁导致负载变化（同 Unity 夹具） |

---

## 4. 两套实现（关键对照）

### V0 · 忠实复刻
把 `TryGetOverlapEscape` 的循环原样翻成 C++：每舰查外部形状 → 每个候选与本舰有效碰撞体逐对精确穿透检测 → 计算脱困方向与制动。不做共享、不做预剔除、不并行。

**意义**：测「只是换语言/运行时」能拿回多少。C# Mono → UE C++ 通常有 2–5 倍，但 Unity 的 `Physics.OverlapBox` 本身也有开销，结果不预判。

### V1 · 数据导向
同一行为契约下的优化版：
1. 每个物理步生成一份**船体快照**（形状、包围盒、变换），全舰共享，不重复查询 Unity/UE 场景
2. **包围盒预剔除**：确定不相交的形状对不进精确检测
3. **空间网格**：近场只查邻格
4. `ParallelFor` 按舰并行，结果按固定顺序合并

这与你们文档里已经写下的「第一项优化实验」是同一方案，因此结论可回灌 Unity。

---

## 5. 度量

| 指标 | 工具 | 对齐对象 |
|---|---|---|
| 端到端帧时间 P50/P95/P99 | 自写 C++ 采样器（`FPlatformTime::Seconds`，逐帧 CSV）+ `-fpschart` 交叉验证 | Unity 九场分位数 |
| Game 线程 | `stat unit` / `stat game` | FixedUpdate 脚本 9.77 ms |
| 物理步 | `stat physics` + Insights | 1,100+ 固定步 |
| GPU | `stat gpu`、`ProfileGPU`、`-trace=gpu` | Unity 未采集，本次补上 |
| 装配/生成 | 自写计时 | Unity 477.5 ms（20 舰） |
| 每系统归因 | Unreal Insights（`-trace=cpu,gpu,frame,bookmark`） | Unity 标记 |

采样器要求：每帧记录 `delta`，输出 CSV（frame, ms），脚本算 P50/P95/P99 与超 16.67 ms 占比。不要用平均值代替。

---

## 6. 日程

### 第 1 周

| 日 | 任务 | 产出 |
|---|---|---|
| D1 | 建 C++ 工程、Git LFS、固定分辨率/帧率、搭帧时间采样器 | 空场景可出 CSV |
| D2 | 导入 Finch FBX，两版装配：95 个 StaticMeshComponent vs 按材质合并 ISM；20 舰并排 | 绘制调用数、GPU 时间、生成耗时 |
| D3 | 移植飞行/悬停/推进到 C++，20 舰平飞 | 可操控的 20 舰编队 |
| D4 | 物理：无重力、简化复合碰撞、开子步进；测 20 刚体 × ~95 形状 | 物理步基线 |
| D5 | **Gate 1**：无避障的 20 舰跑分 | 数据 + 是否继续 |

### 第 2 周

| 日 | 任务 | 产出 |
|---|---|---|
| D6–D7 | V0 忠实避障落地，接炮塔桩 | V0 数据 |
| D8–D9 | V1 快照 + 包围盒 + 网格 + 并行 | V1 数据 |
| D10 | 3 轮 × 两档 × 两版本；Insights；写决策备忘 | 结论 |

**硬性时间盒**：D10 结束即停，不允许顺手做地形或 UI。

---

## 7. 验收门槛（全部满足才算通过）

| 门槛 | 时点 | 指标 | 通过 |
|---|---|---|---|
| G1 | D5 | 20 舰、无避障、Game 线程 | ≤ 8 ms |
| G2 | D9 | 20 舰、V1 避障、Game 线程 | ≤ 6 ms |
| G3 | D10 | 20 舰、Shipping、端到端 P95 | **≤ 16.67 ms** |
| G4 | D10 | V1 相对 V0 | ≥ 30% 提升（否则说明算法不是主因） |

### 提前终止条件
- D5 的 G1 超过 12 ms → UE 的每对象/物理开销已吃掉预算，停止
- D7 的 V0 端到端 P95 超过 Unity 的 2 倍（> 80 ms）→ 停止

---

## 8. 决策规则

| 结果 | 判定 | 行动 |
|---|---|---|
| G1–G4 全过 | UE 有真实余量 | 进入 6 周垂直切片（Siege 单局），仍不做全量移植 |
| 仅 G3 未过（17–22 ms） | UE ≈ Unity | 不换；把 V1 回灌 Unity |
| G3 > 22 ms 或 G1 失败 | UE 更差 | 不换，结论写进备忘 |

同时记录一个数：**Spike 覆盖了哪些系统、占总移植工作量的百分比**，用于反推全量成本（Spike 10 天 ≈ 舰船+避障+炮塔，约占总量的 15–20%）。

---

## 9. 风险与预案

| 风险 | 预案 |
|---|---|
| Chaos 与 PhysX 行为差异导致脱困逻辑不同 | 用简化形状；记录接触数/穿透深度差异；只比 CPU 成本，不比手感 |
| 引擎版本 API 变化 | 锁定 5.8.4，不升 5.9 |
| 采样口径不一致（编辑器 vs 独立版） | 只用 Standalone；`-game -windowed -ResX=1280 -ResY=720` |
| Spike 变移植 | 时间盒 + 范围清单，超出即拒 |
| 机器热降频 | 插电、关后台、每轮间冷却 60 s，记录首末轮差异 |
| 单机结论不代表目标机 | 记录型号；若目标机更弱，按比例留 30% 余量 |

---

## 10. 交付物

1. `FleetSpike` 工程（含两套避障实现与采样器）
2. 原始 CSV + Insights trace + `-fpschart` 输出
3. 一页决策备忘：UE V0/V1 vs Unity 的对照表、G1–G4、go/no-go
4. 若 no-go：V1 方案回灌 Unity 的改动清单（共享快照、包围盒剔除、网格、并行）

---

## 11. 启动命令参考

```powershell
# 编辑器
& 'D:\Epic Installs\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe' `
  'D:\git_projects\UE\FleetSpike\FleetSpike.uproject'

# 独立版（Shipping）
& 'D:\git_projects\UE\FleetSpike\Binaries\Win64\FleetSpike-Win64-Shipping.exe' `
  -game -windowed -ResX=1280 -ResY=720 -nosound `
  -ExecCmds="t.MaxFPS 120,r.VSync 0" -fpschart
```
