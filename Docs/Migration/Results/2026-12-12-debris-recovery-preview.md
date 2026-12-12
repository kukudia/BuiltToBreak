# 残骸、返航结算与机库 Close 验证

2026-12-12，UE 5.9.0 / CL 60738873，Win64 Development Editor，DX12 RenderOffscreen。初始工作区干净，恢复点为 `961c3c0`，本次分支 `codex/debris-settlement-preview`。

四项变更已实现；7 项首轮专项和 13 项扩展回归通过。新增消散已在真实 PIE 渲染中确认。完整 `WorldEntry` 仍失败，不能把专项通过称为完整入口通过。

## 修改与风险对应

| 用户场景 | 实现入口 / 行为 | 验证 |
| --- | --- | --- |
| 空中长时间漂落或到达顶点 | `BTBDebrisSmoke::Tick` 不再按时间衰减到零，保持最低 0.35 发射比例；真实形状向下短扫确认落地后停止。 | `DebrisSmoke` 空中静止累计 15 秒仍发射，实际接触地板后源归零，旧烟消退，预算不超限。 |
| 波次已清但采集条件失效 | `AreBotsIdle` 过滤失效容器、无潜在供电的舱内采集器；`FinishRecovery` 在回收截止释放全部未交付/孤立占用，保留已入舱货物。采集在战间暂停，下波恢复。 | `CargoSpill` 覆盖保留金币/特殊货物、无采集器、失电舱内任务、已毁采集器孤立占用；`SiegeRecoveryDeadline` 从真实菜单生成卡住的空中采集器，归舱后跨过截止，验证一次结算、停止时钟及写盘。 |
| Close 同次点击穿透到另一机库 | `NotifyHitBoxClick` 锁存按压消费状态；`ReadBTBSiegeActions` 在按键释放前阻止同次场景选择。 | `SiegeSceneHangar` 实际 Close 后检查保持/释放/新按压，并断言恢复打开前的精确视角；`SiegeShipPicker` 通过。真实硬件鼠标手感未人工复验。 |
| 残留部件直接消失 | 共用 `UBTBDebrisDissolve`，使用原网格/实例和单 MID，立即停碰撞物理，默认 0.8 秒侵蚀后销毁；维修、战间扫描、自然到期和距离回收接入。 | `DebrisDissolve` 24 次生命周期循环、原实例位姿、半程材质进度、重复调用不延长；正式场景扫描、维修回归及 PIE 渲染通过。 |

潜在供电必须与当前耗电状态区分。采集容器在组装时启用 `bTrackAvailability`，保留原先“预留后请求电力”的启动顺序；没有把空闲时 `bWorking=false` 误判为永久断电。总截止仍处理真实网络供电不足、货舱无法交付、机器人导航阻塞等长时间等待。

## 执行与证据

- `Build.bat BuiltToBreakEditor Win64 Development -Project=... -WaitMutex -NoHotReload`：UHT/C++/链接通过。已有 `BTBPlayableGameMode.cpp:349` 的 double→float 警告不属于本次改动。
- `-run=BTBBakeGameVfx -unattended -d3d12 -RenderOffscreen`：创建并保存真实 `M_DebrisDissolve`，校验 147 个 VFX 包。首次检查不存在的新资产产生一次预期查找警告；后续代码已先检查包是否存在。
- `Saved/Logs/DebrisTarget.log`：7/7 Success。
- `Saved/Logs/DebrisFinal.log`：13/13 Success，包含 `CargoSpill`、`SiegeFleetRefit`、`SiegeInterwaveSweep`、`SiegeRecoveryDeadline`、`SiegeSceneHangar`、`SiegeShipPicker`、`Fracture`、`FragmentCleanup`、`FragmentGcRefit`、`DebrisDissolve`、`DebrisSmoke`、`LaserEndpoints`、`PieGcSoak`。
- 最后补齐已毁采集器的孤立占用清理后重新构建通过；`Saved/Logs/DebrisRecoveryFinal.log` 的 `CargoSpill` 与 `SiegeRecoveryDeadline` 2/2 Success，包含失电舱内任务和已毁采集器占用释放。现有 `M_StatusLamp` 缺失 ISM 使用标志的警告仍在，未涉及本次新溶解材质。
- 60.00 秒 PIE：9 次断裂/消散/强制 GC/维修循环，410 次发射；排空后激光和烟团活动数归零，编辑器正常结束。记录 [原始采样](2026-12-12-debris-recovery-preview/mem.csv)。这次短测验证新路径的回收，不替代之前的 [900 秒资源趋势记录](2026-12-12-laser-gc-memory.md)，也不能证明全项目没有泄漏。
- `Saved/Logs/DebrisAssetsFinal.log`：保存后重新加载新材质，240 个 Art 资产检查为 0 问题；[原有生效参数和引用逐项一致](2026-12-12-debris-recovery-preview/profile-preservation.json)。已停用的旧时间上限不参与比较；原缩放、烟率 50、直径 200 cm、粒子寿命和预算保留。
- `git diff --check`：通过。没有执行打包或人工键鼠验收。

机器可读结果：[automation.json](2026-12-12-debris-recovery-preview/automation.json)。资产检查：[art-verification.json](2026-12-12-debris-recovery-preview/art-verification.json)。

![PIE 中半程侵蚀的三块网格，青蓝边光与可见空洞](2026-12-12-debris-recovery-preview/dissolve.png)

截图来自 `PieGcSoak -BTBVfxCapture` 内的材质样件；上方三块是清场材质半程，中间为同场景激光，底部为持续参与断裂/维修的 Finch。它证明材质实际渲染，不是正式关卡全场景美术验收。材质规格、制作源和参数入口见 [GameVFX](../../GameVFX.md#残骸落地烟迹与清场消散2026-12-12)。

## 完整入口的剩余失败

`Saved/Logs/DebrisFirst.log`：`WorldEntry` Fail。该次正式探索→攻城链中两波均进入 Returning 并完成结算，未再停在未结算状态；但初次恢复货币为 44，夹具期望 42；第二波原载具因 Recovery stalled 被清理，引发后续货币精确数、备用舰观战和换舰断言失败。原始断言已存入 `automation.json`。这些失败在前一版本已经存在，本次没有扩大为探索货币与航线重做，也没有放宽原测试门槛。

本次结算专项保留了带货舰船并显式注入采集器阻塞，单独证明截止收尾、货物保留和只结算一次。完整 `WorldEntry` 仍需要继续定位随机的探索货币增量和舰船航线停滞。
