# BuiltToBreak 项目约定

- Unity → UE 移植阶段于 2026-12-08 结项。后续按 UE 项目维护；[结项说明](Docs/Migration/README.md) 记录已知偏差和后续验收入口。
- 项目使用 UE 5.9.0 / CL 60738873。开发入口、源码流程与验证见 [UE 开发说明](DEVELOPMENT-UE.md)，提交、LFS 与资产命名遵循 [协作手册](Docs/BuiltToBreak-Collaboration-Standards.md)。
- 玩家保存和重建的载具或建筑数据叫构型（Design）。UE 脚本资产叫 UE Blueprint，使用 BP_。Unity 的旧构型文件、路径和源码符号按兼容输入处理。
- 影响已移植行为时，更新 [ParityMatrix](Docs/Migration/ParityMatrix.csv) 对应 UEStatus，记录实际验证范围。基准报告保留原始数据与复现命令。
- 新提交标题以 Summary: 开头。主分支通过 PR 合入，须通过 UE build and tests 检查。
