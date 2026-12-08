# Meridian 波内天气（T01-1）

Unity 基线 `a07efb5` 的正式 `SiegeGameplay.unity` 引用 Weather Events Prefab，事件概率 0.4、流星雨 40 s、龙卷 60 s。UE 开波在基地核心附近调度，预警默认 15 s；预警和 ACTIVE 都阻止提前返航。两种玩法共用天气 Actor、横幅及清理。龙卷按 5 m/s 移动，向查询范围内的模拟刚体施加风力。

在 `D:/git_projects/UE/BuiltToBreak`、UE 5.9 CL 60738873 验证：

| 命令 | 结果 |
|---|---|
| `./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'` | Editor 构建及 NullRHI 60/60 通过。正式菜单的 `BTB.Editor.WorldEntry` 第一波固定龙卷，确认立即显示预警，清空配额和敌舰后仍为 Battle 并显示 ACTIVE；事件结束销毁龙卷并返航；第二波正常返航。日志 `Saved/Logs/CI-963cef14-4491-4bff-83a1-ebd0c694b541.log`。 |
| `./Tools/Migration/run-p3-weather.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render` | 探索 DX12 夹具通过，两类事件正常出现并清除，峰值 8 颗流星。日志 `Saved/Logs/P3Weather-f4489584-49d9-4415-8818-2c1132ab5a77.log`。 |

攻城试验通过按钮回调、固定天气与注入武器命中验证流程，未重新打包，也未进行实机鼠标、攻城画面与两引擎风力轨迹对照。
