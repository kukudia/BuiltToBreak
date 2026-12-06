# 2026-12-07 交接：RVO 收尾与残留验收

- 分支：`feat/runtime-flight`
- 最近提交：`3b7b877 Summary: Use sliders for pause volume and look settings`
- 全量套件：**95/95**（`Chronology-FullSuite-A/B.log` 连续两次；`Chronology-FinalSuite.log` 在提交状态复跑）

## 本轮收尾完成的

| 项 | 证据 |
| --- | --- |
| 舰队水平会车避让（03ac9ecc/fbdb05a2） | 规则 `BTB.Nav.FleetAvoidance`、正式入口 `BTB.Editor.FleetAvoidance`、物理穿越 `BTB.Editor.FleetAvoidancePass`（最小中心距 1,986 cm、29 配对/338 修正） |
| RVO 数值与预算 | Unity 固定基线 head-on/stacked/wall 复跑；20 舰交火 RVO 开/关 P95 11.16/10.94 ms；见[会车避让](2026-12-06-fleet-avoidance.md) |
| C01-8 爆炸释放货舱与残骸 | 货舱掉落、10 s 寿命、200 m/10 s 距离清理（`BTB.Sim.FragmentCleanup`）；32 组上限与录像对照待做 |
| U01-14 货舱视图 | 液位条、电源灯、特殊部件 ISM 标记；`BTB.Editor.CargoSpill` 覆盖 7/100 与 2/0 标记 |
| M01 暂停/设置 | Esc 暂停、Resume/Restart/Main Menu、VOLUME/LOOK 滑条、主音量走 Master 总线、灵敏度接入探索/攻城/试炼；`BTB.Editor.PauseMenu` |
| W01-5 结构预算 | 113 模块 → 1 批次/113 实例/4.6–5.1 ms；20 舰 + 8 栋 P95 +0.33 ms；见[结构预算](2026-12-07-structure-budget.md) |
| 稳定性 | `WorldEntry` 天气闸门、地形流送等待、`SiegeInterwaveSweep` 天气夹具；连续两次 95/95 |

## 已知偶发\n\n`SiegeFleetRefit` 在一次全量中 quote 期望 5、实际 6；单独运行与下一次全量均通过。疑与回收阶段的额外部件损伤有关，已记入[稳定化记录](2026-12-06-worldentry-stability.md)待专项复现。\n\n## 残留

[剩余验收审计](2026-12-07-residual-audit.md) 把 **54 项部分完成**按关闭路径分组：

- 可 UE 自动化：S01-8 驻军编辑、W01-5 碎片/打包帧时、K01 探索实弹、R01-4 实键盘、C01-6 驾驶舱断边、U01-5 名牌上限。
- 需 Unity 运行时/编辑器：C01-2/3/7、T01-3、R02、S01-2/3、B01–B03、W02、X01、F01/F02、V01。
- 手动/美术：U01 画面、M01 布局、B06 装甲 Prefab。
- 范围另议：R01-8、T01-6、S01-6。

## 复现

```
Build.bat BuiltToBreakEditor Win64 Development -Project=BuiltToBreak.uproject -WaitMutex -NoHotReload
UnrealEditor-Cmd.exe BuiltToBreak.uproject -dx12 -unattended "-ExecCmds=Automation RunTests BTB" "-TestExit=Automation Test Queue Empty" -log=Chronology-FullSuite.log
```

日志在 `Saved/Logs`（gitignored）；基准报告在 `Saved/BTBBench`。
