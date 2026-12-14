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

以前每个控件自己选择中英文，译文、格式和功能逻辑混在一起，增加语言会影响所有调用者。现在把译文保存在 [Content/BTBText](../Content/BTBText)，代码以稳定键取值。修改文案保留键名。Design、玩家名称、路径、输入命令和存档 ID 保持原义。

1. 复制 en.json，按语言代码命名 UTF-8 文件，将 _name 改为语言自称。保留全部键和 {0} 等位置参数，语序可调整。补充目标文字所需字体覆盖。
2. 运行 `node Tools/verify-language.cjs`，检查静态引用、空值、占位符和多语言键集合。动态 Parts.* 及 Surface.* 还需在工坊抽查。
3. 重启进程后[语言目录](../Source/BTBRuntime/Private/UI/BTBLanguage.cpp) 会发现新表，设置页自动列出。未知语言和缺键回退英语，英语也缺失时静态标签显示键名。保存语言后检查重开、取消和旧偏好加载。
4. [构建规则](../Source/BTBRuntime/BTBRuntime.Build.cs) 以 NonUFS 发布这些表。分发时保留整个 Windows 目录。更改已发布的表后重新启动游戏。

## 验证记录与边界

UE 5.9.0 Win64 Development 编译、DX12 离屏自动化及 BuildCookRun 均完成。可在 Editor 控制台运行以下命令。

```text
Automation RunTests BTB.Editor.DemoFleet+BTB.Editor.BilingualMenu+BTB.Editor.SettingsTransaction+BTB.Editor.OutpostExamples+BTB.Editor.StructureArt+BTB.Editor.StructureBudget
```

六项均报告 Success。Saved/Logs/V3FinalTests.log 中引擎初始化前有 13 条 Condition failed，旧版启动日志也有相同记录，来源尚未定位。打包版在独立 UserDir 运行 L_Exploration 的 -BTBWorldSmoke 和 -BTBStructureBlastSmoke，报告均为 PASS。复核 Saved/V3FixtureCropped.png 可见测试平台的独立模型。语言表和三份舰船文件与发布目录 SHA-256 一致。未做长时间手飞、全部基地逐件目视或所有语言布局验收。
