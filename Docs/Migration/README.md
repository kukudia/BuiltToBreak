# UE 移植准备

当前基线以 HY-Sandbox 的 `a07efb538dd96963cad2bf084ca840326cdeeade` 为准。Unity 仍独立开发。升级参考版本时同步复查用例、构型和性能证据。

| 文件 | 用途 |
|---|---|
| [P0-Runbook.md](P0-Runbook.md) | 构建、引擎复现、P0 夹具参数和验证口径 |
| [ParityMatrix.csv](ParityMatrix.csv) | Unity 行为的源码、样本、验收点及 UE 迁移状态 |
| [DesignFormat.md](DesignFormat.md) | 构型命名、兼容字段、数据单位和两端导入验收 |
| [Fixtures/Finch.design.json](Fixtures/Finch.design.json) | 95 部件构型样本 |
| [AssetManifest.csv](AssetManifest.csv) | Finch 的 15 个部件引用、尺寸、直接网格来源和导入状态 |
| [DecisionLog.md](DecisionLog.md) | 本次落实的命名、基准与兼容决策 |
| [P1-Status.md](P1-Status.md) | P1 出口逐项证据、ParityMatrix 剩余项与阶段边界 |
| [P2-Status.md](P2-Status.md) | 当前可玩循环证据与 P2 出口差距 |

在 UE 仓库根目录运行 `node Tools/Migration/verify-finch.mjs`。提供 Unity 仓库路径可额外执行源提交比对。

基准实施、实际数据、资产清权和引擎导入结果按文件内的验收条件登记。阶段状态以实测记录为准。
