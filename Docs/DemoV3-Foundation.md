# 试玩版 V3 故障复盘

这次漏检有一个共同点。验证只看了输入数据或中间结果，没有跟到玩家使用的对象。Vanguard 和 Atlas 都能读档，建筑也有足够的实例数，但这些检查无法证明每个负载通电、舰船能升空、玩家看到正确模型。新增 Design 要追踪同一个部件在各入口的最终表现。

## 舰船有推力却不能正常起飞

[电网](../Source/BTBRuntime/Private/Power/PowerNetwork.cpp) 先连接发电和输电节点，再按局部坐标逐轴判断负载覆盖。即使发电功率足够，未覆盖的推进器仍无法工作。Vanguard 原有 0 个输电器，Atlas 的 8 个输电器没有覆盖全部外侧推进舱。两艘各将 6 个对称分布的维修机器人舱位改作输电器，分别达到 6 和 14 个。代价是各减少 6 个维修舱。Swift、推力参数和电网规则保持原值。玩家已复制的 Design 独立保存，要试新版请从随包示例打开。

[DemoFleet](../Source/BuiltToBreak/Private/Sim/Tests/DemoFleetTest.cpp) 自动枚举 Content/Demo/Vehicles 下的 *.design.json。逐舰初始化，复制实际节点并同时申请全部负载，检查工作状态。另在 PIE 中实际施加上升输入 4 秒，检查高度、供电、姿态及松键后的目标高度。两项检查分开进行，满载检查不等同于持续飞行。最后一次记录 Swift、Vanguard、Atlas 分别上升 24.93、15.84、8.56 米，向上向量 Z 均为 1.000。数值会随模拟步长变化。

## 建筑部件丢失外观

[探索](../Source/BuiltToBreak/Private/World/BTBWorldBuildings.cpp) 和 [基地](../Source/BuiltToBreak/Private/Siege/BTBSiegeStage.cpp) 之前仅传入网格姿态和碰撞立方体。批次复制碰撞组件，丢失目录里的模型及原生材质。修复和碎片继续沿用这个错误。参考 HY-Sandbox 同一部件保留外观和行为的方式，在 UE 中让目录定义跟随部件进入装配。

- [AddDesignModule](../Source/BuiltToBreak/Private/Siege/BTBStructureActor.cpp) 通过 [PartArt](../Source/BuiltToBreak/Private/Build/PartArt.cpp) 加载模型。碰撞、耐久和支撑仍按原索引处理。明确指定但加载失败的资源会输出部件 ID 和路径。
- 可见实例按模型和覆盖材质分批。没有表面覆盖时保留模型各材质槽。首次显示、修复和碎片复用 VisualPose。程序生成的机库外壳等几何可直接使用 AddModule。
- 新增 Design 类型时，选同一个带独立模型的部件，对照工坊、菜单、实际部署和重新加载后的模型与朝向。检查损毁、修复和脱落，特别检查空材质 ID。只统计组件数或检查模型能否单独加载都会漏掉这次故障。

[StructureArt](../Source/BuiltToBreak/Private/Siege/Tests/StructureBudgetTest.cpp) 从 North Watch 和 Harbor 读取 CargoHold，检查结构装配后的实际实例、材质槽、碰撞和修复。该用例直接调用装配入口。打包版另跑探索流送和破坏测试。驻防舰可能挡住建筑，目视复核可在独立 UserDir 的工坊中将功能件放到无遮挡的平台上。

## 语言维护

在内容浏览器打开 [DT_Localization](../Content/BTB/Data/UI/DT_Localization.uasset)，路径为 `/Game/BTB/Data/UI`。原有两份 JSON 中的 364 对值已逐行比对并迁移，包含语言选择器使用的 `_name`。

1. Row Name 对应稳定键，忽略大小写。在 English 和 Simplified Chinese 两列填写译文，Notes 可记录场景或参数含义。保留 {0} 等位置参数及重复次数，可按语序调整顺序。中文界面保留 Design。
2. 保存资产后重开对应页面。批量修改可通过 UE DataTable 导入导出 UTF-8 CSV，保留行名列。更新发布版需重新 Cook 和打包。
3. [语言子系统](../Source/BTBRuntime/Private/UI/BTBLanguage.cpp) 保持表引用，查找时直接读取当前行。中文为空时显示英文，未知语言回退英文，静态标签找不到行时显示键名。增加第三种语言需扩展[行结构](../Source/BTBRuntime/Public/UI/BTBLocalizationSubsystem.h)、语言列表、选列逻辑、校验与字体覆盖。
4. [LocalizationTable](../Source/BTBRuntime/Private/UI/BTBLocalizationTest.cpp) 检查空译文、参数集合、静态标签和回退。工坊动态 Parts.* 与 Surface.* 另行抽查。运行菜单及设置测试时将 -UserDir 指向项目 Saved/Automation 下的独立目录，并指定 -RenderOffscreen，避免因保护用户配置而跳过测试。

## 验证记录与边界

UE 5.9.0 Win64 Development 编译、DX12 离屏自动化及 BuildCookRun 均完成。可在 Editor 控制台运行以下命令。

```text
Automation RunTests BTB.Editor.LocalizationTable+BTB.Editor.DemoFleet+BTB.Editor.BilingualMenu+BTB.Editor.SettingsTransaction+BTB.Editor.OutpostExamples+BTB.Editor.StructureArt+BTB.Editor.StructureBudget
```

以下为 JSON 迁移前的 V3 记录。六项均报告 Success。Saved/Logs/V3FinalTests.log 中引擎初始化前有 13 条 Condition failed，旧版启动日志也有相同记录，来源尚未定位。打包版在独立 UserDir 运行 L_Exploration 的 -BTBWorldSmoke 和 -BTBStructureBlastSmoke，报告均为 PASS。复核 Saved/V3FixtureCropped.png 可见测试平台的独立模型。语言表和三份舰船文件与发布目录 SHA-256 一致。未做长时间手飞、全部基地逐件目视或所有语言布局验收。
