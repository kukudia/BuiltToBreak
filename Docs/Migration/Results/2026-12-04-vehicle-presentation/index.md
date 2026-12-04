# 载具基础美术与批处理验收（2026-12-04）

本轮为 HY-Sandbox 的 UE 载具和断裂碎片加入可编辑的基础表现层。目标是保留构型部件辨识度，同时避免每个部件创建独立 Actor、材质实例或 Tick。

## 交付

- `VehicleVisuals` 以一个 `UInstancedStaticMeshComponent` 批量提交部件盒变换。
- 共享材质 `Content/BTB/Vehicles/Materials/M_HullFinish.uasset` 使用每实例 RGB 数据绘制面板边缘与金属粗糙度。
- 颜色由构型部件类型稳定派生；驾驶舱、推进器、炮塔和发电机有明确色相，普通外壳按部件 ID 保持稳定变体。
- 断裂碎片复用源材质和颜色，不改变现有 Chaos 刚体、速度继承或生命周期。

## 实际验证

| 检查 | 结果 |
|---|---|
| UE 5.9 Editor 编译 | 通过，13 actions；仅既有 C4305 警告 |
| `BTB.Sim.Vehicle` / `BTB.Sim.Fracture` | 通过；完整套件 58/58 Success |
| `BTBBakeVehicleFinish` | 通过，材质已保存到 `/Game/BTB/Vehicles/Materials/M_HullFinish` |
| `BTBBakeExploration` 材质刷新 | 通过；五个 Outpost 材质含实例化 usage flag，后续 DX12 日志中相关回退警告为 0 |
| P3 探索 DX12 | 通过；49 列流送、编辑 1→0→返回，载具截图显示分色部件 |
| P3 模式 DX12 | 通过；探索→Meridian→探索切换 PASS，Meridian 截图已保存 |
| P2 试玩 DX12 | 通过；胜利/重开/失败/重开 PASS |

## 边界

本轮使用 UE 内置 Cube 和程序材质作为基础美术。未声称已完成 Unity 外部 FBX 的授权、导入、LOD、碰撞和 cook/PSO 性能验收；`AssetManifest.csv` 中的正式网格清权和导入仍是后续工作。
