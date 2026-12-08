# 载具与基地维修机器人

在工坊给载具装配维修仓和发电部件，保存构型，再从正式菜单选择该构型进入探索；部署该舰的 Meridian 也使用同一个载具初始化入口。维修仓的兼容资源名为 `RepairBotContianer`。当同一艘船有存活部件受损时，机器人搜索仓位周围 10 米内的最近目标，请求功率并出动。维修默认每秒 20 点，满耐久或目标失效后重新搜索或返航。供电只限制离仓，已离仓的机器人可以完成本次任务。已摧毁或脱离船体的部件不能被修复。

维修节奏取自 Unity `a07efb53` 的 `Assets/Resources/Blocks/RepairBotContianer.prefab`。搜索与维修参数可在 `ABTBRepairBot` 子类默认值中编辑，载具用 `RepairBotClass`、攻城 Stage 用 `BaseRepairBotClass` 指定替换类。目前飞行使用 BTB 共用的速度、制动及两段停靠计算，视觉使用基础几何，未迁移 Unity 原始模型、特效或障碍绕行。

从主菜单选择 **Meridian Airworks** 并进入攻城，基地会为布局中的维修仓生成机器人。Unity 基线把基地作为独立 ControlUnit，维修从开波持续到舰队返航结算；UE 保留这一范围。维修仓仅修复同一基地内仍存活的模块。仓位毁坏后回收机器人，付费重建仓位后重新生成。结算或判负时，UE 将仍在执行任务的机器立即停回仓位并撤销请求。基地卸载时销毁其所有机器人。

基地用存活发电模块的总输出分摊正在请求的维修负载，低于仓位最小功率时无法出仓。旧布局中的中继件仍可作为构型部件读取，基地维修不计算无线覆盖或中继连通。机器人维修不扣金币，战间付费修缮仍负责重建毁坏模块。

源码推导：

```mermaid
flowchart TD
    A["ABTBVehicle::InitializeResolvedDesign"] --> B["SpawnRepairBots · 按仓位生成机器人"]
    B -.-> C["ABTBRepairBot::Tick · 搜索宿主的存活模块"]
    I["ABTBSiegeStage::DeployBaseDesign"] --> J["ABTBStructureActor::ConfigureRepairBays"]
    J -.-> C
    C --> D["UpdatePowerRequest · 查询载具节点或基地的发电预算"]
    D -->|有电出仓| E["Navigate → RepairPart / RepairLiveModule"]
    C -->|无目标| F["Navigate → StepDocking · 用实时仓位返航并卸载功率请求"]
    C -->|仓位或驾驶舱报废| G["Destroy → EndPlay"]
    H["ABTBVehicle::EndPlay"] --> G
    K["ABTBSiegeStage · 开波、结算、判负"] --> L["ABTBStructureActor::SetRepairActive · 控制基地出动"]
    L -.-> C
    M["ABTBStructureActor::EndPlay"] --> G
```

入口见 [BTBVehicle.cpp](../../Source/BuiltToBreak/Private/Sim/BTBVehicle.cpp)，飞行、供电和返航见 [BTBRepairBot.cpp](../../Source/BuiltToBreak/Private/Bots/BTBRepairBot.cpp)，耐久恢复见 [DamageModel.cpp](../../Source/BTBRuntime/Private/Combat/DamageModel.cpp)。

UE 5.9 CL 60738873 Editor 构建通过。NullRHI PIE 专项 `BTB.Editor.MeridianRepairSortie` 从正式菜单进入 Meridian，验证部署阶段停用、无发电时请求功率但不出仓、恢复发电后修复存活模块并返航撤销请求、仓位毁坏后清理机器人且不会被维修重建、舰队返航期间仍启用、结算后停用，以及回菜单卸载。受损模块和断电状态由测试注入，波次及出动走生产代码。共享路径的 `BTB.Editor.RepairSortie` 同次通过，验证载具失电、维修和停靠。原始日志：`Saved/Logs/MeridianRepairSortie-2026-12-05.log`。未做人工视觉、复杂障碍或 Unity 实时对照。
