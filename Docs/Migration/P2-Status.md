# P2 当前状态（2026-12-03，验收轮）

本轮把 P2 从“可玩循环探针”推进到 **UE 侧垂直切片门禁**：统一输入帧、真实断裂、Chaos 碰撞伤害、炮塔索敌、避障、UMG 主菜单/HUD、音频总线与 SFX、四项 P2 工具、大舰加载、20 舰满编交火和 30 秒 demo 均已落地并有实测证据。

按 P2 门禁加权，本轮开始时约 **12–18%**，当前约 **88%**。未到 100% 的原因不是 UE 侧功能空缺，而是三类验收仍未闭环：**Unity 跨引擎数值/行为对照**、**正式资产流式与打包**、**P3 口径的 40 舰/音频/回放预算**。完整数据见 [P2 验收归档](Results/2026-12-03-p2/index.md)。

## 门禁逐项

| P2 出口门槛 | 状态 | 证据 | 剩余 |
|---|---|---|---|
| 一舰端到端可玩循环 | **UE 侧达成（约 85%）** | 真实地图胜利/重开/失败/重开；UMG HUD/菜单；统一 `FInputFrame`；碰撞伤害 290 次命中/2,859 J；运行时断裂 1 碎片/保留 93 部件；音频实际播放 | Unity 行为/数值对照、人工 PIE 手感、音频线程预算 |
| 大舰加载 ≤10 s | **通过** | [1,129 部件 HeavyFinch：34.52 ms](Results/2026-12-03-p2/index.md#2-大舰加载-10-秒) | 正式网格/贴图流式、cook/打包加载未测 |
| 20 舰满编 @60 FPS | **通过（灰盒满编）** | 3×60 s：P95 10.666–10.724 ms，GPU 4.75–4.78 ms，显存 584.7–588.6 MB，超预算帧 0.017% | 40 舰 L1 属 P3；正式特效/材质未纳入 |
| M10/M11 簇重建与原生路径对照 | **完成决策** | 16 簇/舰、三角面降 88.0%、构建 0.80 ms；保留原生 ISM（[D-21](DecisionLog.md)） | 触发条件满足后再启用簇网格（P3） |
| `BTBPerfCapture` / `BTBMemProbe` / `BTBScreenshotDiff` / `BTBDeterminism` | **4/4 可用** | 自动 trace 9.4 MB；mem.csv/perf.csv；截图差异自测；双实例 0 cm 偏差 | 完整回放 hash（P3）、Insights 人工分析 |
| 音频总线 + 基础 SFX | **可用** | 六总线、64 voice 限流/抢占/虚拟化、CombatIntensity 混音、5 种 48 kHz 合成 SFX | P3：≤1.5 ms、≤64 voice、丢弃 <5%、资产清权 |
| UI 架构定稿 + 关键界面 | **达成（约 90%）** | UMG ViewModel + 路由 + 样式设置；HUD 生命/目标/锁定/悬浮/胜负/屏幕标记；主菜单构型库/画质/继续 | UMG 资产化、美术升级、完整改键 UI |
| 可展示 demo / 关键截图 | **通过** | 30 s MP4、菜单、HUD 与胜利/失败节点截图保存在 gitignored 的 `LocalArtifacts/P2/`；生成入口 `run-p2-demo.ps1` | 人工观感评审 |
| ParityMatrix P2 行 | **8/8 UE 侧实现** | B03/C01/C02/K01/C03/U01/U02/A01 已更新 | 每行 Unity 运行时逐项对照待采样 |

## 已建立的系统

### 输入与玩法

- `BTB::Input::FInputFrame`（8 字节）是玩家、AI、回放的唯一命令入口；玩家键鼠和 `FFleetPilot` 都只填这一结构。悬停是边沿量，避免“按住”语义误切换。
- `ABTBVehicle`：设计装配、Chaos 复合刚体、供电/悬浮注册、`ApplyInputFrame`、碰撞事件→部件映射→`FContactDamageResolver`→耐久、`FractureDestroyedParts`（保留驾驶舱组、碎片继承质心速度/角速度、保留体供电/悬浮重注册）。
- `BTB::Combat::FTurretTargetSelector`：射程粗筛、驾驶舱优先、6 向船体采样、前后遮挡、最近可见面、16 次/帧 FIFO 预算、冷却。
- `BTB::Nav::FNavigationQuery`：AABB 扫掠、最深水平逃逸、饱和保守阻断、清障恢复；`ABTBVehicle` 提供世界 Overlap/Sweep 适配。
- `BTB::Build::FStructureSupportSolver`：连通组 + 地基锚点 + 失撑碎片分支 + 可拆除边界。

### UI

- `UBTBViewModel` / `UBTBHudViewModel`：格式化与可见性规则，不访问世界。
- `UBTBRouterSubsystem` + `BTB::UI::FScreenStack`：MainMenu / Gameplay / Pause 栈式路由。
- `UBTBUISettings`（Project Settings / Game.ini）驱动颜色与字号；HUD 与主菜单均为 C++ 构造的 UMG 控件，无需蓝图资产。
- `ABTBPlayableGameMode` 拥有 Menu/Playing/Won/Lost 流程；Esc 暂停可返回，Resume 保留同一玩家舰。

### 音频

- 新模块 `BTBAudio`：`UBTBAudioSubsystem` 创建 Master/SFX/UI/Music/Ambience/Voice 六条 Submix 总线；`FVoiceLimiter` 按类限流、优先级抢占、虚拟态；`FCombatMixer` 按 CombatIntensity 压低音乐/氛围并提高 SFX 压缩。
- 64 槽 `UBTBSynthWave` 池，5 种 48 kHz 合成 SFX（Fire/Hit/Explosion/UI/Hover），不引入未清权音频资产。

### 工具与基准

| 入口 | 用途 |
|---|---|
| `ABTBFleetEngagementGameMode` + `run-p2-engagement.ps1` | 20 舰、80 炮塔满编交火，P95/GPU/显存/开火计数 |
| `ABTBBenchGameMode -BTBBench=load` + `run-p2-load-test.ps1` | 1,129 部件大舰加载 |
| `ABTBBenchGameMode -BTBBench=cluster` + `run-p2-cluster.ps1` | M10/M11 簇数据与原生路径决策 |
| `-BTBMemProbe` / `-BTBPerfCapture` + `run-p2-tools.ps1` | 内存/显存/对象采样，P95/尖峰自动 trace |
| `run-determinism.ps1` | 双实例同输入 180 步确定性 |
| `btb-screenshot-diff.py` | 固定机位截图差异、PSNR、差异图、自测 |
| `-BTBDemo` + `run-p2-demo.ps1` | 30 秒自动演出、抓帧、MP4 编码 |

## 本轮验收命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-trial-smoke.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-engagement.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-load-test.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-cluster.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-tools.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-determinism.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p2-demo.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

额外运行观察（非 P2 门禁）：`-BTBCollisionSmoke`、`-BTBFractureSmoke`、`-BTBNavigationSmoke`、`-BTBMenuSmoke` 均返回 0，日志摘录见 [evidence.txt](Results/2026-12-03-p2/evidence.txt)。编辑器 PIE 退出回归 `MigrationEditor.PIEExit` 通过（rooted GameInstance 对象 0，无 `!IsRooted()` 断言）；运行时 Submix 的 Outer/Root 修复见 D-25。

## 明确剩余

1. **Unity 运行时对照**：B01/B02/B05/P01/F01/F02 的 P1 遗留项与 C01/C02/K01/C03/U01/U02 的 P2 新增项都需要固定 Unity 提交的运行时数值/事件对照；当前只有 UE 侧实现与自动化/实机证据。这是 P2 尚不能签“完整对齐”的主因。
2. **正式资产**：大舰加载与 20 舰交火仍是引擎立方体灰盒；外部网格/材质/贴图流式、PSO 预热、cook 包体加载未纳入 10 s 预算。
3. **P3 口径**：40 舰 L1（3×60 s、33 ms 单帧、0.5% 尾部）、音频 ≤1.5 ms/≤64 voice、`BTBSoak`/`BTBTrend`、M9 统计模式与完整回放确定性不在 P2。
4. **B03 世界层**：支撑求解与拆除边界已实现；世界建筑注册、地形支撑刷新和 Outpost/Hangar 规则仍属后续批次。
5. **UI/手感**：C++ UMG 架构已定稿，但无美术资产、无正式 UMG 资产、无手柄/改键界面；键鼠手感仍需人工 PIE 检查。
6. **工具边界**：`BTBPerfCapture` 的 trace 已生成但未做 Insights 人工热点分析；`BTBDeterminism` 是容差双实例模式，不是完整输入录像回放。

## 结论

- **P2 UE 侧垂直切片：通过（88%）**。20 舰 60 FPS（P95 10.666–10.724 ms）、大舰加载、M10/M11 决策、四项工具、音频、UMG 与 demo 均有可复现证据。
- **P2 完整出口：暂不签**。缺少 Unity 跨引擎逐项对照与正式资产流式；这两项需要在真实 Unity 运行时和正式资产就位后补测，不能用灰盒数据替代。
