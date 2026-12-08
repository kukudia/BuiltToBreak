# P3 规则核心验收（2026-12-03）

本页保存本轮四套 P3 规则核心的原始自动化结果、实测数据与复现命令。机器为 RTX 3070 621.01、32 GB、1280×720 DX12；引擎 UE 5.9.0 / CL 60738873。

## 命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

`verify.ps1` 先用 `Build.bat` 编译 `BuiltToBreakEditor Win64 Development`，再以 `-nullrhi -unattended -ExecCmds="Automation RunTests BTB"` 运行全量自动化。本轮构建成功、退出码 0；编辑器日志 `Saved/Logs/CI-db1c25d3-41ee-4271-b82e-ea7a770baf76.log`（388,144 字节，gitignored）。

## 结果

| 项 | 值 |
|---|---|
| `BTB.*` 测试 | **42/42 Success**，0 Fail，0 Error |
| 新增测试 | 4：`BTB.Siege.Match`、`BTB.Siege.WaveDirector`、`BTB.Siege.Hangar`、`BTB.Sim.GameModeFlow` |
| 既有测试 | 38 项保持 Success（`BTB.Assembly.*`、`BTB.Sim.*`、`BTB.Flight.*` 等） |
| 测试清单 | [tests.csv](tests.csv)（Name/Path/Result） |
| 构建警告 | 仅既有 `BTBPlayableGameMode.cpp` 的 C4305（1.0/6.0 double→float），与本轮无关 |

## 运行时攻城冒烟

```powershell
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

脚本先编译，再以 `-game -nullrhi -BTBSiegeSmoke` 启动 `L_FinchPreview` 并覆盖为 `BTBSiegeGameMode`，默认把报告写到 `Saved/BTBSiege/siege-smoke.json`（可 `-SiegeReport=` 覆盖）。原始报告见 [siege-smoke.json](siege-smoke.json)，编辑器日志 `Saved/Logs/P3Siege-83fc3d24-366e-4d33-a5b5-a344047d2bb1.log`（gitignored）。

| 项 | 实测 |
|---|---|
| 机库 / Finch 可用 | 4 / 2（重库 0、2；升库 1、3 净空不足） |
| 部署 | 2 艘 Finch，槽 0/2，每舰 475 币；升库拒绝且余额不变 |
| 部署后余额 | 2,050（3,000 − 2×475） |
| 第 1 波 | 2 艘真实 Chaos 敌舰，1.0 s / 2.0 s 生成 |
| 击毁 | 2/2，走真实 `ApplyWeaponHit`→耐久→驾驶舱销毁 |
| 返航结算 | 2,050 → 待结 590 → 2,640，结算 1 次 |
| 第 2 波 + 核心归零 | `Defeat`，来袭者清零，核心血量 0 |
| 总耗时 | 4.17 s（world time） |

时间线（报告 `milestones`）：0.00 初始化 → 0.17 两舰部署 → 0.17 第 1 波 → 1.17/2.17 生成 2 艘 → 2.17 清波 → 4.17 结算 2,640 → 4.17 第 2 波 → 4.17 判负。

限制：基地是灰盒泊位 + 核心立方体，没有机库外壳/滑门/改造、返航飞行航线与炮塔对射；敌方对核心的伤害是 2 s/600 的简化模型，不是弹道。冒烟是 nullrhi 逻辑验证，不覆盖渲染观感。

## 实测数据

### Finch 装配包围盒（`FShipBody::BoundsCm`）

| 轴（UE 设计） | 尺寸 |
|---|---|
| X（= Unity 深度） | 1,790 cm |
| Y（= Unity 宽度） | 1,790 cm |
| Z（= Unity 高度） | 740 cm |

包围盒来自 `Config/DesignParts.json` 的 `collision.sizeCm`（1 m 方块按 90 cm 碰撞盒）与构型变换，不是网格尺寸；因此是 17.9×7.4×17.9 m 而非 18×8×18 m。

### Meridian 机库夹具

`Docs/Migration/Fixtures/MeridianHangars.json` 从 Unity `Assets/Siege/Construction/Examples/MeridianAirworks.json`（612 方块）提取：

| 槽位 | id | 尺寸 W×H×D（m） | 入口 | 内空（m） | Finch 净空 |
|---|---|---|---|---|---|
| 0 | heavy-bay--1 | 22×12×32 | front | 20×10×30 | 通过 |
| 1 | lift-bay--1 | 14×10×18 | roof | 12×8×16 | 不通过（宽 17.9 > 12） |
| 2 | heavy-bay-1 | 22×12×32 | front | 20×10×30 | 通过 |
| 3 | lift-bay-1 | 14×10×18 | roof | 12×8×16 | 不通过 |

`FindDeploymentSlot` 取首个可用泊位 → 槽位 0；槽位 0 占用 → 槽位 2；指定槽位 1 → 拒绝且原因为“净空不足或机库已毁”；全部占用 → 占用原因；越界 → “Unknown deployment position.”。

### 机库外壳

| 尺寸（W×H×D） | 入口 | 瓦片数 | 外壳费用（金属 5/格、1/㎡） |
|---|---|---|---|
| 4×4×4 | front | 13 | — |
| 20×10×24 | front | 372 | 9,280 |
| 20×10×24 | roof | 309 | 8,020 |

费用公式：`瓦片数 × 4 × 5 + (W×D×2 + H×(W+D)×2) × 1`；面积按 authored 尺寸计，只有材料瓦片按偶尺码取整。瓦片中心无重复、全部落在库体足迹内。

### 波次与结算

| 场景 | 期望 | 实测 |
|---|---|---|
| 首批配额（first 2, growth 1） | 2 | 2 |
| 第 3 波蜂群 | 8（4×2） | 8 |
| 第 5 波精英 | 6（不加量）、击毁 240、清波 700 | 一致 |
| 返航待结（1 舰） | 币 3,000 → 待结 470 → `CompleteReturn` 后 3,470 | 一致 |
| 击毁再离场 | 击毁 120；离场不加奖，仅清波 350 | 一致 |
| 孤舱退场 | 12 s 窗口、无奖励、释放名额 | 一致 |
| 失能清波 | 5 s 宽限后整波无奖励释放 | 一致 |

## 覆盖点

- **Match**：设置校验、初始状态、开波/配额、重复 id、越额生成、击毁即时/待结、天气目标、精英/蜂群选择、清波奖励、换购溢出、失败清场。
- **WaveDirector**：延迟/间隔、蜂群间隔缩放、在场预算、击毁归因与奖励、消失无奖励、孤舱窗口、越界退场、精英取最重、失能清波与友舰重置、Stop 语义。
- **Hangar**：偶尺码、设计轴互转、瓦片数与唯一性、前后/顶入口、外壳费用、直立/尺寸/数量校验、Finch 净空、吊舱位姿、泊位扫描原因。
- **GameModeFlow**：七态守卫、单场景不变量、探索可玩性检查、加载失败到失败面板、探索 play-end 移交、迟到通知忽略。

## 限制

1. 四套核心不创建 Actor、不加载关卡、不生成库存：世界层接线前不能替代 `MeridianSiegeTest` 或 PIE 验收。
2. `FRandomStream` 与 Unity `System.Random` 序列不同；本轮目标是 UE 内可复现，不承诺与 Unity 随机序列逐值一致。
3. 机库费用只验证公式与样板数据；真实扣费、编成与机库损坏状态由后续世界层接线验证。
4. 40 舰、音频预算、`BTBSoak`/`BTBTrend`、M9 与回放 hash 不在本轮范围。
