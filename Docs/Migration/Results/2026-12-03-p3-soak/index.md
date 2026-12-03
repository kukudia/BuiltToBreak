# P3 长稳验收（2026-12-03）

本页保存 `BTBSoak` 15 分钟连续交火的趋势数据与复现命令。机器为 RTX 3070 621.01、32 GB、1280×720 DX12；引擎 UE 5.9.0 / CL 60738873。

## 命令

```powershell
./Tools/Migration/run-p3-soak.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Minutes 15
# 复盘已有样本而不重跑：
./Tools/Migration/run-p3-soak.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Minutes 15 `
  -ExistingMemCsv 'Saved/BTBBench/soak-mem.csv' -ExistingReport 'Saved/BTBBench/soak-engagement.json'
```

## 负载

| 项 | 值 |
|---|---|
| 舰数 | 20（10/team，Finch） |
| 炮塔 | 80 |
| 驱动 | AI 经 `FInputFrame` |
| 耐久 | ×10000（15 分钟内不因击毁降低负载） |
| 窗口 | 暖机 10 s + 900 s；趋势只取 10 s 之后、结束前 10 s 的稳态样本 |
| 采样 | `BTBMemProbe` 1 s 间隔：物理/虚拟内存、显存、UObject 数 |

## 结果

| 指标 | 值 | 门槛 | 结论 |
|---|---:|---:|---|
| 稳态时长 | 878.9 s | ≥810 s | 通过 |
| 物理内存 | 2,795.9 → 383.5 MB | 增长 ≤139.8 MB | 通过（OS 回收，无增长） |
| 显存 | 628.5 → 698.0 MB | 增长 ≤200 MB | 通过（+69.6 MB，随后稳定） |
| UObject | 59,172 → 59,172 | 增长 ≤5,917 | 通过（0 增长） |
| 开火/命中 | 144,880 / 144,880 | >0 | 负载持续 |

原始汇总见 [soak.json](soak.json)，1 秒采样见 [soak-mem.csv](soak-mem.csv)，交火报告见 [soak-engagement.json](soak-engagement.json)。稳态窗口内物理内存被 Windows 工作集回收，因此增长为负；显存在 5 分钟内升到 698 MB 后稳定，未继续增长。

## 工具改动

- `BTBFleetEngagementGameMode` 新增 `-BTBSoak`：允许 900 s、耐久 ×10000，报告 `soak=true`。
- `run-p3-soak.ps1` 采样 `BTBMemProbe` CSV，剔除加载与退出样本，计算物理/显存/对象增长、斜率与门槛，写 `soak.json`。
- `-ExistingMemCsv`/`-ExistingReport` 允许对已归档原始样本重算，不重复消耗 15 分钟。

## 限制

1. 长稳负载是 20 舰而非 40 舰 L1；L1 另有 3×60 s 验收。
2. 物理内存受 Windows 工作集/分页回收影响，绝对值波动大；趋势结论以对象数与显存为主。
3. 采样的 1 s 间隔可能错过短时峰值；没有堆分配调用栈归因。
