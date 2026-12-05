# 下一项：Meridian 基地维修仓（R02）

- [ ] 接通 Meridian 基地布局中的维修仓。排期锚点为 Unity `2c972122`，实现以固定基线 `a07efb53` 的维修仓 Prefab、`RepairTargetSearch` 和正式 Meridian 场景为准。
- 从正式菜单进入 Meridian Airworks。先核对布局 `RepairBotContianer` 在 Unity 中归属哪个 ControlUnit、如何获得功率，以及战间阶段是否允许出动。UE 侧从现有基地模块耐久和供电入口接入，复用载具机器人的维修节奏和停靠规则；按金币进行的基地修缮仍由原入口处理。
- 验收：让最近的友方基地模块受损，记录维修仓有电时出动、维修、返航和功率请求释放；另验证断电不出仓、已摧毁模块不复活，以及切换关卡后机器人清理。更新 R02 的 `UEStatus`。已实现的舰载维修不重复跑。
