# BuiltToBreak 项目约定

- 项目使用 UE 5.9.0 正式版 / CL 61469031。开发入口、源码流程与验证见 [UE 开发说明](DEVELOPMENT-UE.md)，提交、LFS 与资产命名遵循 [协作手册](Docs/BuiltToBreak-Collaboration-Standards.md)。
- 玩家保存和重建的数据统一叫 Design，中文界面也保留 Design。UE 脚本资产叫 UE Blueprint，使用 BP_。
- 新提交标题以 Summary: 开头。
- 游戏 UI 遵循 [界面审查与工坊交互](DEVELOPMENT-UE.md#界面审查与工坊交互)。先看真实构型与场景，再调整层次与反馈；用 UE 离屏截图和 PIE 检查，当前不依赖 MCP。

## Design 与发布验收

实际故障样本、验收命令和语言表维护步骤见 [V3 复盘](Docs/DemoV3-Foundation.md)。

- 新增 Design 类型先对照工坊、菜单、部署、流送和碎片各消费入口。用同一 Part ID 解析目录定义；可见模型走 PartArt::LoadMesh / FitMesh。建筑调用 AddDesignModule，AddModule 只用于显式程序几何。保留网格碰撞、索引、材质槽及支撑规则；检查损毁、修复、卸载重载后模型和位置。用非方块部件对照真实批次，不能只数实例。
- 随包载具逐份跑 BTB.Editor.DemoFleet。检查真实 Connector 图、满载工作状态、发电与输电覆盖、姿态和实际移动；几何相邻、装得下和最大推力不等于能飞。新增示例要纳入样本，保留正常样本和旧玩家存档。
- 界面翻译只在 /Game/BTB/Data/UI/DT_Localization 维护。Row Name 为稳定键，English 与 SimplifiedChinese 的位置参数须一致。不能翻译 ID、存档、输入名和路径。使用 Saved/Automation 下独立 UserDir 和 -RenderOffscreen 运行 BTB.Editor.LocalizationTable、BTB.Editor.BilingualMenu、BTB.Editor.SettingsTransaction，检查实际 PIE 日志和 Cook 后中英文菜单。
- 修复随包问题须从新打包目录验证。报告分开列出 Editor、PIE、打包和实际目视范围，不能用一个默认 Design 的烟测代替其他类型。
