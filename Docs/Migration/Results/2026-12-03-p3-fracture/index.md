# P3 断裂突发验收（2026-12-03）

本页保存 `BTBFractureBurst` 的固定规模同帧断裂数据与复现命令。机器为 RTX 3070 621.01、32 GB；引擎 UE 5.9.0 / CL 60738873。

## 命令

```powershell
./Tools/Migration/run-p3-fracture.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

## 负载

| 项 | 值 |
|---|---|
| 舰数 | 16（Finch，95 部件/舰） |
| 触发 | 每舰选一个会分裂连接图的关节部件，施加致命伤害后同帧调用 `FractureDestroyedParts` |
| 物理 | Chaos，碎片继承质心线速度/角速度 |
| 观察 | 当帧重建耗时、碎片/保留部件、2 s 后 UObject 增量 |

## 结果

| 项 | 实测 | 门槛 |
|---|---:|---:|
| 断裂舰数 | 16 / 16 | 全部 |
| 碎片 | 299 | >0 |
| 保留部件 | 1,316 | >0 |
| 当帧重建 | 5.695 ms | ≤33 ms |
| 2 s 后 UObject 增量 | 300 | ≤1,000 |
| 结论 | `passed=true` | — |

原始报告见 [fracture-burst.json](fracture-burst.json)。8 舰样本同样通过（143 碎片、2.938 ms），16 舰作为正式记录。

## 实现要点

- `ABTBFractureBurstGameMode` 在固定镜头外生成 16 艘 Finch，逐舰用连接图寻找关节部件，伤害后同帧调用生产断裂路径。
- 报告当帧耗时、碎片/保留部件与 `GUObjectArray` 前后计数；2 s 后再采样一次，检查对象积压。
- `run-p3-fracture.ps1` 以 `-nullrhi` 运行，判定退出码、`passed` 与日志 `BTBFractureBurst: PASS`。

## 限制

1. 固定 16 舰，不是 L1 的 40 舰满编中断裂；没有与 40 舰交火同时触发。
2. 碎片在 2 s 内尚未全部到期清理，对象增量包含存活碎片；未记录 GC 回收后的最终值。
3. 只测 Chaos 生产路径，没有对照 Unity 断裂后的位姿/速度逐项数据。
