# 部件诊断图标

五张 PNG 来自 HY-Sandbox 提交 `a07efb538dd96963cad2bf084ca840326cdeeade` 的 `Assets/Art/Icons/Status`，字节与该提交一致。移植源图保存在 `ArtSource/UI/Status`。未单独核验图标的许可证。

在 UE Content Browser 打开 `/Game/BTB/UI/Status/DA_PartStatusIcons` 可编辑五种状态对应的 Texture2D。纹理使用 RGBA8 和 UI 纹理组，PNG 的透明度保留。Canvas 在某种纹理缺失时显示对应的简短文字。

可用 UE 5.9 的 `UnrealEditor-Cmd.exe <BuiltToBreak.uproject> -run=BTBImportPartStatusIcons -unattended -nullrhi` 补齐缺失资产。工具保留当前纹理和手工映射。需要以更新后的 PNG 覆盖已有纹理时，在 Texture Editor 对该资产执行 Reimport。

`DrawDiagnosticPartStatus` 读取 Vehicle 的状态，`DrawStructurePartStatus` 读取 Building 和 Base 的状态。两者共用 `DrawPartStatusAt` 投影、遮挡和绘制 `DA_PartStatusIcons`。在 F2 打开对应类别后，结构会显示受损模块及失去全部原有 Connector 的存活模块。Siege 基地维修舱请求工作时，按实际分配的电力显示失电或供电不足。脱落碎片会退出诊断。
