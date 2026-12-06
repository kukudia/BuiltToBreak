# 工坊部件素材

将 Synty Polygon Sci-Fi Space 导入 `/Game/PolygonSciFiSpace` 后，在项目根目录构建 `BuiltToBreakEditor`，再运行：

```powershell
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$project = (Resolve-Path .\BuiltToBreak.uproject).Path
& $editor $project -run=BTBBakePartArt -AllowCommandletRendering -unattended -d3d12 -RenderOffscreen -RebakeHoverIcons
& $editor $project -run=BTBBakePartArt -AllowCommandletRendering -unattended -d3d12 -RenderOffscreen -PreviewHoverNozzle
& $editor $project -run=BTBBakePartArt -VerifyOnly -unattended -nullrhi
```

- `/Game/BTB/Art/Parts`：16 个 Unity prefab 对应的主网格。只有骨骼网格版本的模型以原始静止姿态转成静态网格。
- `/Game/BTB/Art/PolygonSciFiSpace`：网格、材质和贴图的本地副本。原素材保留；验证模式检查产物是否仍依赖原素材包。
- `/Game/BTB/Art/Workshop`：目录内 26 种部件的 128×128 图标。基础方块按网格尺寸烘焙。追加 `-RebakeIcons` 可覆盖图标，已有网格会保留。

已有工作区可重新运行上面的烘焙命令修复实例材质。工具会把 InstancedStaticMeshes 用途保存到项目内的材质副本，并刷新图标。验证模式会核对材质图、贴图引用、用途标记和 16 个模型的材质槽。

商业素材及派生资产保存在本地。公开仓库跟踪接入代码和烘焙工具。没有本地资产时，模型回退到原有方块，目录仅显示名称。

推进器沿用 Synty 素材包原有 UV、材质和骨架。两种 Hover 共用一个通风口网格，素材的 +Y 开口旋到部件局部 -Z，小件 1 格、大件 2 格，比例为 1:2。喷焰锚和工坊图标使用同一个网格变换；`-PreviewHoverNozzle` 从装配后的模型下方取景并输出 `Saved/HoverNozzle.png`。通用推进器保留底座根骨和喷口子骨。导入模型排气口沿 −Y，运行时将喷口子骨校准到推力坐标系，喷焰锚取自两侧实际开口。碰撞、连接点与构型格式由原有目录和 Chaos 船体维护。运行调试可在载具组件树查看 Poseable Mesh，重做素材时通过上面的命令重新复制与烘焙。

`Config/DesignParts.json` 中的 Unity prefab 路径 → [烘焙映射和保存](../../Source/BuiltToBreak/Private/Build/Editor/BTBBakePartArtCommandlet.cpp) → [部件资产解析及实例化](../../Source/BuiltToBreak/Private/Build/PartArt.cpp) → [工坊模型](../../Source/BuiltToBreak/Private/Build/BTBBuildStage.cpp)、[部件栏](../../Source/BuiltToBreak/Private/UI/BTBBuildWidget.cpp)或[载具及碎片](../../Source/BuiltToBreak/Private/Sim/Presentation/VehicleVisuals.cpp)。

模型在 UE 网格内按比例适配。场景中的构型预览也使用主网格。Unity prefab 的子网格组合、局部轴和安装偏移没有逐件复刻；基地结构和机器人本体仍沿用现有显示。炮塔烘焙也保留三款骨骼网格及其依赖，供战斗中的横转、俯仰和炮口定位使用。[K01 验证记录](Results/2026-12-05-chronology.md)

验证：UE 5.9 Editor 构建通过；DX12 烘焙 26 张图标，独立进程重读 57 个资产包并检查原目录引用。正式 `L_BuildWorkshop` DX12 冒烟通过，截图中确认模型和部件栏图标可见。接入模型后，`BTB.Sim.Vehicle` 和 `BTB.Sim.Fracture` 两项通过。
