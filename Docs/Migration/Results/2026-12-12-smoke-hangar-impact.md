# 2026-12-12 Z 轴烟迹与机库碰撞破坏

烟迹已改为按世界 Z 轴点速度绝对值控制发射率；机库逐砖碰撞和区域爆炸现在进入同一耐久/支撑图。构建基线 ea3fee9，分支 codex/smoke-rate-hangar-impact；UE 5.9.0 / CL 60738873，Win64 Development Editor、DX12 RenderOffscreen，未打包或人工键鼠验收。

> 本报告的独立机库壳体破坏实现已被[Base 统一模块方案](2026-12-12-unified-base-hangar.md)取代；烟迹记录仍有效。

## 实现与不变量

| 路径 | 调整 | 保留 |
|---|---|---|
| BTBDebrisSmoke::Tick | abs(Velocity.Z) 在速度门限间映射 Spawn Rate；无发射器时间上限或首次触地永久移除；所有源比例共享预算，移动线段内插值 | DA_GameVFX 手工发射率 50、烟团直径 200 cm、单团 1.8 秒淡出及 2048 团上限 |
| Hangar::HandleShellCollision | 逐砖 QueryAndPhysics 替代无敌平滑板；真实冲量/质量估计速度并复用 DamageEnergyJoules，下一 Tick 扣砖耐久 | 旧组件身份及关卡序列化数据，砖耐久 600，现有砖材质/位姿 |
| Stage::DamageBaseSphere → Hangar::ApplyShellBlast | 所有 Bay 接收区域爆炸，按距离衰减伤害并切断范围内邻接边，统一 BFS 检查失撑 | 原爆炸半径、伤害与陨石触发方式 |
| Hangar::RepairShell | 同时恢复连接与耐久，ResetShellState 先清空邻接表 | 既有维修入口、报价和碎片消散 |

上升和下落均发烟，纯水平运动、静止与竖直速度低于门限时不发烟；再次竖直移动可恢复。单个烟团保留淡出寿命，避免无限积累。高负载下所有源同步按比例降低密度；不再让先遍历的源占满预算而使其他源周期性停发。碰撞安全速度默认 300 cm/s、伤害系数 0.1/J 在机库 Details 可调；本次未覆写任何二进制资产或关卡。

## 实际验证

- C++ / UHT / 链接：Build.bat BuiltToBreakEditor Win64 Development -Project=… -WaitMutex -NoHotReload 通过。
- BTB.Editor.HangarEnvironmentDamage：从正式菜单进入 Meridian，低伤害生产爆炸（Damage=1）切断连接并脱落；维修恢复砖数与支撑图；500 kg、6000 cm/s 的普通落石无爆炸回调也能打坏屋顶；正式 ABTBMeteor 物理命中并移除砖块。两次通过。
- BTB.VFX.DebrisSmoke：水平运动零发射；持续竖直运动 15 秒内每个采样间隔发射，超出旧时间限制；较慢上升发射率低于快速下落；静止排空、再次运动恢复、源销毁及旧烟清理；8 个源/64 团饱和预算连续 30 次采样均获得发射机会。通过。
- 渲染回归批次 10 项：9 通过，SiegeRecoveryDeadline 因加速 Tick 内正常吸币而使货物 72→100 的精确断言失败。原始输出见 [rendered-regressions.json](2026-12-12-smoke-hangar-impact/rendered-regressions.json)。修正测试夹具后 SiegeFleetRefit 与 SiegeRecoveryDeadline 2/2 通过；最后结果覆盖全部 10 个专项入口，见 [final-fixtures.json](2026-12-12-smoke-hangar-impact/final-fixtures.json)。
- 60.01 秒 PIE：9 次断裂/消散/GC/维修、410 次激光，最终烟团和活动激光均为零，编辑器正常退出。[内存原始采样](2026-12-12-smoke-hangar-impact/mem.csv)；此短测验证释放路径，不证明整个项目不存在内存泄漏。
- git diff --check：通过。
- 连续三帧真实渲染样件：800 cm/s 竖直上升立方体，在约 2.0、2.5、3.0 秒采集；烟柱随物体连续移动，无周期性整段关闭。三帧存于本报告同名目录。它是受控样件视觉检查，不是正式关卡完整美术验收。

![竖直上升烟迹，第一帧](2026-12-12-smoke-hangar-impact/VerticalSmoke1.png)

![竖直上升烟迹，第三帧](2026-12-12-smoke-hangar-impact/VerticalSmoke3.png)

### 测试夹具调整与失败保留

首次批次的 SiegeFleetRefit 预期单部件报价 5，实测 6；起飞与真实砖体接触产生了额外耐久损失。单部件损毁夹具改在起飞后恢复存活部件耐久再注入指定损毁，保留精确单部件价格断言；后续真实返航接触仍计入实际停泊报价和扣费，复测通过。[首次原始输出](2026-12-12-smoke-hangar-impact/first-run.json)。

SiegeRecoveryDeadline 直接用剩余时长调用 Stage::Tick，会先通过 UpdateCollection 将附近可吸币包瞬间送进舱，再执行截止结算。测试在截止前将未收集的币包移出吸取范围，保持卡住的特殊物品采集器与全部生产结算逻辑，继续精确验证截止前已存货物数量。生产吸取和货物规则未放宽。

复现命令（引擎路径按本机安装）：

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Build/BatchFiles/Build.bat' BuiltToBreakEditor Win64 Development '-Project=D:/git_projects/UE/BuiltToBreak/BuiltToBreak.uproject' -WaitMutex -NoHotReload
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' 'D:/git_projects/UE/BuiltToBreak/BuiltToBreak.uproject' -unattended -d3d12 -RenderOffscreen -nosplash -nosound -BTBSmokeCapture -BTBVfxSoakSeconds=60 '-ExecCmds=Automation RunTests BTB.VFX+BTB.Editor.HangarEnvironmentDamage+BTB.Editor.SiegeSceneHangar+BTB.Editor.SiegeFleetRefit+BTB.Editor.SiegeShipPicker+BTB.Editor.SiegeInterwaveSweep+BTB.Editor.SiegeRecoveryDeadline' '-TestExit=Automation Test Queue Empty'
```

## 验证边界

未运行整套 BTB 或 WorldEntry；上一份 [完整入口报告](2026-12-12-debris-recovery-preview.md) 中的随机探索货币与第二波航线问题不由本次专项代替。未重新进行 900 秒压力测试、打包、自然天气长时间命中或真实玩家操控验收。M_StatusLamp 的既有 ISM 使用标志警告仍存在。