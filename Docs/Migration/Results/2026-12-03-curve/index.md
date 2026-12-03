# P1 2/10/20/40 舰空转曲线（2026-12-03）

## 结论

本轮补齐了 2/10/20/40 舰各 **3 次重复**的 DX12 打包采样。**相对扩展性**与 P0 一致：实例更新与 GPU 帧时随舰数平缓增长，没有出现二次项尖峰。但本会话的**绝对帧时不可与 P0 归档直接比较**：桌面当前由 60 Hz 的虚拟显示器承载，帧间隔被 present 节奏压在 16.5 ms；用 P0 旧包复跑得到同一组数字，证明差异来自环境而不是代码。

| 舰数 | 帧间隔 p95（ms） ×3 | 实例更新 p95（ms） | GPU 帧时 p95（ms） | 显存峰值（MB） |
|---:|---|---:|---:|---:|
| 2 | 16.47 / 16.50 / 16.58 | 0.023–0.030 | 5.93–5.97 | 542.7 |
| 10 | 16.46 / 16.47 / 16.49 | 0.045–0.048 | 6.27–6.29 | 552.3 |
| 20 | 16.56 / 16.58 / 16.59 | 0.073–0.076 | 6.58–6.61 | 554.4 |
| 40 | 16.54 / 16.57 / 16.58 | 0.133–0.139 | 7.46–7.53 | 552.6 |

- 实例更新 p95 从 2 舰到 40 舰增长 **5.8×**（舰数 20×），GPU 帧时增长 **1.26×**。
- P0 归档的 40 舰同路径为 4.34 ms（p50）/ 5.03 ms（p95）、GPU 3.93 ms。本会话用 `Builds/P0Close` 旧包复跑得到 **11.36 / 16.45 ms、GPU 7.49 ms**，与本轮新包一致，说明是显示/功耗状态变化，而非本轮代码或内容变化。
- 因此本轮数据只用于**相对曲线**；要核对 8.00 / 9.80 / 12.00 / 16.67 ms 的绝对门槛，需在 P0 原显示配置（240 Hz 级别、窗口前台）下重跑。

## 命令

```powershell
$game = 'Builds/P1Curve/Windows/BuiltToBreak/BuiltToBreak.exe'
$out = "Saved/BTBBench/p1-curve-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
foreach ($ships in 2,10,20,40) {
  foreach ($repeat in 1,2,3) {
    ./Tools/Migration/run-p0.ps1 -Executable $game -Scenario batch-ism -Ships $ships `
      -Report (Join-Path $out ("batch-ism-{0}-r{1}.json" -f $ships, $repeat))
  }
}
```

环境：UE 5.9.0 CL 60738873，Windows Development 打包（`BuildCookRun`），DX12，1280×720 窗口，RTX 3070 驱动 621.01，种子 4721，暖机 6 s + 采样 22 s。报告 CVar：`r.VSync=0`、`t.MaxFPS=0`、`r.Nanite=0`、`r.Shadow.Virtual.Enable=0`、`r.ScreenPercentage=100`、`smoothFrameRate=false`。

## 未覆盖

- 帧间隔的 Present 间隔需要 ETW/PresentMon 权限；本机仍未取得（P0 遗留）。
- 显示刷新率恢复后需重跑一轮，才能把绝对帧时写回 §3.1 的门槛核对。
- 2 舰 8.00 ms 的目标若以 60 Hz 显示承载无法判定；必须前台窗口且关闭合成器限速。
