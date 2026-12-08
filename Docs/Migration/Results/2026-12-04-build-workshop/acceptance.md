# BuildWorkshop 复验

Unity 对照基线为 `a07efb538dd96963cad2bf084ca840326cdeeade`。核对 `Assets/Scenes/Build.unity` 的序列化值，以及 `InputManager`、`CameraController`、`BuildManager`、`BuildHotbar`、`MainUIButtons`、`SaveManager` 和 `WorkshopNavigation` 的实际调用。

原始 Editor 日志 `Saved/Logs/BuiltToBreak.log` 显示 01:26 的 PIE 确实创建了 `UEDPIE_0_L_BuildWorkshop`。其前出现了 `BTBBuildStage` 导出对象无法加载的警告，随后生效类为 `BTBPlayableGameMode`。之前的 `workshop-smoke.log` 来自 `BuiltToBreakBuild/BuiltToBreak.uproject`，其中同名地图正常用了工坊 GameMode。两个目录的模块二进制大小和构建时间不同。重建当前 checkout 的 Editor，保留地图的 World Settings，并为正常菜单 travel 指定工坊 GameMode。

旧实现用 Ctrl/Space 升降、数字键切构型类型、Tab 循环工具和一开始就展开的存档栏。烟测直接调用会话函数并检查目标文本，未覆盖相关交互。原版右键从空白建造区按住 0.18 秒进入自由飞行，WASD 或方向键平移，Q/E 沿镜头局部轴升降，Shift 加速。编辑时数字键取用八格热栏，Shift+数字绑定。原版编辑自动保存，Escape 弹暂停菜单。本轮据此调整控制器和 HUD，构型目录仍按四种类型分开。

库里的 **IMPORT UNITY SAVES** 从本机 HY-Sandbox 的四类目录读取 JSON。重名保留 UE 文件，无法识别的构型记入结果和日志。导入复制原文件到 `Saved/BTB/Workshop`，后续编辑写 UE 格式，并保留原有部件 ID 和未解释的构型、部件字段。Unity 原始目录只读。导入前无需改名或移动原文件。

工坊仍采用 UE 原生绘制的临时界面。Unity 部件图片与材质热栏、轴拖拽、自动朝向、完整构型选择与预览、地基/outpost 编辑与运行行为仍有差异。完整 Unity 场景画面、鼠标手感和所有旧档逐个重读未验收。参见 [移植 Agent 工作约定](https://github.com/kukudia/BuiltToBreak/blob/b1086b8581e2d1bda193527cb41615eceb72f63b/Docs/Migration/Migration-Agent.md)。

在 `D:/git_projects/UE/BuiltToBreak` 使用 UE CL 60738873 执行：

```powershell
./Tools/CI/verify.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine'
./Tools/Migration/run-build-workshop.ps1 -Engine 'D:/Epic Installs/UE_5.9/Engine' -SkipBuild -Render
```

Editor 构建成功、57/57 自动化通过。直接打开保存的地图和主菜单按钮两条 PIE 路径均实例化 `BTBBuildGameMode` 并显示工坊 HUD；旧档夹具验证导入、移动自动保存、重读和重名保护。DX12 烟测四类目标、Ghost、存读和截图通过。原始日志为本地 `Saved/Logs/CI-253578d7-dd5f-4337-9f74-c133f61c576d.log`、`Saved/Logs/BuildWorkshop-bdd6fb93-60fe-4087-b7ca-7066611f26c0.log`；结构化结果见 [workshop-smoke-acceptance.json](workshop-smoke-acceptance.json)。

原分支的 13 个未推送提交（攻城、探索、回收、天气、M9 和性能门槛）纳入了本次全套 Editor 自动化；此前的长稳和性能采样没有重跑，也没有做逐项人工玩法签收。
