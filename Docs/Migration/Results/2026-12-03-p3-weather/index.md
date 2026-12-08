# P3 天气验收（2026-12-03）

本页保存 T01 天气场景的自动化结果、运行时冒烟数据与复现命令。机器为 RTX 3070 621.01、32 GB、1280×720 DX12；引擎 UE 5.9.0 / CL 60738873。

## 命令

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-weather.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-p3-weather.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -Render
```

## 自动化

| 项 | 值 |
|---|---|
| `BTB.*` 测试 | **53/53 Success**，0 Fail，0 Error |
| 天气测试 | `BTB.Weather.Director` 新增强制事件分支：None 拒绝、预警/时长保留、重叠拒绝、龙卷生成、按时结束 |
| 测试清单 | [tests.csv](tests.csv) |

## 天气冒烟

`-BTBWeatherSmoke` 在 `L_FinchPreview` 的探索世界中运行，先强制流星，再强制龙卷：

| 项 | 实测 |
|---|---|
| 流星 | 生成 8 颗，同屏峰值 4 颗；命中/寿命清理后归零 |
| 龙卷 | 生成 1 个，持续 2 s，事件结束销毁 |
| 预警 | 观察到 1 s 倒计时，屏幕显示 `Tornado in 1 s` |
| 事件结束 | `weatherActive=false`，无残留龙卷 |
| 耗时 | 6.30 s（world time） |

原始报告见 [weather-smoke.json](weather-smoke.json)。渲染截图保存在 `Saved/BTBWeather/weather-smoke-*.png`（gitignored），画面包含漏斗、倒计时与体素地形。

## 实现要点

- `FWeatherDirector::BeginEvent` 支持脚本强制流星/龙卷，`BeginWave` 复用同一入口。
- `ABTBMeteor`：物理球体、按 spawn 缩放/质量/速度初始化、命中与 7 s 寿命清理。
- `ABTBTornado`：旋转圆柱，40 m 内对玩家 hull 施加切向与上升风力，事件结束由世界层销毁。
- 正常探索模式从 `StartExploration` 开始，按 90 s 波次与 40% 概率触发；冒烟使用手动 `Tick` 避免自动波次。

## 限制

1. 陨石不结算伤害、不破坏方块；龙卷只有简化风力和灰盒外观。
2. 没有正式 Niagara、音效、镜头震动或天气 HUD；预警只是屏幕调试文本。
3. 未与 Unity 运行时逐项对照事件概率、流星落点与风力数值。
