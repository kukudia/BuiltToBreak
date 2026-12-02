# P0 环境与基准运行说明

## 复现工作环境

| 项目 | 已核对的本机值 |
|---|---|
| UE 安装 | Epic Games Launcher 安装，`D:/Epic Installs/UE_5.9` |
| 实际引擎标识 | `5.9.0 / CL 60738873 / ++UE5+Release-5.9`，以 `Engine/Build/Build.version` 为准 |
| 项目关联 | `BuiltToBreak.uproject` 通过本机注册 GUID 找到此安装。新机器用 UnrealVersionSelector 关联相同 CL。 |
| 工具链 | MSVC 14.44.35207，Windows SDK 10.0.26100.0，UE 内置 .NET 10 |
| 磁盘 | 2026-12-03 D 盘约 216 GB 可用，距离 P0 的 250 GB 门槛约差 34 GB |
| 回退 | 先记录 Launcher 安装项并留存可恢复的 60738873 安装快照，记录来源与校验。仓库暂缺纲领所述 5.8.4 Spike 原档。已核实本机回退候选为 UE 5.8.4 / CL 58902052。取回原档后在隔离副本验证。 |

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

UE 的原生实例对照、查询重放、Chaos 探针和 `BTBBench` 启动入口仍待 P0 实现。实现后在此记录实际调用参数、退出码和报告路径。报告应附项目提交、引擎 CL、RHI/驱动、样本哈希、档位与重复序号，单次无效原因也要保存。首次运行后复估工期，并登记是否达到 P0 出口条件。
