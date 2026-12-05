# 舰载维修机器人

在工坊给载具装配维修仓和发电部件，保存构型，再从正式菜单选择该构型进入探索；部署该舰的 Meridian 也使用同一个载具初始化入口。维修仓的兼容资源名为 `RepairBotContianer`。当同一艘船有存活部件受损时，机器人搜索仓位周围 10 米内的最近目标，请求功率并出动。维修默认每秒 20 点，满耐久或目标失效后重新搜索或返航。供电只限制离仓，已离仓的机器人可以完成本次任务。已摧毁或脱离船体的部件不能被修复。

维修节奏取自 Unity `a07efb53` 的 `Assets/Resources/Blocks/RepairBotContianer.prefab`。搜索与维修参数可在 `ABTBRepairBot` 子类默认值中编辑，`ABTBVehicle::RepairBotClass` 可指定替换类。目前飞行使用 BTB 共用的速度、制动及两段停靠计算，视觉使用基础几何，未迁移 Unity 原始模型、特效或障碍绕行。Meridian 基地布局内的维修仓留给[下一项](Next-Feature.md)。

源码推导：

```mermaid
flowchart TD
    A["ABTBVehicle::InitializeResolvedDesign"] --> B["SpawnRepairBots · 按仓位生成机器人"]
    B -.-> C["ABTBRepairBot::Tick · 验证同船耐久目标"]
    C --> D["UpdatePowerRequest · 按当前载具注册的仓位节点请求功率"]
    D -->|有电出仓| E["Navigate → FDamageModel::RepairPart"]
    C -->|无目标| F["Navigate → StepDocking · 用实时仓位返航并卸载功率请求"]
    C -->|仓位或驾驶舱报废| G["Destroy → EndPlay"]
    H["ABTBVehicle::EndPlay"] --> G
```

入口见 [BTBVehicle.cpp](../../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)，飞行、供电和返航见 [BTBRepairBot.cpp](../../Source/BuiltToBreak/Private/Bots/BTBRepairBot.cpp)，耐久恢复见 [DamageModel.cpp](../../Source/BTBRuntime/Private/Combat/DamageModel.cpp)。

UE 5.9 CL 60738873 Editor 构建通过。专项 `BTB.Editor.RepairSortie` 从正式菜单 Launch 打开隔离构型，验证了断电不出仓、不恢复耐久；恢复供电后修至上限、停回仓位并撤掉功率请求。原始日志：`Saved/Logs/RepairSortie-2026-12-05.log`。本轮未做手动追踪、复杂障碍、视觉或 Meridian 部署实测。
