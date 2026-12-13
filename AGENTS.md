# BuiltToBreak 项目约定

- 项目使用 UE 5.9.0 正式版 / CL 61469031。开发入口、源码流程与验证见 [UE 开发说明](DEVELOPMENT-UE.md)，提交、LFS 与资产命名遵循 [协作手册](Docs/BuiltToBreak-Collaboration-Standards.md)。
- 玩家保存和重建的载具或建筑数据叫构型（Design）。UE 脚本资产叫 UE Blueprint，使用 BP_。
- 新提交标题以 Summary: 开头。
- 游戏 UI 遵循 [界面审查与工坊交互](DEVELOPMENT-UE.md#界面审查与工坊交互)。先看真实构型与场景，再调整层次与反馈；用 UE 离屏截图和 PIE 检查，当前不依赖 MCP。
