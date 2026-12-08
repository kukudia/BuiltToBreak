# 内部试玩版验收（2026-12-08）

范围：固定 Unity 基线的工坊、探索回收与 Meridian 守波主链。跨引擎画面、全波次平衡和 Shipping 性能继续按 P4/P5 验收。

## 自动化门禁

`./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'` 先构建当前 checkout，再用离屏 DX12 跑全量 `BTB`。每次运行创建独立的 UE 用户目录，隔离工坊构型库和 Editor 设置。日志仍写入 `Saved/Logs/CI-*.log`。

- 带本机数据的 DX12 基线（`bf79422`）：`SiegeSceneHangar` 通过。 `WorldEntry` 读取本机 14 艘自定义敌舰和既有建筑；实配与三艘后备舰夹具不同，建筑场址未命中，连带少收 23 枚币。见 `Saved/Logs/Wrapup-Baseline-DX12.log`。
- 离屏 DX12 保留货舱仪表、机库投影按钮、Ship Actions 点击区和战间扫描截图断言。NullRHI 不创建对应渲染资源，无法验证这些断言。
- 最终 Editor 构建、离屏 DX12 全量 **98/98** 及矩阵检查通过。其中 `WorldEntry` 验证两波结算、返航写盘及清波后输入交回；`ExplorationThrusters` 验证切换方向后喷口实际对准并恢复出力。逐项结果见 [tests.csv](2026-12-08-internal-playtest/tests.csv)，本地原始日志为 `Saved/Logs/CI-f5eb8d73-00b2-48b7-ab08-b38af61591af.log`。GitHub 的匹配 runner 当时离线，远程必需检查仍未通过。

## Win64 Development 包

使用 12 月 7 日 22:53 归档的 `Builds/Windows/BuiltToBreak.exe`，游戏二进制 SHA-256 为 `1B982F8717DCAF9A935E21137C37EB2C4B96174D58B3260F377CEB4F2F5E8825`。单独启动并核对了主菜单截图：默认 Finch，工坊、探索及 Meridian 按钮均可见。截图位于包内 `BuiltToBreak/LocalArtifacts/P2/Screenshots/P2-Menu.png`。下面三轮均使用独立用户目录、离屏 DX12、对应正式地图及现有 smoke 编排。退出码均为 0，日志和 JSON 均报告 PASS。

| 地图 / 参数 | 观察结果 | 原始报告 |
| --- | --- | --- |
| `L_BuildWorkshop -BTBBuildSmoke` | 四类构型、撤销重做与保存后重读 | [Workshop.json](2026-12-08-internal-playtest/Workshop.json) |
| `L_Exploration -BTBModeSmoke` | 探索 → 攻城 → 探索；返回后攻城场景和 Stage 都已释放 | [Mode.json](2026-12-08-internal-playtest/Mode.json) |
| `L_MeridianSiege -BTBSiegeSmoke` | 两舰部署并返库、第一波结算、第二波失败处理 | [Siege.json](2026-12-08-internal-playtest/Siege.json) |

## 实鼠标和存档验收

从仓库根目录执行，下列命令使用独立的试玩存档：

```powershell
$profilePath = Join-Path $PWD ('Saved/Automation/ManualPlaytest-' + [guid]::NewGuid())
$workshopPath = Join-Path $profilePath 'Saved/BTB/Workshop'
$fixtures = 'Builds/Windows/BuiltToBreak/Docs/Migration/Fixtures'
New-Item -ItemType Directory -Force "$workshopPath/Designs","$workshopPath/BuildingDesigns" | Out-Null
Copy-Item -LiteralPath "$fixtures/SalvageFinch.design.json" -Destination "$workshopPath/Designs/Playtest Finch.design.json"
Copy-Item -LiteralPath "$fixtures/ExplorationBuildings/Abandoned Storehouse.json" -Destination "$workshopPath/BuildingDesigns/Playtest Storehouse.design.json"
& ./Builds/Windows/BuiltToBreak.exe "-UserDir=$profilePath" -windowed -ResX=1280 -ResY=720
```

1. 从主菜单点 **BUILD WORKSHOP**，在构型库打开 `Playtest Finch`。旋转一件部件，按住右键转动镜头，松开后单击另一部件。回到菜单再打开，确认旋转和连接保留。
2. 在主菜单选择 `Playtest Finch`，点 **ENTER EXPLORATION**。靠近实际残骸或掉落确认货舱增加，按 **P** 返回工坊。重进返航写回的探索构型，确认货物回读且未重复领取。
3. 主菜单选择 **Meridian Airworks [Example]** 进入 **ENTER SIEGE**。单击 **Deploy** 并选适配构型，确认部署仅扣一次款。开波后单击友舰接管；清波时保持右键按下，确认自动交还控制、光标恢复且维修可单击。让舰船回库完成结算，核对余额和货舱，再返回主菜单。

失败时记录步骤、测试构型、画面症状和该独立目录下的 `Saved/Logs/BuiltToBreak.log`。脚本驱动的 PIE 与打包 smoke 结果单独记录。
