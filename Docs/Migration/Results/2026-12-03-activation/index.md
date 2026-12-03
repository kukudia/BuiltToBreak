# 激活集与唤醒审计归档 · 2026-12-03

UE 5.9.0 / CL 60738873，BuiltToBreakEditor Win64 Development，编辑器自动化。实现对应纲领 §4.3 的 M8 与路线 §14.3 的 `BTBWakeAudit` 接口。

## 命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

## 结果

| 检查 | 结果 |
|---|---|
| 编译 | Editor Development 通过，无新增 Error/Warning |
| 自动化 | `BTB.Sim.Activation`、`BTB.Sim.WakeAudit` 通过；完整 `BTB` 套件 12 项全部 Success |

夹具设置：速度阈值 1 cm/s、睡眠距离 30000 cm、唤醒距离 28000 cm（20 m 滞回）、睡眠延迟 1 s。

| 验收点 | 证据 |
|---|---|
| 安静 0.6 s 仍 Active；再 0.6 s 转 Sleeping | `BTB.Sim.Activation` |
| 移动、接近、射程、指令、受损各自阻止睡眠 | 同上 |
| 六类唤醒全部可达并记录原因 | 受损/玩家接近/射程/指令走输入；邻舰变化与时间跳跃走队列；计数逐类断言 |
| 立即唤醒优先于队列；静态单位不唤醒 | 同上 |
| 睡眠与唤醒阈值边界 | 30000 睡、28001 保持睡、28000 醒 |
| 固定容量与槽位复用 | 容量 2 满后返回 INDEX_NONE，释放后复用 |
| 审计独立复算 | 睡眠后只改输入不跑 `Step`，`FWakeAudit` 报出受损/接近/射程/指令/队列事件 |
| 审计 CSV | `slot,state,expectedReason` 表头与 `N,Sleeping,<Reason>` 行；状态/原因名称稳定 |
| 审计只查睡眠单位 | 同一输入下 Active 单位不产生违规 |

## 判据对照

| 纲领/路线要求 | 状态 |
|---|---|
| 6 类唤醒条件全部实现并有测试 | ✅ 自动化 |
| 禁止按部件轮询，检查粒度 = 单位 | ✅ API 以单位槽位为输入，无部件遍历 |
| `BTBWakeAudit` 独立规则重算 + `wake.csv` | ✅ 类与 CSV 已实现并有测试 |
| 每 10 帧运行时挂钩 | ✅ `UBTBSimulationSubsystem` 已接入（D-12） |
| 睡眠单位仍被 M9 覆盖 | ❌ M9 未开始 |

## 未覆盖

- 审计报告目录与断言失败后的自动落盘路径（当前写入 `Saved/BTBWakeAudit/<guid>/wake.csv` 并触发 ensure）。
- 多次违规去重与报告轮转（当前每次违规各写一份）。
- M9 统计模式对睡眠单位的覆盖与时间跳跃补算。
- 与回放哈希/确定性工具的结合。
