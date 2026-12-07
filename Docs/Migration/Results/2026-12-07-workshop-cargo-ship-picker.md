# 工坊旋转、仓体与机库选船

- 工坊占格以旋转后的三个局部轴计算，调试框使用同一世界轴对齐边界。回归覆盖 2×2×1 复合旋转、相邻不重叠和实际交叠。选中的部件仅绘制一次，原网格的全部材质槽使用半透明预览材质。
- 工坊、探索、飞行试炼及 Siege 自由镜头共用鼠标增益；向上移动为正俯仰。试炼补上俯仰控制。
- 三种仓体参考 HY-Sandbox `a07efb53` 的 Prefab，在 UE 中以自制可编辑网格和材质重建；资产位置和再生成命令见 [PartArt](../PartArt.md)。
- Meridian 空机库打开构型列表后，单击适配舰船即部署。若泊位被挡，保留列表和余额，移除障碍后可以再次点选。已有舰船的换购保留预览和确认。

UE 5.9 Preview 2，`D:\git_projects\UE\BuiltToBreak`：Editor 构建及三种仓体的独立加载校验通过（`Saved/Logs/CargoHoldVerify.log`）。DX12 Editor 自动化中，`BTB.Build` 九项、`CargoSpill`、`WorkshopEntry`、`ExplorationPointer` 和 `SiegeShipPicker` 通过。选船用例从正式菜单进入 Meridian 并派发 HUD 点击，验证障碍拒绝、余额和编成不变、清开后一次点击部署且精确扣款。

复现选船用例：`UnrealEditor-Cmd.exe BuiltToBreak.uproject -unattended -nop4 -nosound -d3d12 -RenderOffscreen -ExecCmds="Automation RunTests BTB.Editor.SiegeShipPicker" -TestExit="Automation Test Queue Empty"`。

整场 `SiegeSceneHangar` 未通过：686×320 的 PIE 视口没有可点击场景标记，且壳体修理断言未通过（`WorkshopSiegeInputs.log`）。`WorldEntry` 也未通过，日志显示首波采集舰未完成返航，后续流程断言失败（`WorkshopSiegeCargoTests.log`）。这两项未建立改动前基线对照。实际鼠标手感、发电机选中材质和仓体近景仍需在正式工坊及实景复核。
