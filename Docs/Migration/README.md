# Unity → UE 移植已完成

**2026-12-08：移植阶段结项，BuiltToBreak 转入 UE 日常开发。** 本次关闭固定 Unity 基线 a07efb538dd96963cad2bf084ca840326cdeeade 的专项移植工作。工坊、探索回收和 Meridian 守波从 UE 正式菜单进入。后续缺陷及新增需求走 UE 的常规开发流程。

逐项证据继续以 [ParityMatrix](ParityMatrix.csv) 为准。结项没有改变单项实测结果：[剩余验收审计](Results/2026-12-07-residual-audit.md)、[内部试玩记录](Results/2026-12-08-internal-playtest.md) 和 [驾驶舱爆炸差异](Results/2026-12-08-cockpit-blast.md) 继续记录 Unity 对照、实际键鼠、发行性能和已知偏差。

- 规则适用范围：旧移植纲领、技术路线和阶段报告保留历史语义，不自动作为新增 UE 功能的审批、双引擎同步或全量验证门槛。当前要求见 [协作手册](../BuiltToBreak-Collaboration-Standards.md)。ParityMatrix 用于兼容、历史对照和已登记偏差，不是所有 UE 任务的登记前提。
- 日常开发与验证：[UE 开发说明](../../DEVELOPMENT-UE.md)、[部件目录制作](PartCatalogAuthoring.md)、[构型兼容](DesignFormat.md)、[探索场景](Exploration.md)、[回归工具](Tools.md)。
- 保留在仓库：正式地图、构型与场景样本、构型导入、编辑工具、历史验收证据及仍在运行的性能与自动化回归。
- 本机归档：旧灰盒台架、一次性部件迁移代码及数据、旧移植流程和生成日志已移到 Content/MigrationBackups。目录不参与 Git 或 Cook；每批附原路径、SHA-256 和清理前提交，便于恢复。
