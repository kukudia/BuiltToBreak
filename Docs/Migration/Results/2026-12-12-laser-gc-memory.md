# 激光端点与长期运行崩溃检查

已从本机崩溃记录确认一条碎片回收后的失效引用路径，并修复载具和机库外壳的同类记录方式。此次崩溃不是内存耗尽；是否存在其他泄漏，需要结合限定负载的长期采样判断。

## 崩溃证据与修复

输入记录：本地 `Saved/Crashes/UECC-Windows-8EFD42214C5C6B277B715F8EF72B1BDE_0000/CrashContext.runtime-xml`。运行 616 秒时，`bIsOOM=0`，进程物理内存 2,244,517,888 bytes；断言为 `UObjectArray.h:1077` 的 `Index >= 0`。堆栈如下，省略无关引擎帧与机器标识：

```text
FUObjectArray::IndexToObject
ABTBVehicle::GetDockRefitQuote (BTBVehicle.cpp:1136, 修复前)
ABTBSiegeStage::AdvanceHangarFlight (BTBSiegeRecovery.cpp:77)
ABTBSiegeStage::UpdateHangarRoutes
ABTBSiegeStage::Tick
```

`SpawnedFragments` 原来是没有 `UPROPERTY` 的 `TArray<TObjectPtr<ABTBFragment>>`。`TObjectPtr` 本身不会让未反射的容器受到 GC 跟踪；碎片销毁并被回收后，连 `IsValid(Fragment)` 都可能先解引用失效地址。[载具](../../../Source/BuiltToBreak/Public/Sim/BTBVehicle.h) 和 [机库](../../../Source/BuiltToBreak/Public/Siege/Hangars/BTBSiegeHangar.h) 现在保存弱引用，访问时先解析，生成新碎片时清理失效条目。碎片计数只统计有效 Actor。未通过强引用延长已废弃碎片的生命周期，也未修改构型或存档格式。

以下为源码推导的生命周期图；回归入口是 [FractureTest.cpp](../../../Source/BuiltToBreak/Private/Sim/Tests/FractureTest.cpp)：

```mermaid
flowchart LR
    Spawn["ABTBVehicle::SpawnDetachedFragment"] --> Handles["SpawnedFragments · 弱引用"]
    Expire["碎片销毁 / 自然过期"] --> GC["UE GC 回收"]
    Handles --> Quote["ABTBVehicle::GetDockRefitQuote"]
    GC -.-> Invalid["弱引用解析为空"]
    Invalid --> Quote
    Quote -->|跳过已回收碎片| Refit["ABTBVehicle::RefitAtDock"]
    Hangar["ABTBSiegeHangar::ClearShellDebris"] -->|同样先解析弱引用| Safe["只销毁仍有效的 Actor"]
```

## 特效调整与资产保留

参考提交来自 HY-Sandbox：`6aeb8ab77a20ea71203165cd75c2b98df3afad8b`，标题为 `Improve laser beam endpoint feedback`。本次对齐其激光轮廓、未命中末端 13% 衰减、真实命中表面亮斑和八条外向火花、局部坐标跟随及表面丢失后 45 ms 快速消退。UE 制作源、资产预算、可调字段及源码函数图见 [GameVFX](../../GameVFX.md)。

当前工作起点为 `4187896`，包含用户刚保存的 `DA_GameVFX`。烘焙只补齐新激光资产引用，保留已有宽度、寿命、爆炸缩放、烟雾发射量与尺寸。专用激光材质不会改变实弹与维修束的共享材质。四个生成资产可在 Content Browser 编辑，程序化材质和网格制作代码保留在仓库内。

## 内存检查范围

- 已审查：载具、机库与建筑碎片记录，特效组件/MID 所有权，Niagara 完成路径，烟雾粒子与源清理，回收系统碎片/掉落物列表，以及天气 Actor 的寿命与材质持有方式。这是针对相关生命周期的审查，不是全仓逐行审计。
- 确认并修复的诊断问题：[MemProbe](../../../Source/BuiltToBreak/Private/Diag/BTBMemProbeSubsystem.cpp) 原来的 `objectCount` 是历史 UObject 槽位高水位；现在记录分配槽数减空闲槽数，仍可能包含待 GC 对象。原来的 CSV 历史行永久保存在数组中，现在每 30 行追加到文件并清空缓冲。探针未启用时，原采样数组不会增长。
- 长测使用真实 DX12 PIE，重复激光、运动碎片烟雾、销毁、强制 GC 和维修；最后停止发射并排空特效。它验证此负载下的资源趋势，不代表所有攻城、探索、插件和资产组合均无泄漏。

## 验证记录

UE 5.9.0 / CL 60738873 / Win64 Development Editor / DX12，真实 Editor PIE。回归日志 `Saved/Logs/LaserShort.log` 与 `Saved/Logs/LaserShort2.log` 分别显示 `BTB.Sim.Fracture`、`FragmentGcRefit`、`TurretFire`、`DebrisSmoke`、`LaserEndpoints` 与 8 秒 `PieGcSoak` 全部 Success；20 次碎片实际销毁、强制 GC 与维修通过，测试中渲染了移动目标命中束和未命中末端衰减截图 `LocalArtifacts/VFX/LaserEndpoints.png`。材质实例标记修复后烘焙日志 `Saved/Logs/LaserAssetBake2.log` 校验通过，无警告。

15 分钟 PIE 运行命令：

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' `
  'D:/git_projects/UE/BuiltToBreak/BuiltToBreak.uproject' `
  -unattended -d3d12 -RenderOffscreen -nosplash -nosound `
  -BTBVfxSoakSeconds=900 -BTBVfxCapture `
  '-UserDir=D:/git_projects/UE/BuiltToBreak/Saved/Automation/LaserSoak900' `
  '-ExecCmds=Automation RunTests BTB.VFX.PieGcSoak' `
  '-TestExit=Automation Test Queue Empty' `
  '-abslog=D:/git_projects/UE/BuiltToBreak/Saved/Logs/LaserSoak900.log'
```

长测于 900.01 秒完成，177 次断裂/回收/维修循环、7,903 次发射；停止发射后激光活动数与烟团数均归零，PIE 正常结束。没有再次出现失效碎片断言。采样 891 行，稳态窗口为 60～885 秒，共 817 行。原始数据、汇总和图表保存在 [CSV](2026-12-12-laser-gc-memory/mem.csv)、[JSON](2026-12-12-laser-gc-memory/report.json) 和 [曲线](2026-12-12-laser-gc-memory/memory.png)。

| 指标（稳态首末各 30 秒中位数） | 起点 | 末点 | 变化 |
| --- | ---: | ---: | ---: |
| 分配的 UObject 槽位 | 96,150 | 96,148 | −2 |
| DXGI 本地显存 MB | 2,351.61 | 2,351.61 | 0 |
| 进程提交内存 MB（UsedVirtual） | 6,693.23 | 6,706.29 | +13.06（约 0.20%） |
| 进程物理驻留 MB | 4,412.02 | 620.63 | −3,791.39 |

本次未观察到未回收 UObject 或显存随重复发射持续增长。提交内存仍有约 0.80 MB/min 的缓慢正斜率；编辑器期间记录了 15,829 行 Niagara 日志，日志与原生缓存可能影响该数值，未做分配栈归因，不能据此宣称所有原生分配均无泄漏。物理驻留量会随系统与缓存变化，不能把其下降当作提交内存释放的证明。

探针 CSV 位于 `Saved/Automation/LaserSoak900/Saved/BTBBench/vfx-pie-mem.csv`；实际日志 `Saved/Logs/LaserSoak900.log` 保留在本机。本文只归档相关计数和曲线，不提交含机器标识的原始崩溃 XML。

以下脚本排除 60 秒暖机与 15 秒特效排空，输出原始序列的中位数、斜率、峰值和图表：

```powershell
python Tools/Diagnostics/summarize-vfx-memory.py `
  Saved/Automation/LaserSoak900/Saved/BTBBench/vfx-pie-mem.csv `
  --log Saved/Logs/LaserSoak900.log --seconds 900 --warmup 60 --drain 15 `
  --output Saved/BTBBench/vfx-pie-memory.json --plot Saved/BTBBench/vfx-pie-memory.png
```

该负载只证明本文范围。所有地图、插件和内容组合的长期表现，以及微小原生分配增长的堆栈归因，仍未覆盖。


## 整套回归的限制

最终构建通过。`Saved/Logs/LaserFullSuite.log` 在执行 107 项测试时，前 97 项完成，其中 96 通过、`BTB.Editor.WorldEntry` 失败。失败位于波次结算计时、天气门槛、货物返存与换舰链，上一轮 `2026-12-12-art-thrust-vfx.md` 已记录同类失败；本轮未证明完全同因，不能称整套通过。正式机库维修、波间清理与攻击返航测试均通过。

随后新增 `LaserEndpoints` 测试曾错误地直接调用 `Deinitialize`，UE 在销毁世界时再次反初始化，触发 `WorldSubsystem.cpp` 的 `bInitialized` 断言。已删除该测试中的手动调用；正常的 PIE 退出由 `MigrationEditor.PIEExit` 覆盖。该测试错误与用户 616 秒崩溃的碎片失效引用堆栈不同，修复后的剩余测试单独补跑，结果见后续记录。


补跑 `Saved/Logs/LaserRemainder.log` 的 11 项全部通过，包含修正后的激光端点、真实碰撞表面的短版 PIE/GC、天气、地形与正常 PIE 退出。合并去重为 107 项：106 项通过、1 项 `WorldEntry` 失败；机器可读清单见 [automation.json](2026-12-12-laser-gc-memory/automation.json)。`TurretFire` 中移动炮口与同炮口复用断言通过，`LaserEndpoints` 中负缩放法线、目标被回收和组件池重复复用断言通过。


独立 Editor Python 重载检查通过：`LaserAssetVerify.log` 为 0 errors / 0 warnings，239 个功能美术资产可加载，0 个旧路径依赖或 Redirector 问题。14 个已捕获标量字段与 4 个特效槽（System、Scale）均与 `4187896` 后的原始快照完全相同；新激光网格引用可重载。参数对照见 [profile-preservation.json](2026-12-12-laser-gc-memory/profile-preservation.json)。最终真实碰撞表面样帧见 [laser-endpoints.png](2026-12-12-laser-gc-memory/laser-endpoints.png)：左端为目标/末端，右端为枪口，橙色命中束接触旋转方块，蓝色未命中束在末端淡出。

静态检查：最终 Editor/UHT 构建通过（Demo 计时器既有 double→float 警告保留）；`git diff --check`、Parity CSV 列数、新 C++ CRLF 检查、Python Black 检查通过。本次未执行打包、全场高并发帧时和分配栈级泄漏归因。
