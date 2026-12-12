# 功能美术目录工具

从工程根目录运行，`$editor` 指向 UE 5.9 的 `UnrealEditor-Cmd.exe`，`$project` 指向本工程 `.uproject`。

```powershell
# 实际迁移包、修复引用，保存烟迹资产，并只升级旧默认特效参数。
& $editor $project -run=BTBOrganizeArt -unattended -NullRHI
# 仅重载检查，不写资产；输出 Saved/ArtVerification.json。
& $editor $project -run=pythonscript "-script=$PWD/Tools/Art/verify-art.py" -unattended -NullRHI
# 安装本地商业素材后，恢复缺失的部件模型和图标，保留已有输出。
& $editor $project -run=BTBBakePartArt -AllowCommandletRendering -unattended -d3d12 -RenderOffscreen
& $editor $project -run=BTBBakePartArt -VerifyOnly -unattended -NullRHI
```

迁移清单在 `Saved/ArtAssetMoves.csv`。发生目标包同名冲突时停止，不覆盖目标资产。已有烟迹网格和材质保留；材质图、颜色参数、部件资产及 `DA_GameVFX` 可继续在 Editor 编辑。商业派生模型与图标遵循项目本地保留策略，`.gitignore` 已覆盖新目录。

目录、运行时函数图及验证记录见 [美术组织说明](../../Docs/Art-Gameplay-Organization.md)。
