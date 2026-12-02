# BuiltToBreak 项目约定

- 项目目标为 UE 5.9 Preview 2。当前本机安装标识是 5.9.0 / CL 60738873。引擎关联、构建和 P0 采样步骤见 [P0 运行说明](Docs/Migration/P0-Runbook.md)。
- 架构与阶段门槛见 [迁移纲领](Docs/BuiltToBreak-UE-Migration-Charter.md) 和 [技术路线](Docs/BuiltToBreak-UE-Technical-Route.md)。提交、LFS 与资产命名遵循 [协作手册](Docs/BuiltToBreak-Collaboration-Standards.md)。
- 玩家保存和重建的载具或建筑数据叫构型（Design）。UE 脚本资产叫 UE Blueprint，使用 `BP_`。Unity 的旧构型文件、路径和源码符号按兼容输入处理。
- 可运行的移植准备入口见 [Docs/Migration](Docs/Migration/README.md)。玩法迁移更新对应的 ParityMatrix 行，基准报告按阶段口径保存原始数据与可复现命令。
