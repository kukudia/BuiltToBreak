# P3 探索世界验收（2026-12-03）

本页保存 W01/W02 玩法级迁移的自动化结果、运行时冒烟数据与复现命令。机器为 RTX 3070 621.01、32 GB、1280×720 DX12；引擎 UE 5.9.0 / CL 60738873。

## 命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-world.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-world.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

## 自动化

| 项 | 值 |
|---|---|
| `BTB.*` 测试 | **53/53 Success**，0 Fail，0 Error |
| 世界核心测试 | `BTB.World.VoxelData`、`BTB.World.VoxelEdits`、`BTB.World.Streaming`、`BTB.World.StreamingGuard` |
| 测试清单 | [tests.csv](tests.csv) |
| 既有回归 | 攻城、回收、20 舰等既有测试保持通过 |

本轮把世界核心从 Unity 轴序（X/Z 水平、Y 高度）改为 UE 轴序（X/Y 水平、Z 高度），体素索引、噪声、列坐标、边防护卫和全部世界测试同步更新。

## 探索冒烟

`-BTBWorldSmoke` 在 `L_FinchPreview` 中以 `ABTBWorldGameMode` 启动：

```powershell
./Tools/Migration/run-p3-world.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

| 项 | 实测 |
|---|---|
| 初始装载 | 49 列（半径 3，7×7），49 个列 Actor |
| 跨列 | 东移 8 列，生成列 49→91，旧中心列卸载，新中心列装载 |
| 地形编辑 | 挖掉一格，`editBefore=1` → `editAfter=0`，本列与四邻列重建 |
| 卸载 | 西移 8 列，编辑列 Actor 卸载；编辑列 generation serial 保持 50 |
| 重载 | 返回编辑点，49 列重新装载，编辑格仍为 0；回程继续流送可生成合法的远列（92→94），但编辑列 serial 未变 |
| 碰撞 | 车辆在跨列等待期间保持在未加载区域之外，未穿透地形；向下 trace 命中列 Actor |
| 耗时 | 1.45 s（world time） |

原始报告见 [world-smoke.json](world-smoke.json)。渲染截图保存在 `Saved/BTBWorld/world-smoke-*.png`（gitignored），画面包含天空大气、动态太阳光、49 列绿色体素地形与编辑坑位。

## 实现要点

- `ABTBWorldStage`：体素会话、列 Actor、`ProceduralMeshComponent` 地表/侧面网格、复杂碰撞、编辑与列重建。
- `ABTBWorldGameMode`：玩家 Finch、动态天空/太阳/SkyLight、每帧边防护卫与 `-BTBWorldSmoke`。
- `ABTBWorldPlayerController`：统一输入帧、Z 挖 / X 填的地形编辑。
- 运行时插件 `ProceduralMeshComponent` 在 `BuiltToBreak.uproject` 启用，`BuiltToBreak.Build.cs` 增加模块依赖。

## 限制

1. 地形是高度场网格，不支持洞穴、悬垂或逐体素破坏；编辑一次只改表层一格。
2. 未装载建筑、敌人、据点或正式地形材质；当前只有灰盒地面、天空与玩家 Finch。
3. 编辑只保留在本次会话；磁盘保存、退出/死亡重置与 Unity 运行时逐项对照未做。
4. 侧面部分角度仍偏黑（灰盒光照与双绕序侧面的组合），正式材质阶段处理。
