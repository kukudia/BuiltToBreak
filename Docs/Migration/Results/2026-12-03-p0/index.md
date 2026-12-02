# P0 基准归档 · 2026-12-03

UE 5.9.0 CL 60738873，灰盒 40 舰使用 Windows Development 打包、DX12、1280×720、RTX 3070 驱动 621.01。每条路径 1 次，暖机 6 秒后采样 22 秒。A 组的 2 舰报告是首轮 NullRHI 冒烟。

| A 组路径 | 2 舰冒烟 | 40 舰 DX12 | GPU p95（ms） | 本地显存峰值（MB） | 舰队装配（ms） |
|---|---|---|---:|---:|---:|
| Static HISM | [JSON](static-hism-2.json) | [JSON](static-hism-40.json) | 3.807 | 604.51 | 16.137 |
| Root ISM | [JSON](root-ism-2.json) | [JSON](root-ism-40.json) | 4.258 | 567.57 | 11.886 |
| Root HISM | [JSON](root-hism-2.json) | [JSON](root-hism-40.json) | 4.994 | 572.07 | 19.420 |
| Batch ISM | [JSON](batch-ism-2.json) | [JSON](batch-ism-40.json) | 3.933 | 580.19 | 1.085 |

四条路径均满足 GPU p95 ≤14 ms、进程本地显存 ≤6500 MB。舰队装配覆盖 CPU 侧部件创建与注册。单舰门槛单独用 Catamaran 核对，1,081 条记录的总装配耗时 **0.211 ms**，满足 <300 ms。I/O、解析和坐标转换另计 14.713 ms。[Catamaran JSON](catamaran-assembly.json)

| B 组报告 | 夹具 | 候选舰 | 成对检查 | 精确测试 | 首批 32 对后剩余 |
|---|---|---:|---:|---:|---:|
| [初始对照](query.json) | 固定合成 AABB，覆盖等深度和空结果 | — | — | V0 15,372 / V1 566 | V1 534 |
| [40 舰 V0](query-40-v0.json) | Finch AABB，每四艘重叠成一组 | 40 | 1,560 | 1,560 | 1,528 |
| [40 舰 V1](query-40-v1.json) | 同一输入，按 X 轴筛选 | 40 | 876 | 120 | 88 |

V0 与 V1 的胜出候选与穿透深度校验和一致。预算限制每批精确测试数，宽相构建耗时另列。历史失败的 `assembly-2.json` 保留在本机，归档采用新的打包成功结果。

```powershell
# 从工程根目录运行。每次使用新的输出目录。
$game = 'Builds/P0Close/Windows/BuiltToBreak/Binaries/Win64/BuiltToBreak.exe'
$out = "Saved/BTBBench/p0-replay-$(Get-Date -Format yyyyMMdd-HHmmss)"
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
foreach ($path in 'static-hism','root-ism','root-hism','batch-ism') {
    ./Tools/Migration/run-p0.ps1 -Executable $game -Scenario $path -Ships 40 -Report "$out/$path-40.json"
}
foreach ($version in 'v0','v1') {
    ./Tools/Migration/run-p0.ps1 -Executable $editor -Scenario query -Ships 40 -QueryVersion $version -NullRhi -Report "$out/query-40-$version.json"
}
node Tools/Migration/export-catamaran.mjs D:/git_projects/Unity/HY-Sandbox "$out/Catamaran.design.json"
./Tools/Migration/run-p0.ps1 -Executable $game -Scenario assembly -NullRhi -Fixture "$out/Catamaran.design.json" -Report "$out/catamaran-assembly.json"
```

采样定义与 P0 剩余验收见[运行说明](../../P0-Runbook.md)。
