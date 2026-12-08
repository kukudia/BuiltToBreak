# P0 环境与基准运行说明

> 结项说明：P0 灰盒台架、P2 大舰加载和 M10/M11 灰盒探针已退役。相关段落保留原命令供历史复现；当前 UE 门禁见 [UE 开发说明](../../DEVELOPMENT-UE.md)。

## 复现工作环境

| 项目 | 已核对的本机值 |
|---|---|
| UE 安装 | Epic Games Launcher 安装，`D:/Epic Installs/UE_5.9` |
| 实际引擎标识 | `5.9.0 / CL 60738873 / ++UE5+Release-5.9`，以 `Engine/Build/Build.version` 为准 |
| 项目关联 | `BuiltToBreak.uproject` 通过本机注册 GUID 找到此安装。新机器用 UnrealVersionSelector 关联相同 CL。 |
| 工具链 | MSVC 14.44.35207，Windows SDK 10.0.26100.0，UE 内置 .NET 10 |
| 磁盘 | 2026-12-03 清理后 D 盘约 464 GB 可用，达到 P0 的 250 GB 门槛 |
| 回退 | 5.8.4 Spike 原档已归档，回退候选为 UE 5.8.4 / CL 58902052。60738873 安装快照与隔离副本回退验证仍待完成。[Spike 原档](../archive/ue-fleet-spike-plan-5.8.md) |
| Launcher 渠道 | 本机清单显示 `Unreal Engine`、`UE_5.9`、CL 60738873，未标注 Preview 或正式版。以 Launcher 库的渠道标注为最终依据，当前保留 Preview 假设和 P5 升级预算。 |

从 UE 项目根目录构建。工作副本存在 Live Coding 会话时，在退出该 Editor 后运行，或在隔离副本额外加 `-NoHotReloadFromIDE`。本次隔离副本完成 BuiltToBreakEditor Win64 Development 全量编译，Fab 的 ToolsetRegistry 依赖声明警告仍存在。

```powershell
$engine = 'D:/Epic Installs/UE_5.9/Engine'
$project = (Resolve-Path BuiltToBreak.uproject).Path
& "$engine/Build/BatchFiles/Build.bat" BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
```

MCP 需要打开该项目的 Editor。若端口未自动恢复，启动 Editor 时附带 `-ModelContextProtocolStartServer -ModelContextProtocolPort=18590`。重新关联引擎后核实项目名及 CL。

## 夹具 A：渲染与变换

- 使用 [Finch 构型](Fixtures/Finch.design.json)，固定每舰 95 部件，分别测 2 / 10 / 20 / 40 舰。对照三种原生动态路径：按舰根移动的 ISM、按舰根移动的 HISM，以及按网格/材质分组的舰队级 ISM 批更新。舰内局部变换保持不变的方案只更新根节点；同时记录组件数、可见实例、树重建、上传字节和实际提交耗时。静态 HISM 单列做参考。Compute 仅在原生路径超预算且瓶颈确认为实例更新或提交时进入 A/B。
- 1280×720 窗口，关闭 VSync，测量时关闭限帧、平滑和动态分辨率，并核查运行值。UE 用 DX12/SM6，打包 Development 运行。历史 Unity 使用 D3D11，跨引擎总帧时差同时包含引擎、RHI 与负载差异。固定曝光和灯光，锁定实际渲染比例。灰盒与参考画质分别存配置，记录 Nanite、VSM、Lumen、AA、分辨率比例和材质变体。镜头位置 UE `(-15500, 0, 10400)` cm，目标 `(0, 0, 2000)` cm。垂直 FOV 64° 对应 16:9 水平约 96.0°。种子 4721。
- 每档暖机 6 秒，取 22 秒稳定窗口，独立运行 3 次并轮换档位顺序。固定电源模式，记录 GPU 时钟、温度和功耗。首次 PSO 编译或流式卡顿另作冷启动采样。记录实例数、帧时间 p50/p95/p99、超 16.67 ms 占比、Game/Render/RHI/GPU、GPU pass、显存和实际提交耗时。UE 侧分别记录绘制与变换成本。帧时间采集用同一交换链的连续 Present 间隔，不混入 Editor 或覆盖窗体的其他交换链。诊断采样另开 Insights，避免把详细跟踪开销算进门禁。
- 单舰装配使用 Unity 固定提交的 `Blueprints/CODEX/CODEX_03_Catamaran.json`（1081 块）。报告开始与结束打点，只统计实例记录装配，I/O 和 GPU 资源初始化单列。门槛 <0.3 s。40 舰 GPU 门槛 ≤14 ms，显存 ≤6.5 GB。

## 夹具 B：舰体成对查询

用同一批确定性的世界 AABB、候选成员顺序和实体姿态，覆盖无接触、跨区域接触、等深度候选、巨大障碍以及候选缓冲饱和。V0 逐个检查有效候选对，V1 加宽相、分批与预算。正确性组使用足以扫描全部候选的预算，核对命中与最深穿透选择，另外记录预算压满时的剩余工作和恢复延迟。记录候选总数、形状成对检查数、精确测试数与每次耗时。本夹具只测查询内核，Chaos 接触求解另见夹具 C。

Unity 基线默认带分区粗筛。旧路径用 `-legacy-navigation-overlap` 获取，只在对齐候选、碰撞体和统计条件的重放中与 UE V0 比较。若 PhysX 和 Chaos 的精确测试不同，将引擎窄相耗时和结果偏差单独列出。以 UE 内部 V0/V1 评估架构差异。

## 夹具 C：Chaos 接触与断裂

- 先跑 2 / 20 / 40 艘 Finch 的稀疏运动和密集实际接触，再用 1081 部件 Catamaran 检查单大舰。每个连通体一个动态刚体，碰撞 A/B 采用原始简单形状与保持轮廓的合并形状，部件级命中使用形状映射或舰内局部查询。使用固定轨迹与碰撞组，独立记录刚体数、形状数、宽相候选、接触数、约束求解、线程等待和每渲染帧物理步数。
- 触发固定拓扑断点，先测单次，再测同一物理步多舰同时断裂。记录碰撞形状重建/登记、权威拓扑重新分配、渲染提交和 GC，并保存触发帧与释放积压的完整区间。检查细小部件的命中、拆分前后位姿、线速度和角速度、供电失效、重复事件以及旧版本任务被拒绝。P0 只实现最小探针。
- P3 用同样的输入类型触发生产路径，固定冲击规模与触发顺序并入版本化夹具。结果单列峰值、恢复时间和正确性，门槛在 P0/P1 拿到实测数据后定并记录。稳态测试保持满编，禁止靠减少实际开火、仿真丢步或统计模式来过线。

## 历史基准与执行状态

Unity 固定提交的 `Docs/Validation/2026-12-02-hull-overlap.md` 和 `Docs/Validation/2026-12-02-fleet-timings.json` 是历史实战证据。当前 Unity Runner 只跑 2 / 10 / 20 舰，场景有正式交火、D3D11、PC 画质。可在 Unity 仓库根目录复测：

```powershell
./Tools/Validation/run-fleet-scale.ps1 -Player '<Unity Development Player>/HY-Sandbox.exe' -Repeats 3 -Markers
```

P0 的 22 秒窗口用于微基准。P3 的满编交火保持 60 秒×3，另行对齐 UE/Unity 的负载边界。历史基准与 P0 渲染、查询、Chaos 探针和 P3 满编交火各自保留结果。


## 当前运行入口

`BTBBench` 通过命令行选择 UE 原生 GameMode，固定用引擎自带 Entry 空地图。渲染对照使用同一立方体网格，按构型部件类型分组来代表后续不同网格和材质的拆批。运行报告包含夹具 MD5、组件和实例数、Game Thread 变换更新、HISM 异步树采样峰值及灰盒运行 CVar。QPC 字段用于定位实际 Present 采样窗口。

```powershell
$engine = 'D:/Epic Installs/UE_5.9/Engine'
$project = (Resolve-Path BuiltToBreak.uproject).Path
& "$engine/Build/BatchFiles/RunUAT.bat" BuildCookRun "-project=$project" -noP4 -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive "-archivedirectory=$PWD/Builds/P0" '-map=/Engine/Maps/Entry' '-CookDir=/Engine/BasicShapes' -unattended

$editor = "$engine/Binaries/Win64/UnrealEditor-Cmd.exe"
$game = 'Builds/P0/Windows/BuiltToBreak/Binaries/Win64/BuiltToBreak.exe'
./Tools/Migration/run-p0.ps1 -Executable $editor -Scenario query -NullRhi
./Tools/Migration/run-p0.ps1 -Executable $editor -Scenario chaos-dense -Duration 4 -NullRhi
./Tools/Migration/run-p0.ps1 -Executable $game -Scenario batch-ism -Ships 40
node Tools/Migration/export-catamaran.mjs D:/git_projects/Unity/HY-Sandbox Saved/BTBBench/Catamaran.design.json
./Tools/Migration/run-p0.ps1 -Executable $game -Scenario assembly -Fixture Saved/BTBBench/Catamaran.design.json -NullRhi
```

重复试验用 `-Report` 指定独立的 JSON 路径。四条渲染路径是 `static-hism`、`root-ism`、`root-hism` 和 `batch-ism`。记录项目版本、RHI、驱动和重复序号。报告的 `passed` 表示探针完成且行为断言通过，性能门槛单独核对。

用 UE 附带的 PresentMon 1.8 在有 ETW 权限的会话中采集。与打包进程同时运行，先启动采集，再启动游戏。以下命令将捕获时间上限设为 60 秒。

```powershell
& "$engine/Binaries/ThirdParty/PresentMon/Win64/PresentMon-1.8.0-x64.exe" -process_name BuiltToBreak.exe -session_name BTB-P0 -qpc_time -no_top -timed 60 -terminate_after_timed -output_file "$PWD/Saved/BTBBench/presents.csv"
```

按进程 ID 及主交换链筛选，再用 JSON 的 `presentWindowBeginQpc` 和 `presentWindowEndQpc` 裁剪。只统计前后两个 Present 都在窗口内的间隔。当前本机账号启动实时 ETW 会话返回 Access denied，故暂缺 Present 帧间隔和对应的帧率门槛结论。World Tick 间隔用于诊断。

## 首轮结果（2026-12-03）

- UE 5.9.0 CL 60738873 的 Win64 Development Editor 编译和 Windows Development Cook、Stage、Archive 均成功。
- 两舰 NullRHI 冒烟中，四条渲染路径均注册到 190 个实例。按舰组装各 30 个组件，舰队批处理共 15 个组件。Finch 夹具 MD5 为 `0c282e9418dffb06fb29a124e1816e57`。
- 查询的最深候选、同深度顺序和空结果与穷举一致。15,372 次精确检查降到 566 次，首批 32 对后剩 534 对。当前一次性排序成本高于小样本穷举，计数下降尚不能证明总耗时下降。此处为固定 AABB 合成查询。
- Finch 的 Chaos 稀疏场景在 2、20、40 舰下均收到 0 个非零冲量事件，同档密集场景分别收到 2、20、40 个。每次切分一舰，核对 95 个 ID、世界位姿、角速度和子体质心处的线速度。Catamaran 密集场景注册 2 个刚体和 2,162 个盒体，收到 2 个非零冲量事件，单次切分保留 1,081 个 ID。计数来自碰撞事件回调。切分为固定平面分组。
- 40 舰打包灰盒在 RTX 3070（621.01）上跑通 DX12/SM6，四条路径各注册 3,800 个实例，按 6 秒暖机和 22 秒窗口各运行一次。原始 JSON 和日志在本机 `Saved/BTBBench/`，下表中的 p95 只计 Game Thread 变换更新与提交调用。整帧、上传和 GPU 开销待采集。

| 路径 | 组件数 | 更新 p95（ms） |
|---|---:|---:|
| 舰队批处理 ISM | 15 | 0.293 |
| 按舰根移动 ISM | 600 | 0.666 |
| 按舰根移动 HISM | 600 | 0.372 |
| 静态 HISM | 600 | 约 0.001（无变换提交） |

两种 HISM 的采样均未观察到异步建树。这个采样只观察读取瞬间的状态，未统计建树全量次数。
- Catamaran 的 1,081 条记录分入 10 组。打包程序的单次分组用时约 0.19 ms，包含 I/O、解析和转换的前置阶段约 12.77 ms。夹具 MD5 为 `19daae3f5c42f1cdf5b9d204064108d5`。这次装配只测实例记录。

P0 尚需资产清权与引擎可回退归档。性能还缺 2 / 10 / 20 舰的完整 DX12 采样、三次独立重复、参考画质、实际上传及可见实例计数、物理宽相和求解耗时。Chaos 合并形状、真实连通拓扑和记录重放留待后续验证。

## P0 收口采样

- `gpuFrameMs` 是 UE RHI 完成 GPU 帧的时长 p95，按 Game Thread 消费 RHI 数据的时间归入稳定窗口。记录样本数和历史断档次数。`worldTickIntervalMs` 是 Game Thread 连续 Tick 的墙钟间隔。PresentMon 的交换链间隔需要独立采集。
- `vramMB` 是当前 D3D12 适配器的 DXGI 进程本地显存，稳定窗口每 250 ms 取样并记录峰值，按十进制 MB 报告。NullRHI 和缺失采样返回 JSON `null`。
- `totalAssemblyMs` 在 Catamaran 夹具测量完整记录装配，在 40 舰渲染夹具测量舰队 CPU 创建与登记。读盘、解析及转换以 `fixtureReadParseConvertMs` 单列。
- 四条 40 舰灰盒路径通过三个数值的初次采样，Catamaran 记录装配通过。原始结果与命令见 [P0 基准归档](Results/2026-12-03-p0/index.md)。历史 `assembly-2.json` 的启动日志已含正确的场景、时长及路径，当前 runner 通过打包版复跑。旧二进制的具体版本未取得。
- GitHub 分支保护与 Rulesets 接口当前返回 HTTP 403，仓库尚无带指定 UE 版本的 Windows Runner。远程必需检查仍待启用。

Finch 清单按 **Prefab 类型** 登记，15 行的实例数合计 95。逐项许可确认仍待原始购买或项目授权记录。灰盒只使用 UE 基础网格，正式部件导入前完成审计。[部件清单](AssetManifest.csv)

## 多舰切分探针（2026-12-03）

`-SplitShips` 仅用于 Chaos 场景，默认 1，范围为 1 到舰数。达到请求的模拟时长后，在同一次 `TG_PostPhysics` Tick 用固定局部 Y 平面切分所选舰船。每舰独立核对部件 ID、碰撞盒数量、尺寸与世界位姿，以及子体质心线速度和角速度。单舰校验失败时销毁该舰已生成的子体，报告首个失败舰序号并退出。

```powershell
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$reportDir = "Saved/BTBBench/split-$(Get-Date -Format yyyyMMdd-HHmmss)"
node Tools/Migration/export-catamaran.mjs D:/git_projects/Unity/HY-Sandbox Saved/BTBBench/Catamaran.design.json
./Tools/Migration/run-p0.ps1 -Executable $editor -Scenario chaos-dense -Ships 40 -Duration 4 -NullRhi -Report "$reportDir/finch-40-single.json"
./Tools/Migration/run-p0.ps1 -Executable $editor -Scenario chaos-dense -Ships 40 -SplitShips 40 -Duration 4 -NullRhi -Report "$reportDir/finch-40-batch.json"
./Tools/Migration/run-p0.ps1 -Executable $editor -Scenario chaos-sparse -Ships 20 -SplitShips 20 -Duration 4 -NullRhi -Report "$reportDir/finch-20-sparse.json"
./Tools/Migration/run-p0.ps1 -Executable $editor -Scenario chaos-dense -Ships 2 -SplitShips 2 -Duration 4 -NullRhi -Fixture Saved/BTBBench/Catamaran.design.json -Report "$reportDir/catamaran-2-batch.json"
```

UE 5.9.0 CL 60738873 Development Editor 构建通过。四个 NullRHI 场景各运行一次，原始结果见 [本轮报告](Results/2026-12-03-chaos-split/)。

| 场景 | 切分舰数 | 子刚体 | 保留部件 | 非零冲量回调 | 游戏线程切分（ms） |
|---|---:|---:|---:|---:|---:|
| Finch 密集 40 舰 | 1 | 2 | 95 | 40 | 1.26 |
| Finch 密集 40 舰 | 40 | 80 | 3800 | 40 | 6.42 |
| Finch 稀疏 20 舰 | 20 | 40 | 1900 | 0 | 3.22 |
| Catamaran 密集 2 舰 | 2 | 4 | 2162 | 2 | 2.88 |

耗时覆盖子体构建、登记、赋值、断言和旧 Actor 销毁。下一物理步的求解、恢复耗时、真实连接图断裂及正式玩法验收仍待测量。

## 严格门禁与趋势（2026-12-03）

`Tools/Migration/run-p0.ps1 -Strict` 向基准传入 `-BTBStrict`，结论由进程退出码表达：

| 退出码 | 含义 |
|---:|---|
| 0 | 测量有效，预算未越线 |
| 2 | 预算越线（GPU >14ms、显存 >6500MB、帧 p95 >16.67ms、装配 >300ms） |
| 3 | 一致性失败（V0/V1 胜出候选或穿透深度不一致） |
| 4 | 参数非法（场景、舰数、时长、SplitShips） |

每次运行同时写 `Saved/BTBBench/<场景>-budget.csv`（逐帧 frameMs 与 instanceUpdate）。JSON 增补 `strict`、`budgetCsv`、`budgetViolations`、`worstFrameMs`、`worstFrameAtSeconds`、`worstFrameIndex`。

趋势对照：

```powershell
node Tools/Migration/trend.mjs Docs/Migration/Results 10
```

任一指标准劣化超过 10% 时退出码为 2，可直接接入 CI。
