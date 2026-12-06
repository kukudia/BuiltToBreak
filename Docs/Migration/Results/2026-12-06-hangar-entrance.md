# 机库开口方向编辑

源提交 `d7fb4a29` 在固定基线中把机库开口从固定前门扩展为前门／顶门两向：`BlockData.hangarEntrance` 随保存、复制和撤销重做生效，工坊尺寸面板增加 DOOR 按钮，`SiegeReturnFlight.BuildRoofRoute` 按顶门垂直进出。此前 UE 已有数据层和运行时的一半，缺的是让玩家改开口方向的入口。

## 已有部分

- `BTB::Siege::EHangarEntrance` 与 `FDesignPart::HangarEntrance` 已能按 `hangarEntrance` 字段读写（[DesignStore.cpp](../../../Source/BTBRuntime/Private/Design/DesignStore.cpp)）。
- `FBuildSession::ResizeHangar` 保留入口值，`BTBHangarResizeTest` 已覆盖屋顶机库扩高后入口不变。
- `ABTBSiegeHangar` 按 `bRoofEntrance` 生成前墙／顶面开口和门板位姿；攻城阶段按构型的 `Entrance` 设置该值，`GetServiceWaypoint` 和 `AdvanceHangarFlight` 区分顶门直上与偏轴返航。

## 本轮补齐

| 缺口 | 实现 |
|---|---|
| 工坊不能改开口方向 | `FBuildSession::SetHangarEntrance` 只接受机库块和 Front／Roof，把改前／改后完整块压入同一撤销栈；相同方向拒绝以免产生空动作 |
| 无工坊命令与自动保存 | `FBuildWorkshop::ToggleSelectedHangarEntrance` 切到相反方向，`UpdateStats`、`Autosave`、状态文本与 `Resized` 广播，与尺寸编辑一致 |
| 无 UI 入口 | `HangarResizePanel` 增加 `HangarDoorButton`，标签随选中机库显示 `DOOR: FRONT`／`DOOR: ROOF`；点击发 `HangarDoor` intent，玩家控制器只转发到工坊 |
| 无回归证据 | `BTB.Editor.HangarResize` 夹具在缩放、写盘、撤销重做后点 DOOR，断言选中块变前门、落盘字段为前门、撤销回顶门、重做回前门 |

数据路径不变：`ExportDesign` 把 `FPlacedBlock::HangarEntrance` 写入构型，基地校验与攻城机库生成继续读同一字段。工坊只改设计数据，不重建关卡里的机库 Actor；部署后仍由 `ABTBSiegeHangar::GetPlacement` 使用新开口。

## 验证

Win64 Development Editor 增量构建成功（17 个动作，含 `BuildGrid.cpp`、`BuildWorkshop.cpp`、`BTBBuildWidget.cpp`、`BTBHangarResizeTest.cpp`）。

```powershell
$editor = 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
& $editor (Resolve-Path BuiltToBreak.uproject).Path -unattended -nosplash -nosound -d3d12 -windowed `
  -ResX=1280 -ResY=720 -ForceRes `
  '-ExecCmds="Automation RunTests BTB.Editor.HangarResize"' `
  '-TestExit="Automation Test Queue Empty"' -abslog=Saved/Logs/HangarEntrance-DX12.log
```

`BTB.Editor.HangarResize` 1/1 通过（`Test Completed. Result={Success}`，见 `Saved/Logs/HangarEntrance-DX12.log`）。该夹具用 DX12 PIE 打开正式工坊地图，经真实按钮委托走 `HangarResize`／`HangarDoor` intent，不是直接调核心方法。

## 剩余

- 实际鼠标点选 DOOR 按钮与画面对照未做：自动化广播的是按钮自己的点击委托。
- 工坊里机库仍是结构块实例，开口方向只体现在面板标签；前置壳体和门板要在攻城部署后看，源工坊的顶门标记画面未对照。
- `58d539b5`／`d7fb4a29` 的前门接触、完整出库交接、屋顶泊位运行和失电处置仍按 [受供电返航](2026-12-06-powered-recovery.md) 的待验项保留；本轮不重复测试已写好的导引代码。
