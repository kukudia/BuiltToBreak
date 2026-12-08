# 探索天气清理验收（T01-4）

Unity 基线 `a07efb538dd96963cad2bf084ca840326cdeeade` 的 `WeatherEventDirector.Finish` 会停用并销毁存活的流星和龙卷，`WorldSessionManager` 退出时调用 `Clear`。UE 的 `ProcessWeatherFrame` 与 `ReleaseExplorationWorld` 现在共用 `ReleaseWeatherActors`。攻城天气由 T01-1 跟进。

在 UE 5.9.0 / CL 60738873 执行：

```powershell
$enginePath = 'D:/Epic Installs/UE_5.9/Engine'
./Tools/CI/verify.ps1 -Engine $enginePath
./Tools/Migration/run-p3-weather.ps1 -Engine $enginePath
./Tools/Migration/run-p3-mode.ps1 -Engine $enginePath
```

正式 `L_Exploration` 天气夹具把流星放在高空，寿命设为 10 s。修复前，2 s 的流星雨结束当帧仍有 8 颗流星，回归断言失败。修复后同一断言通过，8 颗流星当帧销毁，随后龙卷生成并在自然结束时销毁。模式夹具通过正式 `EnterSiege` 核对龙卷与调度同步清除，随后返回探索。

| Checkout | Editor 自动化 | 天气与模式运行 |
|---|---|---|
| `D:/git_projects/UE/BuiltToBreak`，基线 `9859aea` | 59/59 通过，含正式菜单探索 PIE。日志 `CI-33522760-5c60-43cc-b56b-7965381a5d9c.log` | DX12 天气和 NullRHI 切模式通过。日志 `P3Weather-6740f62f-ad91-4c06-979a-ad0883653d40.log`、`P3Mode-101ee99f-5a79-4167-8a53-d669b07d18e0.log` |
| `D:/git_projects/UE/BuiltToBreak-weather-cleanup`，推送分支基线 `aba979a` | 58/58 通过，含正式菜单探索 PIE。日志 `CI-ad174f41-a4eb-43fb-879d-86f35e259c16.log` | NullRHI 天气和切模式通过。日志 `P3Weather-15fe7749-e272-4174-bcb8-4605b9d3acc2.log`、`P3Mode-e644e1c4-ef48-4b7c-84b3-661babf7d56d.log` |

日志位于各 checkout 的 `Saved/Logs`。修复前复现日志为主 checkout 的 `P3Weather-e4c2842c-f979-4beb-b69c-79c30153d8b5.log`。本轮未运行 Unity Play Mode 或打包。
