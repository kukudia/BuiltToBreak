# 材质热栏

排期 `3dce3209`；行为依据固定基线 `a07efb53` 的 `BuildHotbar`、`BuildHotbarSlot`、`BuildHotbarCatalog` 与 `BuildPalette`。正式入口为主菜单 → 工坊 → 底部八格快捷栏。

## 源行为与 UE 现状

源实现把八格快捷栏存成带版本的偏好 JSON：每格是 `{resourcePath, materialId}`，默认槽来自目录；数字键选择、Shift + 数字钉入当前部件与当前材质、右键清空、格间拖动换位、从部件栏拖入时按当前材质写入；选择时先设置材质再设置部件；格子标签显示部件名与材质，详情行显示当前部件与材质算出的耐久／质量／价格。

UE 已有八格热栏、数字键与 Shift + 数字、`GConfig` 持久化和按部件高亮，但只存部件 ID。本轮补齐材质部分：

- 每格存 `part|material`，旧值（仅部件 ID）按无材质读入。
- 钉入时只对四种结构方块记录当前材质；固定功能模块只存部件 ID，与源 `Assign` 一致。
- 选择时先切换部件再回填材质，材质经既有 `StructuralMaterial` 意图写入，下拉框在刷新时同步。
- 载入或刷新时丢弃已不存在的部件、失效材质、以及落在固定模块上的材质，并回写配置，对应源 `Valid` 的清理。
- 标签显示 `序号  部件名 · 材质`，高亮要求部件与材质同时匹配（结构方块）。

## 验证

UE 5.9 CL 60738873 在用户 checkout 的 Win64 Development Editor 构建通过。DX12 PIE 运行新增的 `BTB.Editor.HotbarMaterials`，1/1 通过。用例从正式建筑工坊进入：

- 选 2x2x2 与玻璃后钉入第 4 格，配置写入 `部件ID|glass`。
- 把工坊切到驾驶舱与木材后选择该格，部件与材质都回到 2x2x2 与玻璃。
- 以驾驶舱 + 木材钉入同一格时只存部件 ID，不携带材质。
- 用例结束前恢复该格的原始用户配置。

结果来自 `Saved/Logs/Chronology-HotbarMaterials.log` 的 `Test Completed. Result={Success}` 与进程退出码 0。

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' (Resolve-Path BuiltToBreak.uproject).Path -dx12 -unattended '-ExecCmds=Automation RunTests BTB.Editor.HotbarMaterials' '-TestExit=Automation Test Queue Empty' '-log=Chronology-HotbarMaterials.log'
```

补齐：统计面板新增当前待放部件的详情行，结构方块显示 `名称 · 材质  HP／MASS／COINS`（按体积与材质速率算），固定模块显示 `MODULE MATERIAL FIXED`，与源快捷栏的详情行同义；源把它放在热栏下方，UE 放在统计面板，位置不同但信息一致。

## 未验与差异

- 右键清空、格间指针拖动换位、从部件栏拖入填格未移植。UE 的库行是 `UBTBBuildEntryButton`，只有左键事件；做指针拖动需要自绘可接收右键与拖放的格子控件，本轮未动，条目保持部分完成。
- 没有源里的拖动预览图标；详情行的位置与排版与源不同（统计面板 vs 热栏下方），未做画面对照。
- 未做实际鼠标与画面核对：格子两行文本、材质后缀在小窗口下的截断，以及数字键在文本输入或暂停面板打开时的互斥只按既有输入路由推断。
- 存档校验在运行时按当前目录执行，未测试目录缩减后的旧配置升级画面；配置键仍为 `BTB.WorkshopHotbar`，与源 `HY.BuildHotbar.v1` 不互通（UE 与 Unity 各自保存）。
