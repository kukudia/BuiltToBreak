# P3 回收与 Bot 验收（2026-12-03）

本页保存 R01/R02 玩法级迁移的自动化结果、运行时冒烟数据与复现命令。机器为 RTX 3070 621.01、32 GB、1280×720 DX12；引擎 UE 5.9.0 / CL 60738873。Unity 对照基准为提交 `a07efb538dd96963cad2bf084ca840326cdeeade`。

## 命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-salvage.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-siege.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

## 自动化

| 项 | 值 |
|---|---|
| `BTB.*` 测试 | **52/52 Success**，0 Fail，0 Error |
| 新增测试 | 10：`BTB.Salvage.Cargo`、`BTB.Salvage.Wreck`、`BTB.Salvage.Persistence`、`BTB.Salvage.Design`、`BTB.Bots.Navigation`、`BTB.Bots.CollectionMission`、`BTB.World.VoxelData`、`BTB.World.VoxelEdits`、`BTB.World.Streaming`、`BTB.World.StreamingGuard` |
| 测试清单 | [tests.csv](tests.csv) |
| 既有回归 | 攻城冒烟保持 `passed=true`、2 舰部署、2 敌击毁、一次结算至 2,640 |

`BTB.Salvage.Persistence` 覆盖的返航文件故障来自 Unity 的 2026-10-15 夜间验证（Unity `Docs/Validation/2026-10-15-night-cargo-return-files.md`）：缺失文件、损坏 JSON、被独占锁定的文件、备份路径被目录占用均返回可操作原因，目标文件保持原样且不遗留 `.cargo.tmp`。同一设计连续两次返航写入 3 个特殊部件后仍为 3 个，不重复计数。

## 回收冒烟

```powershell
./Tools/Migration/run-p3-salvage.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
```

脚本以 `-game -nullrhi -BTBSalvageSmoke` 启动 `L_MeridianSiege`，把防守设计换成 [SalvageFinch](../../Fixtures/SalvageFinch.design.json)，第一波击毁后传送敌舰到基地附近，再由真实残骸转换生成金币包并放置两个 authored 特殊部件。采集机实际起飞、拾取、返航、停靠并入库；返航等待采集机空闲后写盘，二次写盘校验不翻倍。原始报告见 [salvage-smoke.json](salvage-smoke.json)。

| 项 | 实测 |
|---|---|
| 回收模块 | 5 个货仓（2×特殊、2×科技、1×金币），1 台采集机 |
| 敌舰击毁 | 2/2，残骸生成 59 个掉落包 |
| 采集机交付 | 2 次，特殊部件 2/2 入库 |
| 金币吸附 | 84 枚入金币仓 |
| 返航写盘 | `returnCargoSaved=true`，保存 2 个特殊部件 |
| 二次写盘 | 仍为 2 个特殊部件，不重复计数 |
| 冒烟耗时 | 12.55 s（world time） |

时间线：0.24 s 初始化并部署 2 舰 → 1.25/2.25 s 生成敌舰 → 3.0 s 双方出库 → 3.0 s 残骸生成 → 3.0 s 清波进入返航 → 采集机往返 → 12.5 s 返航结算并写盘。

## 设计扩展

- `Config/DesignParts.json` 新增 `CargoHold`（2×2×2、8 格、400 耐久、10/20 功率负载）、`CoinHold`（1×1×1、100 容量、10/20 负载）、`CollectionBotContainer`（1×1×1、20/20 负载）。三者由 `export-design-parts.mjs` 从同一 pinned Unity prefab 导出，不是手填数值。
- [SalvageFinch.design.json](../../Fixtures/SalvageFinch.design.json) 由 Finch 构型替换同尺寸方块得到：2 个 `2x2x2` → `CargoHold`、1 个 `1x1x1` → `CoinHold`、1 个 `Rack` → `CollectionBotContainer`。部件数仍为 95，质量/耐久/碰撞不变，因此部署价格与飞行参数不变。
- 设计 JSON 的每个 `cargo` 数组现在是有类型的兼容字段：数字 kind（Unity JsonUtility 输出）与名称均可读取；无法识别的旧数组按不透明字段原样保留，避免把 Unity 旧存档升级时丢掉数据。

## 限制

1. 只在 UE 内验证；还未与 Unity 运行时逐项对照采集机速度、停靠误差与货仓分配。
2. 采集机是灰盒立方体，没有尾迹/光束/音效；维修 Bot 与自由飞行的移动母舰未接。
3. 建筑/据点残骸、据点货仓、死亡后货舱清空的世界层路径尚未移植；`BTB.Salvage.Persistence` 已在核心层覆盖死亡清空语义。
4. W01/W02 的规则核心（体素世界、编辑指纹、列流送、玩家边防护卫）已实现并自动化，但可玩探索场景与区域 Actor 尚未接线，见 P3-Status。
