# 攻城浮岛

排期 `5b1e61ef`；行为依据固定基线 `a07efb53` 的 `SiegeIsland`、`SiegeIslandSettings`、`FloatingIslandTerrain`，以及 `SiegeWaveDirector` 与 `SiegeGameplayStage` 的越界处理。正式入口为主菜单 → 攻城 → Meridian Airworks。

## 已有实现与本轮补齐

UE 前一轮已迁入有限浮岛主体：`ABTBSiegeIsland` 按基地占地、边距和 192 m 最小宽度取尺寸，用 `FWorldSession` 与地形噪声生成有空气边界、平整台面和收尖岩底的体素岛，逐列生成网格并支持受损列的修复；部署时按基地占地生成，替代场景中的固定地面。默认值与源资产一致：种子 `160611`、最小宽度 192 m、边距 32 m、格 2 m、深度 40 m，尺寸上限 128 格、下限 16 格，深度受限在 `[2, 26]`。

本轮补齐源行为中缺失的两条：

- **出生环**：核心 `FIslandBounds::SpawnPositionCm` 按源算法 `(半宽 - 12 m) / |方向分量|` 与请求半径取最小值，再保证至少 12 m 离岸和 14 m 高度。攻方出生改用该点，不再固定落在核心周围 130 m，岛屿较小时不会直接生成在虚空里。
- **越界回收**：`FIslandBounds::BeyondRecovery` 按源的「低于表面 80 m 或横向超出岛半宽 + 200 m」判定。攻方快照每次写入 `bBeyondRecovery`，共用波次调度据此按撤离结算——不计击杀、不发战斗播报、释放波次名额，世界层销毁该舰。基地核心越界时直接判负并结束战斗，返回路径与源一致。
- **守方越界**：`UpdateHangarRoutes` 每 tick 对未停泊的守军舰取驾驶舱位置复查同一判定，越界即记里程碑、销毁载具并从机库编成移除，与 Unity `SiegeIsland` 的 `fleet.Scrap(i)` 对齐。停泊中的舰位于库内，不参与该检查，避免战间修缮误删。

## 验证

UE 5.9 CL 60738873 在用户 checkout 的 Win64 Development Editor 构建通过。

- 规则自动化 `BTB.Siege.IslandSpawn`：1/1 通过。核对 130 m 请求被夹到 84 m、对角方向各自夹取、可行半径保留、零半径仍有 12 m 离岸、恰好 80 m 仍可回收、80.01 m 与横向 +20,001 cm 判越界、未生成的岛不误判。
- 集成自动化 `BTB.Editor.SiegeIslandBoundary`：1/1 通过。从正式菜单进入 Meridian 攻城，确认浮岛已生成、环上出生点落在岛内且高于台面、基地核心在界内、岛下 80.5 m 判界外；部署 Finch 并开始正式波次后，把实际攻方移到岛下，验证共用调度将其回收：攻方数量归零、金币不变、无战斗播报、仍处 Battle 阶段、基地核心仍在界内。随后把仍然存活的守军舰移到同一岛下位置，验证 `heavy-bay--1 fell beyond the island; scrapped`、部署数归零且仍处 Battle 阶段（`Saved/Logs/SiegeDefenderScrap.log`）。
- 既有 `BTB.Siege.DefenderTurretSearch` 复跑通过，确认出生与浮岛初始化改动未影响守军索敌。

结果来自 `Saved/Logs/Chronology-SiegeIsland.log`、`Saved/Logs/Chronology-SiegeIslandBoundary.log` 与 `Saved/Logs/Chronology-SiegeTurretSearch.log` 的自动化完成记录及进程退出码 0。

```powershell
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$up = (Resolve-Path BuiltToBreak.uproject).Path
& $editor $up -dx12 -unattended '-ExecCmds=Automation RunTests BTB.Siege.IslandSpawn+BTB.Editor.SiegeIslandBoundary' '-TestExit=Automation Test Queue Empty' '-log=Chronology-SiegeIslandBoundary.log'
```

## 未验与差异

- 未做实际画面与手感对照：浮岛在正式关卡的外观、体素细节、台面与基地贴合程度未截图核对；Unity 基线自带截图验证，本轮只做几何与规则断言。
- 守方越界只在隔离夹具里验证了移除与阶段保持；真实战斗中玩家驾驶自己的舰越界、飞船被移除后的镜头与 HUD 回退，以及 Unity 画面对照未做。
- 未移植 Unity 场景里针对浮岛的 `SiegeIslandAuthoring` 编辑工具与烘焙资产；UE 用运行时生成，已由 `ABTBSiegeIsland` 承担，编辑入口不适用。
- 未复测掉落体积、远处低模、长时间战斗表现和 `Application.runInBackground` 的等价性；UE 的 PIE 与打包默认后台运行，无需切开关。
