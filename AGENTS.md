# BuiltToBreak 项目约定

- Unity → UE 移植阶段于 2026-12-08 结项。后续按 UE 项目维护；[结项说明](Docs/Migration/README.md) 记录已知偏差和后续验收入口。
- 项目使用 UE 5.9.0 / CL 60738873。开发入口、源码流程与验证见 [UE 开发说明](DEVELOPMENT-UE.md)，提交、LFS 与资产命名遵循 [协作手册](Docs/BuiltToBreak-Collaboration-Standards.md)。
- 历史移植纲领、技术路线和阶段报告用于追溯，不作为日常任务的额外审批或全量验证门槛；当前流程见协作手册。
- 玩家保存和重建的载具或建筑数据叫构型（Design）。UE 脚本资产叫 UE Blueprint，使用 BP_。Unity 的旧构型文件、路径和源码符号按兼容输入处理。
- 涉及 Unity 兼容输入、历史行为对照或已登记迁移偏差时，更新 [ParityMatrix](Docs/Migration/ParityMatrix.csv) 对应 UEStatus；UE 独立新增功能不要求登记为移植任务。基准报告保留原始数据与复现命令。
- 新提交标题以 Summary: 开头。
