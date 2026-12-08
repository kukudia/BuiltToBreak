# 2026-12-08 部件目录迁移验证

在用户项目 checkout 使用 UE 5.9.0 CL 60738873，基线 `3b870e2`。运行时旧 JSON 已从 Config 移除。

| 验证 | 结果 |
| --- | --- |
| Editor 转换与独立进程重读 | 保存 1 张表、37 个部件资产。按原顺序核对 37 个 ID、Prefab 路径、角色、通用数值、所有连接点、爆炸、供电、推力与悬浮控制，全部一致。 |
| 项目 Editor 自动化 | 首轮 98/99 通过，含目录拒绝非法输入与重复 ID、构型读写、拓扑、工坊正式入口、探索、载具与炮塔。攻城整备首轮报价预期 5、实际 6；隔离复跑通过。最终版本复跑载具和炮塔专项 2/2 通过。 |
| Windows Cook | 683 个包，0 错误、0 警告；Cook 后的 DevelopmentAssetRegistry 包含 DT_PartStats 和 37 个部件资产。 |
| 尚未执行 | 人工 Details 调参和画面对比、打包程序启动。 |

复现目录转换与对照见 [编辑说明](../../PartCatalogAuthoring.md)。Editor 构建及自动化入口：

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$project = (Resolve-Path BuiltToBreak.uproject).Path
& $editor $project -run=Cook -TargetPlatform=Windows -Map=/Game/BTB/Maps/L_BuildWorkshop -CookDir=/Game/BTB/Parts -unattended -nullrhi
```

原始日志：`Saved/Logs/PartCatalogImport.log`、`PartCatalogVerify.log`、`CI-b07e2255-d825-49ad-8e4c-3108ba7d4b00.log`、`PartCatalogRetest.log`、`PartCatalogVehicle.log`、`PartCatalogCook.log`。
