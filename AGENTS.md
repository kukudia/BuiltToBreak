# BuiltToBreak 项目约定

- 项目目标为 UE 5.9 Preview 2。当前本机安装标识是 5.9.0 / CL 60738873。引擎关联、构建和 P0 采样步骤见 [P0 运行说明](Docs/Migration/P0-Runbook.md)。
- 架构与阶段门槛见 [迁移纲领](Docs/BuiltToBreak-UE-Migration-Charter.md) 和 [技术路线](Docs/BuiltToBreak-UE-Technical-Route.md)。提交、LFS 与资产命名遵循 [协作手册](Docs/BuiltToBreak-Collaboration-Standards.md)。
- 玩家保存和重建的载具或建筑数据叫构型（Design）。UE 脚本资产叫 UE Blueprint，使用 `BP_`。Unity 的旧构型文件、路径和源码符号按兼容输入处理。
- 可运行的移植准备入口见 [Docs/Migration](Docs/Migration/README.md)。玩法任务交付前须更新对应 ParityMatrix 行的 `UEStatus`，未更新视为未完成。基准报告保存原始数据与可复现命令。
- 接手 Unity → UE 玩法移植或验收时，先读并执行 [移植 Agent 工作约定](Docs/Migration/Migration-Agent.md)。保留 Unity 场景实配与玩家可见行为，验收使用用户将打开的 UE checkout 和正式入口。
- 玩法移植按 [HY-Sandbox 主线功能顺序](Docs/Migration/Feature-Chronology.md) 选项，跳过纯调优与修复提交，从最早可推进的未闭环功能开始。
- 新提交的标题以 `Summary: ` 开头。主分支的合入条件包括 `UE build and tests` 通过，见[协作手册](Docs/BuiltToBreak-Collaboration-Standards.md)。
