# 载具断裂验收（2026-12-04）

在 BuiltToBreak 正式 checkout 使用 UE 5.9 Preview 2（CL 60738873）构建和运行。断裂从碰撞与武器伤害收集新毁部件，于载具的 PrePhysics Tick 一次提交。主体和新碎片从同一旧刚体继承运动。无驾驶舱时按 Unity 基线保留部件数最多的分量。

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-fracture.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Trace
```

- Editor 构建通过，58 项 `BTB.*` 自动化通过。`BTB.Sim.Fracture` 覆盖连续断裂、同一步两个武器命中、部件守恒和主体及碎片的质心速度。`BTB.Editor.WorldEntry` 从正式主菜单的探索按钮进入 PIE，注入武器命中后观察正常物理前更新移除叶子部件，再验证攻城和返回。
- Meridian 地图的攻城烟测通过，共部署两艘防御舰，生成和判定两艘敌舰被摧毁，并完成一次结算。
- 突发样本先关闭环境碰撞伤害并选定断点，再计时同帧伤害与断裂。16 艘各移除一个关节点，保留 1,488 个部件，生成 16 个碎片。含 CPU trace 总耗时 2.959 ms，2 秒后 UObject 增量 64。详见 [原始数据](fracture-burst.json)。

在 Unreal Insights 中打开脚本输出的 `.utrace`，导出 GameThread 的 `BTB_Fracture*` 和 `BTB_BuildChaosHull`。下表按 [原始事件](timing-events.csv) 中第一个到最后一个 `BTB_FractureCommit` 的时间范围统计，P95/P99 为单次事件的最近秩，用毫秒表示。各阶段可能嵌套，例如碎片生成包含其碰撞和外观初始化。

| 阶段 | 样本 | 总计 | P95 | P99 |
|---|---:|---:|---:|---:|
| 断裂提交 | 16 | 2.95 | 0.46 | 0.46 |
| 图规划 | 16 | 0.11 | 0.02 | 0.02 |
| Chaos 碰撞构建与重建 | 32 | 1.67 | 0.14 | 0.17 |
| 主体实例更新 | 16 | 0.09 | 0.01 | 0.01 |
| 碎片实例更新 | 16 | 0.01 | <0.01 | <0.01 |

本次使用 `-nullrhi`。实例更新时间来自游戏线程，Chaos 指标为形状构建及物理状态重建。旧采样同时包含选点，且预热期间允许碰撞损坏，碎片数量不同。还需同负载的前后对照来量化提速。Unity 实机位姿、速度上限和视觉效果仍待逐项对照。建筑地基、只断连接而不毁件、已脱离碎片继续受损不在本次载具路径的验收范围内。
