# 功能美术目录、推力惯性与残骸烟迹（2026-12-12）

基线 `88277a3`，UE 5.9.0 / CL 60738873，Win64 Development Editor。实现入口和源码关联函数图见 [美术组织说明](../../Art-Gameplay-Organization.md)。

## 实施

- Art 实际包按 Propulsion、Weapons、Cargo、Bots、Power、FlightControl、Structure 分类；特效按 Weapons、Destruction、Shared 分类。通过 UE AssetTools 迁移、修复引用、重存包并移除 Redirector。商业派生模型和图标继续仅保留本地。
- 修复上一轮 Data 目录移动遗留的加载入口和包引用，保留旧 Data 包输入重定向，同步 Cook 目录。
- 六类推进器读取部件资产中的 N 和 N/s。Universal 切向、输入释放、负载关闭及失电都改变目标值，实际力按同一变化率过渡。断裂重注册保留幸存推进器输出；失去悬浮控制器时保留残余升力衰减。喷焰使用实际输出。机库引导共用限速状态，并调整接近与制动响应以适配惯性。
- F1/F2 与普通 HUD 共存，允许重叠，不再为它们隐藏标记、重排战报或全局阻塞选舰、机库确认及飞行；暂停 UMG 保持高层。
- 放大爆炸、炮口、弹迹和激光；Debris 接入原创可编辑烟材质与网格，参考 HY-Sandbox 实际 `DetachedPartSmokeTrail.cs` 的点速度、初始残烟和发射衰减规则。

## 验证结果

| 检查 | 实际结果 |
| --- | --- |
| UHT / Development Editor 构建 | 通过。既有 Demo 计时器 double 到 float 警告仍存在。 |
| Art 迁移 | 引擎保存并独立重载；无旧 Art/Data 依赖或 Redirector。清单为本机 `Saved/ArtAssetMoves.csv`。 |
| 本地商业美术恢复 | DX12 烘焙完成，17 类匹配部件、38 张工坊图标；`BTBBakePartArt -VerifyOnly` 独立检查 235 个资产包通过。UE 自有 Base Core 没有导入图标契约，校验与生成使用同一空引用规则。 |
| 推力与残骸行为 | `BTB.Sim.HoverInertia`、`BTB.Sim.Vehicle`、`BTB.Sim.Fracture`、`BTB.Editor.ExplorationThrusters`、`BTB.VFX.DebrisSmoke` 通过。覆盖切向残余输出、额定变化率、失电恢复、控制器丢失后的重绑定、烟源销毁及粒子清理。 |
| 攻城与 UI | `SiegeFleetRefit`、`SiegeInterwaveSweep`、`SiegePilotDeathCamera`、`SiegeSceneHangar`、`SiegeShipPicker`、`PauseMenu` 通过，未增加原有出库测试的等待时限。 |
| 整套 BTB | `ArtThrustFinal2.log`：103 项执行，102 通过，1 失败。`WorldEntry` 在攻城结算、换舰和货物链失败，不能称整套通过。既有 [12 月 8 日记录](2026-12-08-cockpit-blast.md) 包含同类失败，本轮未隔离确认是否完全同因。 |
| DX12 实际画面 | P2 Demo 完成 15 秒、81 帧并编码视频。抽帧确认放大的激光、爆炸以及飞散残骸的世界空间烟迹可见，旧烟在源移除后继续淡出。炮弹弹迹尺寸通过资产重读，本轮录像主要覆盖激光。 |
| Git / LFS | `git diff --check` 通过；新增 `.uasset` 由 LFS 跟踪，本地商业派生资产未暂存。 |

原始日志位于本机 `Saved/Logs/`：`ArtReloadFinal.log`、`FunctionalPartArtBake.log`、`FunctionalPartArtVerify2.log`、`ArtThrustFinal2.log`。只读资产数值报告为 `Saved/ArtVerification.json`。

画面证据：`LocalArtifacts/P2/Demo/P2-20261212-135123/Demo-*.png`、`LocalArtifacts/P2/Demo/ArtVfxContact.png` 和 `P2-Demo.mp4`。这些运行产物遵循项目规则不提交。

## 调查过程与剩余缺口

初次全套执行被 UE `DevHttp/CurlHttpClient.cpp:1393` 的 DDC IO 线程断言中断，不能计作测试通过；改为顺序复跑后完成上述 103 项。最初的独立 `-game` 攻城渲染烟测在步骤 1 超时，没有取得有效 HUD 截图；正式 PIE 的出库、机库与暂停测试随后通过，但不能替代独立运行验收。

WorldEntry 全流程失败、独立攻城渲染烟测、炮弹近景、HUD 遮挡下的人工点击手感、高并发烟迹性能和重新打包仍需验收。本轮没有执行打包或高并发帧时测量。已知失败没有通过放宽断言或延长等待来掩盖。

复跑命令见 [工具说明](../../../Tools/Art/README.md)。全套运行使用 `-d3d12 -RenderOffscreen -unattended -nosplash -nosound -ExecCmds="Automation RunTests BTB" -TestExit="Automation Test Queue Empty"` 和独立 `-UserDir`；在本机串行执行 UE 进程，避免缓存服务相互干扰。
