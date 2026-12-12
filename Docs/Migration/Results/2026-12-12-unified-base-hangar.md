# 2026-12-12 Base 与机库共用模块破坏

机库壳体已成为 Base 的普通模块；删除独立耐久、连接 BFS、破坏、维修和碎片实现。基线 93ae112，分支 codex/unify-base-hangar-destruction；UE 5.9.0 / CL 60738873，Win64 Development Editor，DX12 RenderOffscreen。

## 参考依据与实现

只读核对 HY-Sandbox 提交 d74c0bd2f4dd861f0981d936df789de633da9b5f（统一船/建筑/体素爆炸）、9751e0395800e4de32a409ee836233b8f1a32266（统一部件销毁与重组）及当前 ExplosionPropagation、ExplosionDamageSession、DestroyManager、HangarModule。

| 风险 | 最终处理 | 证据 |
|---|---|---|
| 机库独立图无法连接 Base | 部署时把真实瓦片作为金属 2×2×1 普通模块加入同一 StructureDesign，然后统一 ConfigureSupport | UnifiedStructure 中只有外部 Base 砖接地，整个机库靠它支撑；摧毁该砖后整壳失撑 |
| 普通伤害把范围接缝全部切断 | 源 Explosion 传到 Building/Base，和 Vehicle 调用同一 ShouldSeparatePart；逐块采样源概率后断开该块连接 | 两个结构消费者均验证概率 0/1；正式入口验证无源配置的非致命区域伤害不切连接 |
| 耐久、图标、报价重复维护 | Hangar 只记录 Base 模块索引范围，生产 HUD 直接遍历 Base::GetLiveModuleCondition，维修只恢复 Base | 正式菜单进入 Meridian 后验证受损状态、统一报价与恢复；附 DX12 图 |
| 物理命中在 Chaos 回调销毁组件 | 共享 Structure 以冲量/质量估算法向速度，用 DamageEnergyJoules，弱委托下一 Tick 扣耐久 | 普通 500 kg / 6000 cm/s 落石无爆炸回调，及正式 500 kg / 5000 cm/s Meteor 均破坏屋顶 |
| 修复保留断裂或旧碎片 | RestoreModules 同时恢复连接和耐久，以既有消散流程回收旧碎片；占位查询忽略本次将被回收的自有碎片，保留外来物体阻挡 | Base/Building 拆外部支撑后恢复，再次检查无立即塌落；新增自有/外来障碍区分测试 |

建筑与基地保留地基支撑策略，载具保留驾驶舱/主组策略，没有强行合并这些业务差异。爆炸连接变化与支撑重组在来源施加后续冲量之前完成。机库布局、门、材质及构型输入未改；旧序列化预览组件保留身份并禁用运行时碰撞。普通砖尺寸、耐久与材料属性取现有目录，取消硬编码的独立机库砖耐久。旧关卡 ReadBaseLayout 同样展开为 Base 模块，避免复活另一套破坏状态。

## 实际验证

- C++ / UHT / 链接完整构建成功；编辑器已由用户保存并关闭，未使用 Live Coding 替代结构改动构建。
- DX12 10/10：Collision、HangarEnvironmentDamage、SiegeFleetRefit、SiegeIslandBoundary、SiegeRecoveryDeadline、SiegeSceneHangar、SiegeShipPicker、StructureBudget、UnifiedStructure、Fracture。
- 完整构建后补跑 HangarEnvironmentDamage（带 BTBStructureCapture）1/1 成功，编辑器正常退出；核验受损图标、落石及正式陨石画面。[原始自动化事件](2026-12-12-unified-base-hangar/automation-events.json)。
- git diff --check 通过。
- 首轮 WorldEntry 失败包含旧可见性断言：Base 已使用批绘制，单模块组件本来就不可见。夹具改为检查绘制实例存在及该缺失模块恢复 QueryAndPhysics，未改生产可见性。
- 第二轮 WorldEntry 确认上述修复断言通过；另记录到维修被残骸阻挡及第二波航线停滞后的货物/备用舰断言失败。加入自有碎片排除与外来障碍回归后复测：SiegeFleetRefit、SiegeShipPicker、UnifiedStructure 3/3 成功；WorldEntry 的屋面恢复和基地维修断言全部通过。WorldEntry 仍为 Fail，剩余 6 条断言均为既有第二波 Recovery stalled 清理原带货舰后，备用舰观战/换购和精确货物数量的连带失败。两波均已结算，无新增模块/爆炸/图标/维修断言失败；未以此宣称整链通过。详见 automation-events.json 的 UnifiedRepairFinal。

![正式 Meridian，机库砖共用 Base 受损图标](2026-12-12-unified-base-hangar/DamagedIcon.png)

![同机位，正式陨石碰撞破坏](2026-12-12-unified-base-hangar/MeteorDamage.png)

图标来自生产 F2；密集近邻损伤时仍会重叠，本次未改 HUD 图标布局。截图展示单次受控命中，不代表自然天气长时间验收。

复现（使用独立存档目录、顺序执行 UE 进程）：

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Build/BatchFiles/Build.bat' BuiltToBreakEditor Win64 Development '-Project=D:/git_projects/UE/BuiltToBreak/BuiltToBreak.uproject' -WaitMutex -NoHotReload
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' 'D:/git_projects/UE/BuiltToBreak/BuiltToBreak.uproject' -unattended -d3d12 -RenderOffscreen -nosplash -nosound '-UserDir=D:/git_projects/UE/BuiltToBreak/Saved/Automation/UnifiedVerify' '-ExecCmds=Automation RunTests BTB.Combat.Collision+BTB.Editor.HangarEnvironmentDamage+BTB.Editor.SiegeFleetRefit+BTB.Editor.SiegeIslandBoundary+BTB.Editor.SiegeRecoveryDeadline+BTB.Editor.SiegeSceneHangar+BTB.Editor.SiegeShipPicker+BTB.Editor.StructureBudget+BTB.Editor.UnifiedStructure+BTB.Sim.Fracture' '-TestExit=Automation Test Queue Empty'
```

## 剩余边界

未做 Win64 重新打包、人工键鼠实玩、长时间内存压力和 Unity/UE 数值逐帧对照。旧关卡 ReadBaseLayout 分支仅编译/调用审查，正式回归使用构型部署入口。StructureBudget 通过不代表增加实体模块后的完整性能验收。本次不据此宣称历史 WorldEntry 随机货物及第二波回收航线问题已经解决。