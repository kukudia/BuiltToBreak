# P01 无线供电移植归档 · 2026-12-03

UE 5.9.0 / CL 60738873，BuiltToBreakEditor Win64 Development，编辑器自动化（EditorContext + ProductFilter）。功率参数由固定 Unity 提交 `a07efb538dd96963cad2bf084ca840326cdeeade` 的 Prefab 导出到 [部件目录](../../../Config/DesignParts.json)。

## 夹具

[Finch.design.json](../../Fixtures/Finch.design.json)：95 部件，其中 2 发电机（每台 4000）、8 中继（覆盖盒 500 cm、互连盒 1000 cm）、28 负载。负载额定合计 3090。

## 命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
node Tools/Migration/export-design-parts.mjs D:/git_projects/Unity/HY-Sandbox --check
```

## 结果

| 检查 | 结果 |
|---|---|
| 编译 | Editor Development 通过，无新增 Error/Warning |
| 自动化 | `BTB.Design.Preview` / `BTB.Design.Store` / `BTB.Design.Topology` / `BTB.Power.Catalog` / `BTB.Power.Finch` / `BTB.Power.Network` 全部 Success（6 个） |
| 目录核对 | 15 个部件定义与固定 Prefab 一致，其中 10 个带供电组件 |
| 发电机输出 | 8000，与导出值一致 |
| 负载额定需求 | 3090，与导出值一致 |
| Finch 分配 | 28 个负载全部工作，`currentPower` 等于各自 `max(minWorkingPower, standardWorkingPower)`；8 个中继的 `availableNetworkPower` 均为 8000 |
| 失电 | 移开唯一覆盖某负载的中继后，该负载 `currentPower=0`、`potentialPower=0`、`working=false`、`efficiency=0`；其余负载保持原分配 |
| 重连 | 中继回到原位后，全部节点状态逐项恢复 |
| 失去全部发电 | 所有负载 `currentPower=0`、`working=false`，中继输出为 0 |

## 判据对照

| ParityMatrix 验收点 | 状态 |
|---|---|
| 失电后清除旧分配并停用负载 | ✅ Finch 自动化 |
| 重连恢复 | ✅ Finch 自动化 |
| Unity 运行时分配值对照 | ❌ 未做，需在 Unity 同一场景采样 |

## 未覆盖

- Unity 运行时在同一 Finch 场景下的分配数值与状态机对照。
- 真实飞行/武器控制对 `bWorkRequested` 的驱动（F01/F02 接入口）。
- 40 舰供电重建耗时与空间索引 A/B；当前为按脏标记重建的 `O(R² + R(G+L))` 盒检查。
- 编辑器可视化、UI 与音效反馈。
