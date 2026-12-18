# 2026-12-16 UI 视觉整理

在 1280×720 下检查主菜单、设置、暂停和工坊，并保持界面层次、状态辨识与点击热区不变。

## 改动

- 共用样式增加 `SurfaceColor`、`OutlineColor`、`OnAccentColor`、`CornerRadius`，以及主按钮、设置页签、卡片和行背景画刷；主菜单、设置、暂停和工坊共用同一组圆角与描边。
- 主菜单在选择器与出击区各放一张半透明卡片，主菜单模式和出击按钮保持原有选中/悬停反馈，主操作改为强调色实心底。品牌标题下增加细分隔线。
- 设置页增加背景虚化与居中的圆角卡片；分类页签有持久选中底色，设置行有轻底色，应用/保存按钮为主操作。表单行高度继续同时容纳 Display 的三项。
- 暂停页使用同一张卡片和主按钮 Resume；全屏遮罩仍拦住世界点击。工坊顶部标题禁止换行，避免 1280×720 下“建造工坊”折成两行。

## 截图

![主菜单](MainMenu-1280x720.png)

![主菜单中文](MainMenu-zh-1280x720.png)

![攻城选择](SiegeMenu-1280x720.png)

![设置](Settings-1280x720.png)

![暂停](Pause-1280x720.png)

![工坊](Workshop-1280x720.png)

## 验证

- Editor：`Build.bat BuiltToBreakEditor Win64 Development` 成功；`BuiltToBreak Win64 Development` 也构建成功。
- 离屏截图：UE 5.9.0 CL 61469031 Editor `-game` 在 1280×720 下生成 Menu、Menu(zh)、SiegeMenu 和 Settings；暂停图由真实探索窗口发送 Esc 后截取。
- 工坊：`BTBBuildSmoke` 开启渲染与截图，`passed=true`、`uiVerified=true`，截图见 `Workshop-1280x720.png`。
- 自动化通过：`BTB.UI.CombatHudState`、`BTB.UI.HudPointer`（首次悬停断言失败，隔离重跑通过）、`BTB.UI.HudViewModel`、`BTB.UI.MenuLibraryPointer`、`BTB.UI.MenuPreviewFit`、`BTB.UI.ScreenStack`、`BTB.UI.WaveClear`、`BTB.Editor.BilingualMenu`、`BTB.Editor.PauseMenu`、`BTB.Editor.SettingsTransaction`、`BTB.Editor.WorkshopEntry`、`BTB.Editor.WorkshopLoadOrbit`。
- 打包目录：用本次构建的 `BuiltToBreak.exe` 运行现有 `Builds/Windows` 内容，重新截取 Menu 与 Settings，与 Editor 画面一致；未重新执行完整 BuildCookRun。
