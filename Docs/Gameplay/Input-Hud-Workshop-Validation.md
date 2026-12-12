# 输入与 HUD 验收（2026-12-13）

环境：UE 5.9.0 正式版 CL 61469031，Win64 Development Editor。功能、操作和源码图见 [输入与 HUD](Input-Hud-Workshop.md)。

## 已验证

- C++ / UHT Editor 构建成功；正式版 Editor commandlet 创建并保存八个 Enhanced Input 资产，零错误、零警告。资产通过 LFS 管理。
- `BTB.Editor.WorkshopEntry` 的真实 PIE 按键回归通过：无右键不移动，右键下 Q 上/E 下、同按抵消，松开右键立即停止，方向键同样受门控；真实 Debug 按钮能切换选项。最终日志：`Saved/Logs/InputFinal-20261213.log`。
- DX12 工坊烟测通过，已检查截图：原 DEBUG GRID 保留，五个独立 Debug 选项完整可见。报告与截图：`Saved/BTB/WorkshopDiagnostics-20261213/{report.json,diagnostics.png}`。
- 全量中的 `CargoSpill` 通过，包含实际收集 Bot Actor 停泊在容器局部上方 10 cm 的新断言。
- 最终源码的 DX12 `BTB.Editor.SiegeSceneHangar` 独立通过：通过 HUD 修理命令恢复真实机库模块，扣费等于报价，再次点击不扣费。日志：`Saved/Logs/RepairHudFinal-20261213.log`。
- PowerShell 修改脚本语法、uproject JSON、`git diff --check` 通过。

## 综合测试的剩余失败

全量运行 110 项，107 项通过，3 项失败，日志：`Saved/Logs/CI-135dada8-f495-4a31-b58a-8789967af586.log`。首次新引擎 shader 编译曾耗尽旧 600 秒时限，CI 默认总时限已改为 1200 秒并可通过参数调整。

关闭其他引擎进程后，DX12 串行复测 `AutonomousFlight`、`SiegePilotDeathCamera` 均通过；`WorldEntry` 仍失败。日志：`Saved/Logs/SequentialRecheck-20261213.log`。该次第一波等待出库超时，后续结算断言连锁失败。

单独 NullRHI 复测 `WorldEntry` 已实际完成两波、第一波返航与货物保存，并执行 HUD 修理恢复/扣费/重复点击断言且未报告这些断言失败；整项仍失败。第二波记录 `Recovery stalled in heavy-bay--1`，载具被现有返航规则回收，储备舰交换及货物断言失败；NullRHI 下驾驶舱 Niagara 数量断言也失败。日志：`Saved/Logs/WorldIsolated-20261213.log`。

DX12 `run-p3-siege.ps1 -Render -LiveCombat -CapturePlayerKill` 也未通过：90 秒仍停在出库阶段（step 1），未取得有效的击杀画面。报告：`Saved/BTBSiege/siege-smoke-6ce2e6cd-81c4-4ab8-8562-4ce59d602aa3.json`；日志：`Saved/Logs/P3Siege-391b45b3-5103-4290-874b-c415b8cd7373.log`。因此两种模式的击杀列表目前具有数据断言与共享渲染实现检查，缺少本次新增列表的实际击杀截图验收。

这些结果说明综合测试未全绿，不能据此声称完整回合、长时间导航与货物回归已通过；本次未放宽返航、核心存活或修理规则，也未删除相关断言。尚未做改动前同环境的对照运行，因此不将剩余失败定性为既有问题或排除回归。

未执行正式打包及人工长时间试玩。Enhanced Input 第一版覆盖移动、悬浮、制动；鼠标捕获、开火、菜单仍使用现有按键事件。
