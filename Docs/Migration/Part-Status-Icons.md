# 部件诊断图标

五张 PNG 来自 HY-Sandbox 提交 `a07efb538dd96963cad2bf084ca840326cdeeade` 的 `Assets/Art/Icons/Status`，字节与该提交一致。移植源图保存在 `ArtSource/UI/Status`。未单独核验图标的许可证。

在 UE Content Browser 打开 `/Game/BTB/UI/Status/DA_PartStatusIcons` 可编辑五种状态对应的 Texture2D。纹理使用 RGBA8 和 UI 纹理组，PNG 的透明度保留。Canvas 在某种纹理缺失时显示对应的简短文字。

可用 UE 5.9 的 `UnrealEditor-Cmd.exe <BuiltToBreak.uproject> -run=BTBImportPartStatusIcons -unattended -nullrhi` 补齐缺失资产。工具保留当前纹理和手工映射。需要以更新后的 PNG 覆盖已有纹理时，在 Texture Editor 对该资产执行 Reimport。

`ABTBSiegeHUD::DrawDiagnosticOverlays` → `DrawDiagnosticPartStatus` → `DA_PartStatusIcons` → Canvas。只绘制通过阵营和遮挡筛选的在舰部件。普通待机负载没有失电图标。已脱离舰体的碎片不再显示诊断。
