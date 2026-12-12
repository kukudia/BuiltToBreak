# 工坊部件素材

将 Synty Polygon Sci-Fi Space 导入 `/Game/PolygonSciFiSpace` 后，在项目根目录构建 `BuiltToBreakEditor`，再运行：

```powershell
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$project = (Resolve-Path .\BuiltToBreak.uproject).Path
& $editor $project -run=BTBBakePartArt -AllowCommandletRendering -unattended -d3d12 -RenderOffscreen -RebakeHoverIcons
& $editor $project -run=BTBBakePartArt -AllowCommandletRendering -unattended -d3d12 -RenderOffscreen -RebakeSpaceKitIcons
& $editor $project -run=BTBBakePartArt -AllowCommandletRendering -unattended -d3d12 -RenderOffscreen -PreviewHoverNozzle
& $editor $project -run=BTBBakePartArt -VerifyOnly -unattended -nullrhi
```

- `/Game/BTB/Art/{Propulsion,Weapons,Cargo,Bots,Power,FlightControl,Structure}`：16 个 Unity prefab 对应的主网格。只有骨骼网格版本的模型以原始静止姿态转成静态网格。
- `/Game/BTB/Art/Shared/SpaceKit`：网格、材质和贴图的本地副本。原素材保留；验证模式检查产物是否仍依赖原素材包。
- 各功能下的 `Icons`：目录内已烘焙部件的 128×128 图标。基础方块按网格尺寸烘焙。追加 `-RebakeIcons` 可覆盖图标，已有网格会保留。

已有工作区可重新运行上面的烘焙命令修复实例材质。工具会把 InstancedStaticMeshes 用途保存到项目内的材质副本，并刷新图标。验证模式会核对材质图、贴图引用、用途标记和 16 个模型的材质槽。

SpaceKit 在装配时统一绕 UE 竖轴旋转 −90°，将素材横向 +Y 映射到游戏前向 +X。工坊、构型预览、舰体和碎片在计算网格适配前应用该变换。推进器底座、炮塔底座和 Bot 也使用同一变换。活动喷口与炮塔通过各自的骨骼换算保持对准推力及瞄准方向。原始资源包以供应商坐标保留在 Content Browser 中，`-RebakeSpaceKitIcons` 将部件栏图标刷新到游戏坐标。

商业素材及派生资产保存在本地，目录只保存软引用。公开仓库跟踪接入代码和烘焙工具。没有本地资产时，模型回退到原有方块，目录仅显示名称。

推进器沿用 Synty 素材包原有 UV、材质和骨架。两种 Hover 共用一个通风口网格，素材的 +Y 开口旋到部件局部 -Z，小件 1 格、大件 2 格，比例为 1:2。喷焰锚和工坊图标使用同一个网格变换；`-PreviewHoverNozzle` 从装配后的模型下方取景并输出 `Saved/HoverNozzle.png`。通用推进器保留底座根骨和喷口子骨。导入模型排气口沿 −Y，运行时将喷口子骨校准到推力坐标系，喷焰锚取自两侧实际开口。碰撞、连接点与构型格式由原有目录和 Chaos 船体维护。运行调试可在载具组件树查看 Poseable Mesh，重做素材时通过上面的命令重新复制与烘焙。

[部件 Data Asset](PartCatalogAuthoring.md) 中的模型和图标引用 → [烘焙映射和保存](../../Source/BuiltToBreak/Private/Build/Editor/BTBBakePartArtCommandlet.cpp) → [部件资产解析及实例化](../../Source/BuiltToBreak/Private/Build/PartArt.cpp) → [工坊模型](../../Source/BuiltToBreak/Private/Build/BTBBuildStage.cpp)、[部件栏](../../Source/BuiltToBreak/Private/UI/BTBBuildWidget.cpp)或[载具及碎片](../../Source/BuiltToBreak/Private/Sim/Presentation/VehicleVisuals.cpp)。

模型在 UE 网格内按比例适配。场景中的构型预览也使用主网格。Unity prefab 的子网格组合、局部轴和安装偏移没有逐件复刻。炮塔烘焙也保留三款骨骼网格及其依赖，供战斗中的横转、俯仰和炮口定位使用。[K01 验证记录](Results/2026-12-05-chronology.md)

维修和采集 Bot 共用 HY-Sandbox `a07efb53` 的 `Bot.prefab` 所用无人机静态网格。按源 Prefab 缩放至 0.4、绕竖轴旋转 180° 并下移 10 cm。模型和原材质、UV 一起由上面的 `BTBBakePartArt` 复制到本地 `/Game/BTB/Art/Bots/SM_Veh_Drone_Repair_01`。商业素材走项目现有的本地导入流程，缺少网格的工作区显示原简模。运行时碰撞由独立的 18 cm 半径球体处理。[Bot 模型接入](../../Source/BuiltToBreak/Private/Bots/BTBBotFlightBody.cpp)

验证：UE 5.9 Editor 构建通过；DX12 烘焙 26 张图标，独立进程重读 57 个资产包并检查原目录引用。正式 `L_BuildWorkshop` DX12 冒烟通过，截图中确认模型和部件栏图标可见。接入模型后，`BTB.Sim.Vehicle` 和 `BTB.Sim.Fracture` 两项通过。

CargoHold、CoinHold、TechnologyHold 是参考 HY-Sandbox `a07efb53` 中同名 Prefab 的项目自制资产。模型与材质在 `/Game/BTB/Art/Cargo`。仓体保留中心轴心、框条、底板与四面玻璃。大仓参考尺寸 192 cm，小仓为 96 cm。金币和科技小仓带容量刻度，分别使用金色和紫色。网格各约 216–264 个三角形，包含一层 UV 与 Frame、Glass、Markings 三个可编辑材质槽。碰撞与连接仍由部件目录维护。

可在 Static Mesh Editor 检查模型和替换材质，也可调整 [烘焙源码](../../Source/BuiltToBreak/Private/Build/Editor/BTBBakeCargoHoldArtCommandlet.cpp) 中的厘米尺寸重新生成。默认保留已存在的资产。需要重做时先备份并在 Editor 移除对应资产，再运行烘焙。命令接受 `-VerifyOnly`，独立读取槽位、材质引用和模型边界。

```powershell
& $editor $project -run=BTBBakeCargoHoldArt -unattended -nullrhi
& $editor $project -run=BTBBakeCargoHoldArt -VerifyOnly -unattended -nullrhi
```

2026-12-12 功能分类与迁移规则见 [当前美术目录](../Art-Gameplay-Organization.md)。
