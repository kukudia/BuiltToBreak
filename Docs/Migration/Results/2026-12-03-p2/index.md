# P2 验收归档（2026-12-03）

本页保存 P2 出口门禁的原始数据、复现命令和结论。所有运行使用本机 UE 5.9.0 / CL 60738873，DX12 / SM6，1280×720，RTX 3070（驱动 621.01），32 GB RAM。原始 JSON/CSV 与本目录文件一一对应，日志保存在 `Saved/Logs/` 并在此引用；PNG/MP4 等大媒体保存在 gitignored 的 `LocalArtifacts/P2/Acceptance/`。

## 1. 20 舰满编交火

- 场景：10v10 Finch，95 部件/舰，共 1,900 部件；80 座炮塔全部自动索敌并开火；伤害耐久 ×100，保证 60 秒窗口内负载不衰减。灰盒满编：粒子/尾迹/命中特效与正式材质尚未纳入，属资产阶段。
- 预热 6 秒，采样 60 秒，3 次独立运行；AI 通过统一 `FInputFrame` 驱动，与玩家同路径。
- 门禁：20 舰 P95 ≤12.00 ms（纲领 §3.1）；单帧 33 ms 是 40 舰 L1 的 P3 口径，此处只报告。

| 轮次 | P95 ms | P99 ms | 最大 ms | GPU ms | 显存 MB | 命中/开火 | 超 16.67 ms 占比 | 结果 | 原始数据 |
|---:|---:|---:|---:|---:|---:|---:|---:|---|---|
| 1 | 10.682 | 10.939 | 28.861 | 4.753 | 584.7 | 9,780 | 0.017% | PASS | [r1](engagement-20-r1.json) |
| 2 | 10.724 | 10.962 | 27.249 | 4.776 | 588.6 | 9,184 | 0.017% | PASS | [r2](engagement-20-r2.json) |
| 3 | 10.666 | 10.894 | 26.704 | 4.765 | 584.7 | 9,304 | 0.017% | PASS | [r3](engagement-20-r3.json) |

复现：

```powershell
./Tools/Migration/run-p2-engagement.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

三轮 P95 10.666–10.724 ms，均低于 12.00 ms；平均 FPS 约 93。最大单帧 26.7–28.9 ms，低于 P3 的 33 ms 尾部参考线；超 16.67 ms 帧占比 0.017%，低于 L1 的 0.5% 参考线。三次均由脚本 `run-p2-engagement.ps1` 生成，汇总见 [summary](engagement-20-summary.json)。

## 2. 大舰加载 ≤10 秒

样本 `HeavyFinch.design.json` 为 12 份 Finch 拼接的 1,129 部件灰盒大舰（仅保留一个驾驶舱）。解析、装配、Chaos 复合体、实例化与供电/悬浮注册全部计入。

| 部件 | 解析 ms | 装配+注册 ms | 总计 ms | 预算 ms | 结果 | 原始数据 |
|---:|---:|---:|---:|---:|---|---|
| 1,129 | 12.98 | 21.54 | **34.52** | 10,000 | PASS | [load-heavy-finch.json](load-heavy-finch.json) |

复现：

```powershell
./Tools/Migration/run-p2-load-test.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

边界：当前为引擎基础立方体灰盒，没有外部网格/贴图流式；正式资产流式与打包 cook 仍是 P3 前的剩余项，不能把 29 ms 当作正式资产加载预算。

## 3. M10/M11 簇重建对照与决策

对 Finch 95 部件构型做 8³ 簇划分与贪心共面合并：

| 指标 | 数值 |
|---|---:|
| 占用格 | 592 |
| 簇数/舰 | 16 |
| 三角面/舰 | 856 |
| 逐块三角面/舰 | 7,104 |
| 三角面降幅 | 88.0% |
| 20 舰簇数 / 三角面 | 320 / 17,120 |
| 构建耗时 | 0.797 ms |
| M10 目标（三角面 ≥70%、簇 ≤实例 1/5） | 通过 |
| 决策 | **保留原生 ISM**（`native-ism-retained`） |

20 舰满编 P95 10.76–11.51 ms 与 GPU 4.8 ms 均在预算内，没有触发“实例更新/提交是瓶颈”的启动条件，因此本阶段不切换簇网格渲染；`FClusterBuilder`、`FClusterDirtyQueue` 作为数据侧能力与 P3 触发预案保留。触发条件与完整理由见 [DecisionLog D-21](../../DecisionLog.md)。

复现：

```powershell
./Tools/Migration/run-p2-cluster.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

原始数据：[cluster-finch.json](cluster-finch.json)。

## 4. P2 工具

| 工具 | 证据 | 验收点 |
|---|---|---|
| `BTBMemProbe` | [mem.csv](mem.csv)，9 个采样，峰值物理 2,931.7 MB、显存 610.7 MB、对象 59,046 | `-BTBMemProbe` 自动采样，CSV 表头+行；`BTB.MemProbe.Start/Stop` 控制台命令 |
| `BTBPerfCapture` | [perf.csv](perf.csv) 828 帧；`Saved/BTBTools/PerfCapture/capture-*.utrace` 9.4 MB | P95/单帧阈值触发，带 `cpu,gpu,counters,frame` 的 Insights trace，10 秒冷却去重 |
| `BTBScreenshotDiff` | [score.json](screenshot-diff-score.json)、[自测](screenshot-diff-self-test.json) | 相同图 0% 差异 PASS；不同图 94.15% 差异 exit 2；自测同时覆盖通过/失败分支 |
| `BTBDeterminism` | [determinism.json](determinism.json) | 两艘同状态 Finch、同一输入时间线、180 步；60 个采样，最大位置偏差 0.0000 cm，0% 超差 |

```powershell
./Tools/Migration/run-p2-tools.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-determinism.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
$py = '<python with Pillow>'
& $py Tools/Migration/btb-screenshot-diff.py --self-test --out-dir Saved/BTBTools/ScreenshotDiffSelfTest
& $py Tools/Migration/btb-screenshot-diff.py --expected <a.png> --actual <b.png>
```

`BTBDeterminism` 当前是“同状态双实例+容差”模式；完整输入录像/哈希回放属 P3。Chaos 路径的原始 hash 不同（浮点低位），因此工具按 1 cm 容差比较并单独报告 hash 是否相等，不使用位级相等阻断。

## 5. 玩法和 UI 冒烟

| 项 | 结果 | 证据 |
|---|---|---|
| 单舰胜利/重开/失败/重开 | PASS | `BTBTrialSmoke: PASS pause between waves, win, restart, loss, restart` |
| PIE 退出（Esc/EndPlay 路径） | PASS | `MigrationEditor.PIEExit`：GameInstance 下 rooted 对象 0，PIE 正常结束，无 `!IsRooted()` 断言（见 D-25） |
| 真实 Chaos 碰撞到耐久 | 290 次命中，2,859.16 J，耐久下降 | `BTBCollisionSmoke: hits=290 impactJ=2859.16 hitsOk=1` |
| 运行时断裂 | 断开 1 处，1 个碎片，保留 93 部件 | `BTBFractureSmoke: part=0 fractured=1 fragments=1 retained=93` |
| 避障命中/脱困/清障 | 命中 1、逃逸方向 (-1,0)、清障后命中 0、逃逸 0 | `BTBNavigationSmoke: ... pass=1` |
| 主菜单启动/暂停/继续 | 启动、暂停保留玩家、继续同一玩家 | `BTBMenuSmoke: ... pass=1` |
| 音频总线/SFX | 5 种合成波，Fire/Hit/Explosion 实际播放，无丢音溢出 | `LogBTBAudio: Played ...` |
| HUD/菜单截图 | 见下 | `LocalArtifacts/P2/Acceptance/P2-Gameplay.png`、`LocalArtifacts/P2/Acceptance/P2-Menu.png` |

## 6. 可展示材料

- 30 秒视频：`LocalArtifacts/P2/Acceptance/P2-Demo.mp4`（1280×720，H.264，30.0 s，gitignored）。
- 关键截图：`LocalArtifacts/P2/Acceptance/P2-Menu.png`、`P2-Gameplay.png`、`P2-Demo-Frame.png`（gitignored）。
- 单舰节点截图：`LocalArtifacts/P2/Trial/Gameplay.png`、`Victory.png`、`Defeat.png`（gitignored）。
- 录制入口：`-BTBDemo -DemoSeconds=30`，`Tools/Migration/run-p2-demo.ps1` 自动抓帧并编码到 `LocalArtifacts/P2/Demo/`。

```powershell
./Tools/Migration/run-p2-demo.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

## 7. 自动化

`./Tools/CI/verify.ps1`：BuiltToBreakEditor Win64 Development 编译通过，**38 项 `BTB.*` 自动化 Success、0 Fail**。覆盖新增的输入帧、AI、结构支撑、碰撞映射、炮塔索敌、避障、簇构建、确定性、性能抓帧策略、音频混音/合成/PCM、UI ViewModel/路由、断裂与大舰子集。

完整证据摘录见 [evidence.txt](evidence.txt)。
