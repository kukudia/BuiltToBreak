# 结构材质

排期 `416d7853`；行为依据固定基线 `a07efb53` 的 `BlockMaterialCatalog`、`BlockMaterial`、`BuildMaterialSelector`、`BlueprintBlockFactory` 与 `SiegeConstructionSettings`。正式入口为主菜单 → 工坊（建筑或基地目标）的材质下拉框，放置后的构型经自动保存、探索建筑库与攻城据点部署读取。

## 源行为与 UE 实现

四种材质按每立方格取值，单位与 Unity 资产一致：

| id | 名称 | 密度 kg/格 | 耐久/格 | 价格/格 |
|---|---|---:|---:|---:|
| metal | 金属 | 2.0 | 150 | 8 |
| wood | 木材 | 0.6 | 65 | 3 |
| stone | 石头 | 2.6 | 190 | 5 |
| glass | 玻璃 | 1.2 | 30 | 6 |

- 规则集中在 `BTBRuntime/Design/StructuralMaterials`：体积取实例缩放的三轴乘积，质量、耐久、价格按每格速率乘算；只有四种结构方块（`1x1x1`、`2x1x1`、`2x2x1`、`2x2x2`）接受材质。
- 构型块新增 `materialId`。缺省或空串表示旧档，继续使用部件表原有质量、耐久和每格价格；未知 id 或材质落在功能部件上时拒绝读档与放置，与 Unity 的 `BlockMaterial.Validate` 一致。
- 工坊保留 Unity 的「选择影响后续放置」：下拉框默认金属，放置时只对结构方块写入当前材质；Shift 拖轴复制沿用原块材质，撤销/重做按整块记录回放。
- 统计面板质量与耐久、装配质量、攻城替换价值都改用材质结算；旧档按 `BaseCoinsPerCell` 的每格价格回退。据点部署与探索建筑按材质铺面，玻璃不投影。
- 表现层按「网格 + 表面」分批：工坊与舰体在根 ISM 下挂带 `StructuralSurface` 标签的子 ISM，据点结构按网格/材质分组批处理，玻璃用半透明表面。铰接面板、仓库/存档、预览轮廓同样经 `AddStructuralInstance` 取面。
- 表面资源由 `BTBBakeStructuralMaterials` 命令行生成到 `/Game/BTB/Art/Structure/`，重复执行保留已有资产，只补齐缺失的实例化用途标记。

## 验证

UE 5.9 CL 60738873 在用户 checkout 的 Win64 Development Editor 构建通过。先运行烘焙命令行生成四份表面，再以 DX12 运行新增的 `BTB.Editor.StructuralMaterials`，1/1 通过。用例打开正式建筑工坊地图，从正式下拉框选玻璃并放置 2x2x2，验证：

- 下拉框四项且带每立方米价格提示；选择后控制器收到 `glass`。
- 自动保存并重读后块仍为玻璃，工坊统计质量 9.6 kg，玻璃 8 格价格 48、耐久 240。
- 旧档无 `materialId` 时保留部件表质量与每格价格；含功能的驾驶舱写入材质会被拒绝。
- Shift 复制带上玻璃，撤销移除、重做恢复。
- 四份表面都可加载，只有玻璃是半透明，且都具备 `InstancedStaticMeshes` 用途。

结果来自 `Saved/Logs/Chronology-StructuralMaterials.log` 的 `Test Completed. Result={Success}` 与进程退出码 0。

本轮发现并修复一个会在正式运行中静默降级的问题：首版烘焙生成的表面缺少实例化用途标记，日志报 `missing usage flag InstancedStaticMeshes`，实例批将回退默认材质。命令行现会就地补标记并重存，用例也断言该标记。

```powershell
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$up = (Resolve-Path BuiltToBreak.uproject).Path
& $editor $up -run=BTBBakeStructuralMaterials -unattended -nosplash -nullrhi '-log=BakeStructuralMaterials.log'
& $editor $up -dx12 -unattended '-ExecCmds=Automation RunTests BTB.Editor.StructuralMaterials' '-TestExit=Automation Test Queue Empty' '-log=Chronology-StructuralMaterials.log'
```

## 未验与差异

- 只做规则、入口与资产状态的验证，未做实际画面与键鼠对照：玻璃半透明在量产画质下的观感、四种表面的亮度一致性和大批玻璃的过绘制成本都未采样。
- Unity 的材质断裂碎片（`MaterialBreakEffect`、每种材质的 particle prefab）未移植；UE 现有断裂碎片继承模块材质，因此会有同色碎块，但没有专属粒子与活动预算。Unity 自身也把「动态断裂表现」列为待验。
- 工坊虚影保持统一的红/绿色块以表达可放置状态，未像 Unity 预览实体那样铺当前材质；选中材质以部件栏上方的下拉框提示。
- 尚未按材质限制的独立「轮廓预览」镜头、按材质统计的费用明细未实现；`3dce3209` 的材质热栏按时间线另排。
