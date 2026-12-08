# 实弹预测瞄准

Unity 固定基线 a07efb53，时序条目 e69fc0e5。游戏内实弹先求炮口和目标表面的相对速度，取最早正交会时间，并按实际世界路径限制寿命和距离。无解时维持直瞄，激光维持原有规则。

Win64 Development Editor 构建与 BTB.Combat.ProjectileLead 自动化通过。测试覆盖横向、接近、远离、继承炮口速度、超出寿命和世界路径超射程。日志见 Saved/Logs/ProjectileLead-DX12-2.log。

算法及测试独立提交。正式探索和攻城调用链已在当前 checkout 接入并通过编译，依赖该工作区里尚未提交的炮塔分轴与实弹实现。接线补丁可在这些依赖提交后单独检查。当前 checkout 已含补丁变更，正式入口运动目标命中待验。

BTB.Sim.ProjectileLeadIntegration 已在 DX12 自动化游戏世界通过，使用有横向刚体速度的目标验证实弹转向和激光直瞄。日志位于 Saved/Logs/ProjectileLeadIntegration-DX12-1.log。
