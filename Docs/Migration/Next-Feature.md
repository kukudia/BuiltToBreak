# 下一项：炮塔水平与俯仰分轴（K01）

- [ ] 移植 Unity `009498f5` 引入的炮塔分轴。以固定基线 `a07efb53` 中 `Assets/Scripts/Features/Combat/Turrets/Turret.cs` 和 `Assets/Resources/Blocks/Turret.prefab` 的实际绑定为准，核对各炮型的横转、俯仰和炮口。
- UE 已有炮塔索敌和射击路径；`ABTBVehicle::TryGetTurretWorldLocation` 目前从部件固定挂点取得位置。补齐可在编辑器配置的横转、俯仰和炮口，使现有目标选择能驱动炮塔姿态。保留现有冷却、伤害和供电规则，检查断裂后剩余炮塔的绑定。
- 验收：从正式入口进入攻城或探索，给同一炮塔提供变换水平角及高度的目标，检查横转与俯仰的相对转动和炮口朝向，再检查目标失效及炮塔被毁后的表现。更新 K01 的 `UEStatus`。

本轮工坊素材接入见 [PartArt.md](PartArt.md)。同款炮塔主模型已可作为外观加载；独立转轴与炮口仍按上述 K01 验收。
