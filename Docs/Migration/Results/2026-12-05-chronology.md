# 主线迁移检查（2026-12-05）

Unity 行为以 `a07efb538dd96963cad2bf084ca840326cdeeade` 为准。UE 验证在 `D:/git_projects/UE/BuiltToBreak` 的 `feat/runtime-flight` 工作区进行，使用 UE 5.9 / CL 60738873。

| 源提交 | 接入与验证 |
|---|---|
| `009498f5` | 探索玩家、巡逻守卫与攻城舰接入炮塔横转、俯仰及炮口挂点。三类炮塔的本地骨骼素材烘焙成功。NullRHI 的 `BTB.Sim.VehicleTurretRig` 验证跟踪、限位和销毁清理。实际炮塔素材的运动、瞄准和发射画面待确认。 |
| `15524bfb`、`2af70600` | 工坊只读选档预览后按「OPEN SELECTED」才启动逐件显现和镜头环绕。正式菜单进入工坊的 `BTB.Editor.WorkshopLoadOrbit` 用 95 部件的 Finch 副本验证预览、显现、累计数量、质量和功率，镜头移动和完毕后交还。实际键鼠取消、镜头手感和画面对照待确认。 |
| `949a1a87` | 正式探索 HUD 分别显示整舰与驾驶舱的当前值、上限及进度条。正式 `L_Exploration` 在 DX12 1280×720 运行，截图中 Finch 显示 `HULL 27600 / 27600` 与 `COCKPIT 500 / 500`，天气和货物信息各占一行。仍需在受损和重生时进行画面确认。 |
| `d78038cb` | 工坊接入 All、Structure、Flight、Power、Combat、Salvage 筛选。正常放置预览在指向的部件显示可用连接器，与吸附共用候选，进入遮挡 UI 时清除。连接圈的实际画面待确认。 |

沿用既有实现及证据的项目包括构型重命名、驾驶舱爆炸和断连、维修机器人对移动母舰的跟踪、构型完整摘要以及货舱回收和采集。已弃用的无线供电网络跳过。

本机验证可用以下命令复现。探索命令使用脚本内的天气夹具定位新 HUD 与天气同屏画面。

```powershell
$engine = 'D:/Epic Installs/UE_5.9/Engine'
$project = (Resolve-Path BuiltToBreak.uproject).Path
& "$engine/Build/BatchFiles/Build.bat" BuiltToBreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload
& "$engine/Binaries/Win64/UnrealEditor-Cmd.exe" $project '-ExecCmds=Automation RunTests BTB.Editor.WorkshopLoadOrbit+BTB.Sim.VehicleTurretRig' '-TestExit=Automation Test Queue Empty' -unattended -nullrhi -nosound
./Tools/Migration/run-p3-weather.ps1 -Engine $engine -Render
```

日志在 `Saved/Logs/ChronologyMigration.log`。探索报告和同名截图在 `Saved/BTBWeather/weather-smoke-2427ec8e-0fca-4b91-9fa5-bceafe621eb1.{json,png}`。

```mermaid
flowchart LR
    A["ABTBBuildPlayerController::HandleIntent"] --> B["ABTBBuildStage::BeginDesignReveal"]
    B --> C["TickDesignReveal / AppendBlockVisuals"]
    C --> D["UBTBBuildWidget::RefreshStats"]
    E["FBuildWorkshop::PreviewAt"] --> F["ABTBBuildStage::SetGhost"]
    G["ABTBVehicle::AimTurretAt"] --> H["VehicleTurretRig"]
    I["ABTBSiegeHUD::DrawHUD"] --> J["DrawDurabilityRow"]
```
