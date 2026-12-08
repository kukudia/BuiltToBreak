# 2026-12-06 夜班交接

窗口：2026-12-06 20:19 起，计划 23:00 截止，按 22:30 收尾窗口停止接新需求。范围：`D:\git_projects\UE\BuiltToBreak`，分支 `feat/runtime-flight`，仅本地 commit，未 push。UE 5.9 CL 60738873，Win64 Development Editor。

## 已完成

| 条目 | 状态 | commit | 证据 |
|---|---|---|---|
| `416d7853` 结构材质 | 闭环（断裂粒子与画面对照除外） | `f7d38b1` | 构建；`BTB.Editor.StructuralMaterials` DX12 PIE 1/1 |
| `5b1e61ef` 攻城浮岛出生环与越界回收 | 主体闭环（守方舰 `Scrap` 除外） | `8d58fe1` | 构建；`BTB.Siege.IslandSpawn` 1/1；`BTB.Editor.SiegeIslandBoundary` 1/1；`BTB.Siege.DefenderTurretSearch` 复跑 1/1 |
| `3dce3209` 快捷栏材质与详情行 | 部分完成（缺右键清空与拖动换位） | `8d2ddfe`、`47c5dec` | 构建；`BTB.Editor.HotbarMaterials` 1/1；`BTB.Editor.StructuralMaterials` 含详情行断言 1/1 |
| `34725ef3` 战间残骸回收 | 闭环（灰盒表现，未做粒子与画面对照） | `1744932`、`4b3fce1`、`f3903c9`、`64255a1`、`c087107` | 构建；`BTB.Salvage.InterwaveSweep` 与 `BTB.Editor.SiegeInterwaveSweep` 各 1/1（正式 Meridian 入口）；扫描带／周界／HUD 已接 |
| 交接文档 | — | `369311f` | 本文件的前一版 |

`369311f` 之后又补了统计面板详情行、扫描带横轴修正与战间回收入口，交接内容以本文件为准。

## 本轮发现并修复

- 首版烘焙的结构表面缺少 `InstancedStaticMeshes` 用途标记，正式运行会静默回退默认材质；命令行现就地补标记并重存，用例断言该标记。
- 攻城攻方原本固定落在核心周围 130 m，浮岛最小宽度 192 m 时会有出生点悬空；已改为按源的岛内环。
- 战间扫描最初沿竖直 Z 轴推进，源是横向轴；已改为 UE 的 Y 轴并补测试。
- 战间回收的碎片展示期按捕获时间计算，避免与碎片自身寿命混淆。

## 实际验证与未验

- 全部通过项均为本机实际执行：构建日志、`Saved/Logs/Chronology-*.log` 的 `Test Completed. Result={Success}` 与进程退出码 0。收尾前用同一进程跑完本轮六条用例的合并回归，6/6 通过：`BTB.Salvage.InterwaveSweep`、`BTB.Editor.StructuralMaterials`、`BTB.Editor.HotbarMaterials`、`BTB.Siege.IslandSpawn`、`BTB.Editor.SiegeIslandBoundary`、`BTB.Editor.SiegeInterwaveSweep`（`Chronology-NightFinal2.log`）。
- 未做：四类玩法的实际画面／键鼠对照；玻璃过绘制成本；守方舰越界 `Scrap`；热栏右键清空与拖动换位；战间回收粒子与扫描画面核对；长时战斗与打包版。
- 只测本轮新增用例与本轮改动的相邻用例，未重跑无关玩法自动化。

## 工作区遗留

- `Content/BTB/Maps/L_FinchPreview.umap` 仍是未提交修改（LFS 指针 size 74407→77270，最后写入 14:49，早于本轮）。不是本轮产物，未暂存；需要确认是上一轮有意改动还是编辑器误存。
- 无阻塞、无权限或额度问题；未创建或修改计划任务；未 push。

## 恢复方式

- 读 [当前检查点](https://github.com/kukudia/BuiltToBreak/blob/b1086b8581e2d1bda193527cb41615eceb72f63b/Docs/Migration/Next-Feature.md) 与 [功能排期](../Feature-Chronology.md)：下一项是 `34725ef3` 的表现层（扫描带、周界、HUD 文案、回收粒子），入口链路已由 `BTB.Editor.SiegeInterwaveSweep` 覆盖。
- 构建与用例命令见各结果文档末尾；`BTB.Editor.*` 用例需 `-dx12` 与 PIE 地图。
- 已知入口：主菜单 → 工坊／攻城；夹具 `Docs/Migration/Fixtures/Finch.design.json`、`SalvageFinch.design.json`。
