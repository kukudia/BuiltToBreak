# 2026-12-06 夜班交接

窗口：2026-12-06 20:19–21:40 +08:00（截止 23:00，提前收尾）。范围：`D:\git_projects\UE\BuiltToBreak`，分支 `feat/runtime-flight`，仅本地 commit，未 push。UE 5.9 CL 60738873，Win64 Development Editor。

## 已完成

| 条目 | 状态 | commit | 证据 |
|---|---|---|---|
| `416d7853` 结构材质 | 闭环（断裂粒子与画面对照除外） | `f7d38b1` | 构建；`BTB.Editor.StructuralMaterials` DX12 PIE 1/1 |
| `5b1e61ef` 攻城浮岛出生环与越界回收 | 主体闭环（守方舰 `Scrap` 除外） | `8d58fe1` | 构建；`BTB.Siege.IslandSpawn` 1/1；`BTB.Editor.SiegeIslandBoundary` 1/1（正式 Meridian 入口）；`BTB.Siege.DefenderTurretSearch` 复跑 1/1 |
| `3dce3209` 快捷栏材质 | 部分完成 | `8d2ddfe` | 构建；`BTB.Editor.HotbarMaterials` DX12 PIE 1/1 |
| `34725ef3` 战间残骸回收 | 规则核心落地，入口未接 | `1744932` | 构建；`BTB.Salvage.InterwaveSweep` 1/1 |

本轮开头工作区已有他人未提交的结构材质改动（源文件与三个新文件），在其上补齐并提交；没有改写他人已提交内容。

## 本轮发现并修复

- 首版烘焙的结构表面缺少 `InstancedStaticMeshes` 用途标记，正式运行会静默回退默认材质。`BTBBakeStructuralMaterials` 现就地补标记并重存，用例断言该标记。
- 攻城攻方原本固定落在核心周围 130 m，浮岛最小宽度 192 m 时会有出生点悬空；已改为按源的岛内环。

## 实际验证与未验

- 全部通过项均为本机实际执行：构建日志、`Saved/Logs/Chronology-*.log` 的 `Test Completed. Result={Success}` 与进程退出码 0。
- 未做：四类玩法的实际画面／键鼠对照；玻璃过绘制成本；守方舰越界 `Scrap`；热栏右键清空与指针拖动换位；战间扫描的入口枚举、HUD 与扫描带表现。各自在对应结果文档的「未验与差异」里写明。
- 只测本轮新增用例，未重跑无关玩法自动化。

## 工作区遗留

- `Content/BTB/Maps/L_FinchPreview.umap` 仍是未提交修改（LFS 指针 size 74407→77270，最后写入 14:49，早于本轮）。不是本轮产物，未暂存；需要确认是上一轮有意改动还是编辑器误存。
- 无阻塞、无权限或额度问题；未创建或修改计划任务；未 push。

## 恢复方式

- 读 [当前检查点](../Next-Feature.md) 与 [功能排期](../Feature-Chronology.md)：下一项是 `34725ef3` 的入口与表现接线，步骤已列为 1–3 条。
- 构建与用例命令见各结果文档末尾；`BTB.Editor.*` 用例需 `-dx12` 与 PIE 地图。
- 已知入口：主菜单 → 工坊／攻城；夹具 `Docs/Migration/Fixtures/Finch.design.json`、`SalvageFinch.design.json`。
