# P2 工具与基准

> 结项说明：P0 灰盒台架、P2 大舰加载和 M10/M11 灰盒探针已退役。相关段落保留原命令供历史复现；当前 UE 门禁见 [UE 开发说明](../../DEVELOPMENT-UE.md)。

本页记录 P2 门禁要求的四项工具，以及大舰加载、20 舰满编、M10/M11、demo 的可复现入口。所有工具输出带 `schemaVersion`，已知限制写在最后一节。原始证据见 [P2 验收归档](Results/2026-12-03-p2/index.md)。

## 通用约定

- 当前引擎为 UE 5.9.0 正式版 / CL 61469031；构建入口 `Tools/CI/verify.ps1`。历史记录保留原 CL。
- 运行时输出默认在 `Saved/BTBTools/` 或 `Saved/BTBBench/`；日志在 `Saved/Logs/`。
- Windows 路径含空格时用引号；benchmark 报告用绝对路径，避免相对路径落在引擎 `Binaries/Win64/Saved`。
- 性能数字只在同一台机器、同一 RHI、同一分辨率下比较；本机为 RTX 3070 621.01、32 GB、1280×720 DX12。

## BTBMemProbe

进程物理/虚拟内存、D3D12 本地显存与 UObject 数量的定时采样。

```powershell
# 自动启动：采样到 Saved/BTBTools/mem.csv，1 秒间隔
UnrealEditor-Cmd.exe <project> -game ... -BTBMemProbe -BTBMemProbePath="<abs path>.csv"

# 运行时控制
BTB.MemProbe.Start <path> [intervalSeconds]
BTB.MemProbe.Stop
```

CSV 列：`timeSeconds,frame,physicalUsedMB,physicalPeakMB,virtualUsedMB,vramMB,objectCount`。停止时日志输出峰值。限制：`vramMB` 只在 D3D12 下有效；NullRHI 返回 0；采样间隔受游戏线程帧长限制。

## BTBPerfCapture

滚动帧时间窗口 + P95/单帧阈值触发 Insights trace，带 10 秒冷却去重。

```powershell
# P95 >5 ms 或单帧 >25 ms 触发，抓 2 秒 trace
-game ... -BTBPerfCapture -BTBPerfCaptureThresholdMs=5

# 运行时控制
BTB.PerfCapture.Start <dir> [p95ThresholdMs]
BTB.PerfCapture.Stop
```

输出：

- `perf.csv`：`frame,frameMs,triggerFrame`；
- `capture-<timestamp>.utrace`：通道 `cpu,gpu,counters,frame`。

验收：`run-p2-tools.ps1` 在 2v2、8 秒场景触发 1 次，产出 828 帧 CSV 与 9.4 MB trace。限制：trace 只证明采集链路可用，热点归因仍需在 Unreal Insights 人工打开；阈值与冷却参数目前是命令行/CVar，未做 UI。

## BTBScreenshotDiff

离线固定机位截图回归；需要带 Pillow 的 Python。

```powershell
python Tools/Migration/btb-screenshot-diff.py --self-test --out-dir LocalArtifacts/P2/ScreenshotDiffSelfTest
python Tools/Migration/btb-screenshot-diff.py `
  --expected LocalArtifacts/P2/Acceptance/P2-Menu.png `
  --actual   LocalArtifacts/P2/Acceptance/P2-Menu-new.png `
  --out-dir  LocalArtifacts/P2/ScreenshotDiff
```

参数：`--pixel-threshold`（默认 8）、`--max-changed-fraction`（默认 0.01）、`--max-mean-error`（默认 2.0）。输出 `score.json`（schemaVersion、尺寸、变更像素/比例、MAE、PSNR、阈值、diffImage、passed）与 `diff.png`（6 倍增强）。

退出码：0 通过、2 视觉回归、4 参数/文件错误。自测同时验证“小改动通过”和“大改动失败”，避免工具永远返回通过。限制：没有基线图库与机位注册表；动画/动态光照场景需先固定时间与曝光。

## BTBDeterminism

核心 `FStateHasher`/`FDeterminismVerifier` + 双实例 Finch 运行。

```powershell
./Tools/Migration/run-determinism.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

当前模式：同一世界、同一初始状态、同一 `FInputFrame` 时间线、180 个固定步；每 3 步采样位置/速度/耐久/悬浮状态，共 60 个样本。判据：位置 1 cm 容差，偏差样本比例 ≤5%，步数一致；hash 单独报告。

实测：最大位置偏差 0.0000 cm、0% 超差；raw hash 不同（Chaos 浮点低位），因此不启用 hash 阻断。P3 要做的是输入录像 + 状态 hash + 构建/CL/统计模式参与，不能把当前容差模式当作完整回放。

## 大舰加载

```powershell
./Tools/Migration/run-p2-load-test.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

- 样本：`Docs/Migration/Fixtures/HeavyFinch.design.json`（12 份 Finch 拼接，1,129 部件，仅一个驾驶舱）。
- 计入：目录/构型 JSON 解析、`FShipBody::Build`、Chaos 复合体、ISM 实例、供电/悬浮注册。
- 门禁：总计 ≤10,000 ms。实测 34.52 ms。
- 限制：灰盒资产、无外部网格/贴图流式、无 PSO 预热、无 cook 包；正式资产就位后必须重测。

## 20 舰满编

```powershell
./Tools/Migration/run-p2-engagement.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

场景：10v10 Finch、1,900 部件、80 炮塔全部索敌开火、耐久 ×100、6 秒预热 + 60 秒采样、3 轮；AI 走 `FInputFrame`。门禁 P95 ≤12.00 ms。实测三轮 10.666–10.724 ms，GPU 4.75–4.78 ms，显存 584.7–588.6 MB；最大单帧 26.7–28.9 ms，超预算帧 0.017%。

限制：灰盒、无正式特效/材质、60 Hz 虚拟显示器的 Present 间隔已通过关闭 VSync/限帧与长窗口规避；40 舰 L1（33 ms 单帧、0.5% 尾部）不在本脚本口径内。

## M10/M11 簇探针

```powershell
./Tools/Migration/run-p2-cluster.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

输出 `clustersPerShip/trianglesPerShip/naiveTrianglesPerShip/triangleReduction/buildMs` 与决策字段。实测 16 簇/舰、856 三角面、88.0% 降幅、0.797 ms。决策为保留原生 ISM；理由与反转条件见 `DecisionLog.md` D-21。

## Demo 录制

```powershell
./Tools/Migration/run-p2-demo.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

自动演出 30 秒，按 6 Hz 请求截图，随后用 ffmpeg 编码为 1280×720 H.264。帧目录与成片写入 `LocalArtifacts/P2/Demo/`（gitignored），帧目录含 `demo.json`（schemaVersion/frames/fps/seconds）。验收归档只保留 JSON/CSV 与小体积证据。

## 编辑器 PIE 退出回归

```powershell
UnrealEditor-Cmd.exe <project> -dx12 -windowed -unattended -nosplash `
  -ExecCmds="Automation RunTests MigrationEditor.PIEExit" `
  -TestExit="Automation Test Queue Empty"
```

测试在真实 PIE 中运行 2 秒，扫描 GameInstance 下的 rooted 对象，再请求结束 PIE。验收要求 `Rooted PIE GameInstance objects: 0`、测试 Success 且进程不崩溃。该测试不在 `BTB` 常规套件内（名称前缀 `MigrationEditor.`），避免每次 CI 都启动 PIE。

## P3 攻城冒烟

```powershell
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -LiveCombat -Render
```

脚本编译并启动 `L_MeridianSiege`，从已保存的关卡读取 GameMode、核心、机库和镜头。默认在两艘 Finch 完成出库后通过伤害入口触发敌舰击毁。使用 `-LiveCombat` 时，第一波由舰上的炮塔命中并清场。两种模式均验证返航结算和第二波核心判负。报告与可选截图位于 `Saved/BTBSiege/siege-smoke-*`，日志位于 `Saved/Logs/P3Siege-*.log`。

判定依据为退出码 0、报告 `passed=true` 和日志 `BTBSiegeSmoke: PASS`。使用 `-Render` 会以 DX12 渲染 1280×720，并保存出库时的画面。

重新烘焙时可指定一个尚未使用的关卡路径进行预览。命令会拒绝覆盖已保存关卡。默认源文件是 [Meridian 构型夹具](Fixtures/MeridianAirworks.layout.json)，也可传入 `-Source=<Unity 构型 JSON>`。

```powershell
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
& $editor "$PWD/BuiltToBreak.uproject" -run=BTBBakeMeridian -Map=/Game/BTB/Maps/L_MeridianReview -nullrhi -unattended
```

环境设置可直接在关卡的 `Environment` 文件夹调整。想从源码重新应用晨景参数时，在 UE 关闭目标关卡后运行以下命令。它会更新该关卡的环境对象及总览相机。

```powershell
& $editor "$PWD/BuiltToBreak.uproject" -run=BTBBakeMeridian -Map=/Game/BTB/Maps/L_MeridianSiege -UpdateEnvironment -nullrhi -unattended
```

## P3 回收冒烟

```powershell
./Tools/Migration/run-p3-salvage.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-salvage.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

脚本把 `L_MeridianSiege` 的防守设计换成 [SalvageFinch](Fixtures/SalvageFinch.design.json) 并以 `-BTBSalvageSmoke` 启动。第一波击毁后，敌舰被传送到基地附近，残骸按正式转换规则生成金币包；脚本另放两个 authored 特殊部件，由 `CollectionBotContainer` 生成的采集机实际起飞、拾取、返航、停靠并入库。返航等待采集机空闲后写盘，随后再写一次并重读，验证不重复计数。

报告默认写入 `Saved/BTBSiege/salvage-smoke-*.json`，可用 `-SalvageReport=` 覆盖；日志在 `Saved/Logs/P3Salvage-*.log`。关键字段：`salvageHolds`、`salvageBots`、`salvageDrops`、`salvageSpecialStored`、`salvageCoinsStored`、`salvageDeliveries`、`returnCargoSaved`。判定依据为退出码 0、`passed=true` 和日志 `BTBSiegeSmoke: PASS`。

实测：5 个货仓、1 台采集机、2 个特殊部件交付、84 金币吸附、返航写盘成功、二次写盘仍为 2 个特殊部件。限制：采集机是无避障灰盒，没有货舱 UI、据点残骸和维修 Bot；Unity 运行时对照待做。

## P3 探索世界冒烟

```powershell
./Tools/Migration/run-p3-world.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-world.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

脚本编译后以 `L_Exploration` 启动 `-BTBWorldSmoke`。`ABTBWorldStage` 先同步生成 49 列体素地形（8×8×24 格/列、2 m 格、半径 3、卸载 5）并生成 Finch；随后向东移 8 列触发卸载/装载，挖掉一格，再向西移 8 列卸载，最后回到编辑点验证编辑仍在且生成列数不增加。`-Render` 会以 DX12 1280×720 保存开局与回到编辑区两张截图。

报告默认写入 `Saved/BTBWorld/world-smoke-*.json`，可用 `-WorldReport=` 覆盖；日志在 `Saved/Logs/P3World-*.log`。关键字段：`loadedColumns`、`generatedColumns`、`columnActors`、`generatedAtStart/Move/BeforeReturn`、`editBefore/editAfter`。判定依据为退出码 0、`passed=true` 和日志 `BTBWorldSmoke: PASS`。

实测：初始 49 列；东移后生成 91 列、旧列卸载、新列 49 列；编辑 `1→0`；西移卸载、返回后编辑仍为 0、49 列重新装载，编辑列 generation serial 不变（回程流送可合法生成远列）。截图见 `Saved/BTBWorld/`（gitignored）。限制：地形是高度场，不支持洞穴/悬垂；建筑、敌人和正式材质未接；编辑只改表层一格。

刷新 Outpost 批处理材质的 `InstancedStaticMeshes` usage flag 不会重建关卡或移动手工 Actor：

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' `
  "$PWD/BuiltToBreak.uproject" -run=BTBBakeExploration -nullrhi -unattended
```

命令会保存五个 Outpost 材质，避免运行时回退默认材质及每次 Editor 启动重复编译。

## P3 天气冒烟

```powershell
./Tools/Migration/run-p3-weather.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-weather.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

脚本以 `L_Exploration` 启动 `-BTBWeatherSmoke`。场景先强制 1 s 预警、2 s 流星雨。夹具在高空发射寿命 10 s 的流星，断言事件结束当帧有存活流星并已被销毁。随后强制龙卷，核对生成和自然结束销毁。`-Render` 在龙卷生成时保存 DX12 1280×720 截图。

报告默认写入 `Saved/BTBWeather/weather-smoke-*.json`，可用 `-WeatherReport=` 覆盖；日志在 `Saved/Logs/P3Weather-*.log`。关键字段：`meteorSpawned`、`meteorPeak`、`tornadoSpawned`、`warningObserved`、`weatherActive`。判定依据为退出码 0、`passed=true` 和日志 `BTBWorldSmoke: PASS`。

模式夹具 `./Tools/Migration/run-p3-mode.ps1 -Engine <Engine目录>` 会在探索生成一场龙卷，再经正式 `EnterSiege` 切换并验证龙卷与调度同时清理。结果见 [T01-4 验收](Results/2026-12-05-weather-cleanup.md)。

## P3 断裂突发

```powershell
./Tools/Migration/run-p3-fracture.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Trace
```

`-BTBFractureBurst` 生成 16 艘 Finch，先选关节点，再计时施加致命伤害和生产断裂提交。报告记录同帧耗时、碎片、保留部件和 2 秒后 UObject 增量。`-Trace` 保存 CPU 采样。见 [断裂处理验收](Results/2026-12-04-fracture/index.md)。

## P3 模式切换冒烟

```powershell
./Tools/Migration/run-p3-mode.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-mode.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

脚本以 `L_Exploration` 启动 `-BTBModeSmoke`：从探索状态进入攻城，释放探索 Stage、玩家和天气并卸载 L_ExplorationOutpost，以 `ULevelStreamingDynamic` 装载 `L_MeridianSiege` 并初始化 `ABTBSiegeStage`；随后卸载流送层、重建探索世界并回到 Exploring。`-Render` 在攻城关卡加载后保存截图。

报告默认写入 `Saved/BTBMode/mode-smoke-*.json`，可用 `-ModeReport=` 覆盖；日志在 `Saved/Logs/P3Mode-*.log`。关键字段：`modeState`、`modeScenes`、`worldStageValid`、`playerVehicleValid`、`siegeStageValid`、`siegeLevelValid`。判定依据为退出码 0、`passed=true` 和日志 `BTBWorldSmoke: PASS`。

实测：起始 Exploring → Siege（探索 Stage 无效、攻城 Stage 有效、模式场景 1）→ 返回 Exploring（新世界与玩家有效、攻城 Stage/流送层为空、旧弱引用失效）。限制：未接共享服务/存档交接，攻城中的玩家自由驾驶与返航仍属后续工作。

## P3 L1 40 舰满编

```powershell
./Tools/Migration/run-p3-l1.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-l1.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -ShipsPerTeam 10 -Runs 1
./Tools/Migration/run-p3-l1.ps1 -PackagedExecutable 'Builds/Night-20261204-verified/Windows/BuiltToBreak.exe'
node Tools/Migration/trend-l1.mjs Docs/Migration/Results/2026-12-03-p3-l1/L1-40-summary.json Saved/BTBBench/L1-40-summary.json 10
```

`-BTBL1` 固定 §13.1 相机与 P95 16.67 ms，并校验 40 舰/160 炮塔、单帧 33 ms、尾部帧 <0.5%、显存 ≤6.5 GB。脚本连续 3 轮写 `Saved/BTBBench/L1-40-summary.json`；`-ShipsPerTeam 10` 用同一配置跑 20 舰做边际成本。实测 40 舰 P95 6.425–7.404 ms、max 29.030–30.312 ms、尾部 0.008–0.019%、显存 560.8–629.6 MB，边际 0.057 ms/舰。限制：`-RenderOffscreen` 帧时不等同窗口 Present，灰盒资产未覆盖正式材质/PSO。

脚本默认把每次运行写入 `Saved/BTBBench/L1-<guid>/`，也可通过 `-OutputDirectory` 指定独立目录。两种入口都校验引擎 CL、DX12、退出码、样本数、舰与炮塔数量、开火命中和 L1 门槛。Editor 入口先构建并记录 Git revision，同时核对 GC 暂停配置。打包入口使用已构建的程序及默认 GC 设置，汇总记录程序 SHA-256，Git revision 留空。打包版 40 舰三轮通过，P95 为 4.946–5.145 ms，最大帧 10.426–13.112 ms。原始数据在 `Saved/BTBBench/L1-packaged-final/`。

## P3 15 分钟长稳

```powershell
./Tools/Migration/run-p3-soak.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Minutes 15
```

`-BTBSoak` 允许 900 s、耐久 ×10000；脚本以 `BTBMemProbe` 1 s 采样，剔除加载/退出窗口后计算物理/显存/对象增长并写 `Saved/BTBBench/soak.json`。实测稳态 878.9 s、显存 +69.6 MB 后稳定、UObject 0 增长、开火/命中 144,880。`-ExistingMemCsv`/`-ExistingReport` 可对已归档样本重算。限制：20 舰负载、1 s 采样间隔、物理内存受 Windows 工作集回收影响。

## P3 音频预算

```powershell
./Tools/Migration/run-p3-audio.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

`BTBAudioAudit` 以炮塔 160/s、命中 160/s、爆炸 4/s 驱动 60 s，报告 voice 峰值、虚拟峰值、硬丢弃率与 `PlaySfx` game-thread 提交耗时。实测 19,437 请求、voice 峰值 24、硬丢弃 0%、提交 max 0.927 ms；选中真实 `AudioMixerRenderThread(1)`，60 s CPU 1.078 s / 2,813 回调 = **0.383 ms/回调**（≤1.5 ms）。脚本要求 `audioThreadMeasured=true` 且线程名含 `Render`/`Device`，Null 设备会被拒绝。

## ParityMatrix 覆盖检查

```powershell
node Tools/Migration/parity-check.mjs
```

校验各数据行字段完整、`UEStatus` 非空，且 9 个 P3 行含 UE 验收证据；输出 `Saved/BTBMigration/parity.json`，缺失/空状态退出码 2。自托管 UE CI 退役后，按需在本地运行。限制：证明覆盖，不替代每行 Unity 运行时数值对照。

## P3 M9 世界巡逻

```powershell
./Tools/Migration/run-p3-m9.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

探索世界生成 4 艘真实 Finch 远巡逻队（出生点西侧 350 m），按 300/150 m 滞回与 5 Hz 统计路径切换；`-BTBM9Smoke` 验证起始抽象、2 s 位移约 802 cm（10 步）、传送到 120 m 后恢复 tick/物理。实测 `passed=true`。限制：巡逻队不参与战斗，伤害/资源公式由核心对照覆盖。

## 建造工坊冒烟

`ABTBBuildGameMode` 在 `L_BuildWorkshop` 中打开四类构型目标、建造 HUD 与 DrawDebug。`run-build-workshop.ps1` 先构建 Editor，缺少地图时用 `-run=BTBBakeWorkshop` 烘焙，然后以 `/Game/BTB/Maps/L_BuildWorkshop -game -BTBBuildSmoke` 跑脚本：Design 放驾驶舱+方块、撤销/重做、写盘回读；Enemy 放 2×2×2；Building 验证驾驶舱被拒后放方块；Base 放方块；最后验证 Ghost、渲染实例数、HUD 目标文本和 DrawDebug 开关。

```powershell
./Tools/Migration/run-build-workshop.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-build-workshop.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

- 每次运行在 `Saved/BTBBuild/<GUID>/` 写入独立的构型和 `workshop-smoke.json`。日志位于 `Saved/Logs/BuildWorkshop-*.log`。
- `BTB.Editor.WorkshopEntry` 在当前 checkout 的 Editor 中按直接开图、主菜单点击两条路径进入 PIE，检查工坊 GameMode、Controller、HUD 和初始工具。
- headless 下 `-nosound` 使 `feedbackSounds=0` 是预期；`-Render` 会实际创建音频组件并记录非零 `feedbackSounds`。
- 截图：`LocalArtifacts/BuildWorkshop/workshop.png`（gitignored）。
- 地图重新生成用 `-Rebake`；会删除并重建 `Content/BTB/Maps/L_BuildWorkshop.umap`。
- 限制：连接器精确配对/自动朝向、鼠标轴拖拽手柄、foundation/outpost 持久化、Unity 运行时对照未做；见 [建造工坊归档](Results/2026-12-04-build-workshop/index.md)。

## 已知限制汇总

1. 工具均未接入 GitHub Actions；当前由脚本在固定硬件上手动运行。
2. `BTBPerfCapture` 的 trace 没有自动打开/归档到 PR；`BTBDeterminism` 还没有输入录像文件格式。
3. 截图差异没有基线库与自动机位；demo 是自动演出，不是人工操作录像。
4. 所有性能数字是灰盒资产；正式资产、PSO、流式和打包会改变帧时与加载时间。
5. 音频验收只到“总线 + SFX + 限流”，P3 的 ≤1.5 ms / ≤64 voice / 丢弃率与清权审计未做；当前每次 SFX 播放创建一个 procedural wave，P3 满编前需要池化以消除稳态 UObject 分配。
6. 回收冒烟用固定 `SalvageFinch` 与两个 authored 特殊部件控制随机性；正式运行时仍按 8%/30% 掷骰，建筑/据点残骸与死亡清仓尚未接世界层。
7. 探索世界是灰盒高度场，不支持洞穴/悬垂；建筑、敌人、正式地形材质与磁盘持久化未接，编辑只改表层一格。
8. 天气冒烟用 1 s 预警和 2 s 事件缩短等待；陨石不结算伤害，龙卷只有简化风力，正式 VFX/音效与 Unity 对照未做。
9. 模式冒烟验证切换、释放与返回，但不覆盖共享服务/存档交接、攻城内自由驾驶与失败恢复 UI。
10. L1 使用 `-RenderOffscreen`；它证明 DX12 渲染负载，但绝对帧时不能直接等同窗口 Present。
11. 长稳是 20 舰、1 s 采样；物理内存受 Windows 工作集回收影响，趋势以对象数与显存为主。
12. 音频线程是每回调平均 CPU，不是 P99；未覆盖单个回调尖峰、遮挡/混响变化。
