# Meridian 机库与核心材质

用于 1280×720 DX12 攻城总览。以青蓝色区分机库壳体与舱门，以橙色标记中央核心正上方的甲板。灰色结构和停机坪保留明暗层次。参考布局是 HY-Sandbox 固定基线的 Meridian Airworks。

五个 UE 原创材质使用常量底色、粗糙度与金属度。没有贴图采样、额外网格、碰撞体或光源。机库门的运动、模块尺寸、核心锚点及净空沿用原关卡。材质位于 `Content/BTB/Maps/Materials`，可从材质编辑器直接调整。生成源码为 `Source/BuiltToBreak/Private/Siege/Editor/MeridianEnvironment.cpp`。

```powershell
& 'D:/Epic Installs/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' (Resolve-Path BuiltToBreak.uproject) -run=BTBBakeMeridian -UpdateFinishes -unattended -nullrhi -nosplash
```

烘焙默认只填没有覆盖项的材质槽。核心上方的甲板材质也可从本工具生成的结构材质更新为橙色。连续执行第二次报告 0 个槽发生变化并保留地图 SHA-256。DX12 LiveCombat 画面已复核青蓝机库和橙色核心定位，首波交火与返航仍通过。没有引用外部美术文件。
