# P1 装配、伤害、建造与载具集成结果（2026-12-03）

## 环境与命令

- UE 5.9.0 / CL 60738873，`BuiltToBreakEditor Win64 Development`，`-nullrhi` 自动化。
- 复跑：`./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'`
- 结果：编译通过，**19 项 `BTB.*` 自动化全部 Success**（后续加入天气/攻城核心后仓库共 21 项）。日志在 `Saved/Logs/CI-<guid>.log`。

## 夹具数值

| 项目 | 实测 | 覆盖 |
|---|---:|---|
| Finch 部件数 | 95 | `BTB.Assembly.Ship` |
| Finch 总质量 | 592 kg | 同上 |
| Finch 质心（UE cm） | (1.858, 0, −141.064) | 含碰撞盒中心偏移；与按 Prefab 质量独立重算一致 |
| 驾驶舱实例 | 45 | 断裂保留规则 |
| 悬浮控制器实例 | 60 | 供电节点与悬浮参数来源 |
| 供电节点 | 38（2 发电机 + 8 中继 + 28 负载） | 载具注册 |
| 悬浮推进器 | 13 × 1600 N | 载具注册（1 760 000 kg·cm/s² 最大升力） |
| 载具盒形状 | 95 | Chaos 复合刚体 |

## 新增验证

| 测试 | 关键断言 |
|---|---|
| `BTB.Assembly.Ship` | 双盒质量 3 kg、质心 66.67 cm、惯量 XX 4683.33 / YY=ZZ 36350 kg·cm²；90° 旋转互换长轴惯量；Finch 装载失败保留旧数据；桥接部件移除后保留驾驶舱组、碎片质量与质心正确；驾驶舱被毁改保留最大组；全毁无输出；图与刚体部件数不一致被拒绝；`v + ω×r` 速度继承 |
| `BTB.Combat.Damage` | 折合质量、21 J 能量、阈值以下不扣耐久、比例伤害、上限、冷却边界、爆炸保护、禁用、最强接触优先、玩家冲击 (45.45 J / 20 N·s)、重置 |
| `BTB.Build.Grid` | 1×1×1 半格与 2×2×2 整格吸附、非对称尺寸转向重新锚定、旋转吸附到 90°、严格重叠、单驾驶舱、删除/撤销还原格位与部件数、旋转/移动撤销、构型存读往返 |
| `BTB.Flight.Propulsion` | 油门斜坡、停止、制动反向与 0.5 油门、75/20 cm/s 迟滞、25°/8° 转向迟滞、零响应、无供电仍请求、能力缓存与重置 |
| `BTB.Diag.Stats` | 9 个 `BTB.*` 计数器、名称唯一、确定性 CSV 与落盘、非有限值与越界忽略、`Emit()` 安全 |
| `BTB.Sim.World` | 固定步把悬浮力与稳定角速度写入 `IUnitBody`、失电停止写入、重连恢复 |
| `BTB.Sim.Vehicle` | 生产载具装配、95 盒形状、592 kg 质量覆盖、38 供电节点、悬浮施力（9 步 117 次）、双发电机失电停推、恢复供电、升降目标、Q/E 每步 20 cm 与松开吸附 |

## Insights 通道实测

`BTB.*` 计数器除单元测试外，已用真实 trace 验证：

```powershell
UnrealEditor-Cmd.exe BuiltToBreak.uproject -unattended -nullrhi -nosplash -nosound `
  -ExecCmds="Automation RunTests BTB.Sim.Vehicle" -TestExit="Automation Test Queue Empty" `
  -trace=cpu,counters -tracefile="Saved/Traces/vehicle-counters.utrace"
```

8 MB trace 中可检出全部计数器名：`BTB.Ships`、`BTB.Ships.Active`、`BTB.Ships.Sleeping`、`BTB.Ships.Static`、`BTB.Sim.Steps`、`BTB.Sim.DroppedMilliseconds`、`BTB.Power.Rebuilds`、`BTB.Flight.HoverUnits`、`BTB.Assembly.Fragments`。说明 `Emit()` 与 Counters 通道在运行时生效，不依赖单元测试的本地快照。

## 已知边界

- 自动化世界由 `UWorld::CreateWorld` 创建，`World->Tick` 会推进 tickable 子系统但不驱动 Actor Tick 函数，`BTB.Sim.Vehicle` 因此显式调用载具 `Tick`；游戏循环下由引擎正常调度。裸世界也不推进 Chaos 物理，所以该测试只断言“力进入刚体”，位移曲线留给 PIE/打包运行与 P0 断裂探针。
- 运行时断裂（新建碎片刚体、速度继承、供电重注册）属 C01，P2 接入；当前覆盖到装配与断裂计划。
- 玩家按键映射（Q/E/WASD）与 Unity 运行时数值对照未做。
- 目录新增字段后，任何旧目录缺 `massKg`/`durability`/`gridSizeCells` 都会被拒绝；这是有意的严格校验。
