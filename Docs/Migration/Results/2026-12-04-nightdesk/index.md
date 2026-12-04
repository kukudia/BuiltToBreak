# BuiltToBreak NightDesk 交接

UE 5.9 Preview 2，CL 60738873。Win64 Development 试玩包位于 `Builds/Night-20261204-meridian/Windows/BuiltToBreak.exe`。启动后在主菜单选 `Finch [Sample]` 进入 Meridian。点机库或按 D 部署，点 Start wave 或按 Space 开波。Finch 在 4 个库位中可用 2 个。每艘 475 币。用 `SalvageFinch` 可查看货舱和采集机。N 去探索，Esc 回主菜单。

| 交付 | 本地提交 |
| --- | --- |
| 探索流送、场景与原创航标 | `6743e04`、`c363714`、`3ca3f43`、`f2766e0`、`68174cd` |
| 载具实例渲染与工坊打包修复 | `9dabb94`、`673d976`、`fa60083` |
| Design、机库部署、HUD、炮火、驾驶舱爆炸和残骸 | `921eac4` |
| 炮塔供电门槛与可编辑机库材质 | `aee7310`、`0ec8aa6` |
| L1 取证与打包程序验证入口 | `4cde7f7`、`12a1a9d`、`faee349`、`ded502d` |

当前 Editor 通过 58 项自动化。最终地图通过 DX12 Standalone 实战并检查了画面。Win64 包完成实际交火、42 次命中、2 次驾驶舱爆炸与残骸、双舰返航和探索往返。全流程使用正式地图与玩法代码，自动化驱动入口及动作。实际手动键鼠、声音试听、Unity 跨引擎对照仍待验证。Unity 的链式爆炸、自选基地和机库替换尚未移植。[打包攻城报告](packaged-siege.json) · [打包模式往返](packaged-mode.json) · [部署验收](../2026-12-04-meridian-commands/index.md)

最终 40 舰、160 炮塔 DX12 离屏基准未过帧时门槛。每轮预热 6 秒并采样 60 秒，门槛为 P95 ≤16.67 ms、最大帧 ≤33 ms、超 16.67 ms 帧比例 <0.5%。

| 二进制 | P95 | 最大帧 | 超预算帧比例 |
| --- | ---: | ---: | ---: |
| 旧包较早的三轮 | 4.946–5.145 ms | 10.426–13.112 ms | 0% |
| 新包收尾三轮 | 23.230–27.667 ms | 35.044–41.936 ms | 39.24–62.74% |
| 旧包收尾对照 | 25.688 ms | 37.241 ms | 56.87% |

新包首轮炮塔工作 P95 为 0.433 ms，旧包收尾对照为 0.395 ms。两包均能复现帧时过预算，根因待查。新包启动程序 SHA-256 为 `FB96B163525254F7EE819905478D299EC63799D718C6B86DB9EF7224D2EC2B81`。单轮原始 JSON 在本目录。完整运行日志在 `Saved/BTBBench/L1-packaged-meridian` 和 `Saved/BTBBench/L1-paired-old`。此前通过的报告保存在 `Saved/BTBBench/L1-packaged-final`。

```powershell
./Tools/Migration/run-p3-l1.ps1 -PackagedExecutable 'Builds/Night-20261204-meridian/Windows/BuiltToBreak.exe'
./Tools/Migration/run-p3-l1.ps1 -PackagedExecutable 'Builds/Night-20261204-verified/Windows/BuiltToBreak.exe' -Runs 1
```
