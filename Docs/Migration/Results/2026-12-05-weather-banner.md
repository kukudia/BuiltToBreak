# 探索天气横幅验收（T01-5）

在 `D:/git_projects/UE/BuiltToBreak`、基于 `6d48fc5` 的本次改动上验证。引擎 UE 5.9.0 / CL 60738873。

Unity 固定基线 `a07efb538dd96963cad2bf084ca840326cdeeade` 中，`Exploration.unity` 和 `SiegeGameplay.unity` 都引用 `Assets/Art/Weather/Weather Events.prefab`，其中绑定了横幅。`WeatherEventDirector.Present` 以 `IN 15s…01s` 和 `ACTIVE` 表示预警及进行中，`Finish` 隐藏横幅。UE 探索复用这三个状态，同时单独保留挖掘等操作反馈。

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-weather.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

| 检查 | 实际结果 |
|---|---|
| Editor 构建、NullRHI 自动化 | 59/59 通过，含 `BTB.Weather.Director` 和从正式菜单进入探索、切攻城及返回的 `BTB.Editor.WorldEntry`。日志：`Saved/Logs/CI-11bbafc3-e9d2-47db-b519-cc47fd78b77f.log`。 |
| 正式 `L_Exploration`，DX12 1280×720 | 用已有夹具分别强制流星与龙卷（1 s 预警、2 s 事件），两者的 `IN 01s`、`ACTIVE`、结束为空均通过运行时断言。流星生成 8 颗，峰值 4 颗；龙卷生成并清除。日志：`Saved/Logs/P3Weather-913dd9ff-b569-4e0b-a424-94b315b8c415.log`。 |
| Canvas HUD 实际画面 | 截图确认 `TORNADO / ACTIVE` 在探索面板中独占一行，未与操作说明重叠。报告和同名截图：`Saved/BTBWeather/weather-smoke-2ee6946b-713b-4c23-9724-10559408dd96.{json,png}`。 |

本轮未从菜单人工等待随机天气或在横幅出现时手动切模式；退出探索的清理由 `ReleaseExplorationWorld` 清除缓存。未重跑 Unity Play Mode、打包或比较两端画面。攻城天气接入和天气 Actor 的完整结束清理由 T01-1、T01-4 跟进。
