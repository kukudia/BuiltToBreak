# Built to Break · 生而为碎

![Unreal Engine 5.9](https://img.shields.io/badge/Unreal%20Engine-5.9.0-0E1128?logo=unrealengine&logoColor=white)
![Windows Win64](https://img.shields.io/badge/Platform-Windows%20%7C%20Win64-0078D4?logo=windows&logoColor=white)
![C++ and Blueprint](https://img.shields.io/badge/Language-C%2B%2B%20%7C%20Blueprint-00599C)
![Demo V4](https://img.shields.io/badge/Status-Demo%20V4-0A7F8F)

> 用模块化方块拼出舰船、建筑和基地，在探索中检验它们，在攻城战里守住防线。

![Built to Break 主菜单](Docs/Media/MainMenu.png)

*开发版主菜单：选择建造工坊、探索或攻城模式，并在右侧预览出战 Design。*

Built to Break 是一款以**模块化方块建造**为核心的太空舰船与据点攻防游戏。玩家在建造工坊里拼装舰船、建筑和基地，把作品保存为 **Design**，再带着它们探索群岛、面对守军与气象威胁，或在 Meridian 攻城模式中部署舰队、保卫基地。

项目早期以 Unity 原型验证玩法，现已迁移到 **Unreal Engine 5.9**，并继续在 UE 中迭代。本仓库是当前主线源码、资产、文档和验证工具的入口。

> **第一次参与？** 请先阅读 [新成员协作指南](Docs/BuiltToBreak-Onboarding.md)。里面从 Git / Git LFS 安装、GitHub Desktop 克隆、提交与推送、可选 PR、UE 编辑器偏好与插件、Unreal MCP，到冲突处理和 AI 辅助排错都有逐步说明。

## 目前可以做什么

- **建造工坊**：用方块、连接点、供电、推进器、炮塔、机库、维修和回收机器人等部件拼装舰船、敌方单位、建筑和基地。设计以 **Design** 保存，可读取、复制和复用，示例位于 `Content/Demo/`。
- **探索模式**：驾驶自己的舰船探索群岛和前哨，进行交火、打捞、货运与建筑损毁处理；供电、损毁、修复和回收会随舰船与据点一起发生。
- **Meridian 攻城**：在 Meridian 基地部署防守舰，通过机库补充舰队，保护核心并迎击成波进攻的敌舰。
- **共用系统**：供电网络、结构连接与断裂、推进和飞行、战斗伤害、打捞与货舱、维修/回收机器人、天气、特效、HUD 以及中英文界面。

> **术语说明**：本项目的 **Design** 指玩家保存或重建的舰船、建筑、基地构型，中文界面同样保留 Design。**UE Blueprint**（`BP_`）是 Unreal Engine 的脚本资产，两者不是同一个概念。

## 开发画面

> 以下画面来自开发中的 V3 / V4 构建。部分模型、材质、界面和美术仍为灰盒或临时素材，会随着开发继续替换。

| 探索 | 攻城 |
|:---:|:---:|
| ![探索模式：驾驶舰船、攻击据点并回收物资](Docs/Media/Exploration.png) | ![Meridian 攻城：选择防守基地并部署舰队](Docs/Media/Siege.png) |
| 驾驶 Design，在据点附近交火并回收资源 | 选择防守基地，部署舰队迎击进攻波次 |

## 开发状态

| 项目 | 当前状态 |
|---|---|
| 主线版本 | 试玩版 V4，持续迭代中 |
| 引擎 | Unreal Engine 5.9.0 正式版，CL 61469031 |
| 平台 | Windows / Win64 |
| 游戏入口 | 主菜单可进入建造工坊、探索和 Meridian 攻城 |
| 界面语言 | English / 简体中文 |
| 美术 | 部分正式资源已接入，仍有灰盒与临时素材 |
| 验证 | 本地 Editor、PIE 与自动化入口；当前不依赖云端 CI |

## 技术栈

| 类型 | 说明 |
|---|---|
| 引擎 | Unreal Engine 5.9.0 |
| 语言 | C++、Blueprint、Data Asset、DataTable |
| 核心模块 | `BTBRuntime`、`BTBAudio`、`BuiltToBreak` |
| 仿真与物理 | Chaos 物理、固定步仿真、供电网络、结构连通与断裂 |
| 表现 | Niagara、实例化静态网格、UMG / Slate |
| 版本管理 | Git + Git LFS |

项目同时使用可编辑的 Data Asset、DataTable 和 `BP_` 资产，玩法参数与内容尽量留在编辑器中维护，而不是写死在代码里。详细入口见 [UE 开发说明](DEVELOPMENT-UE.md)。

## 快速开始

### 环境

- Windows / Win64
- Unreal Engine **5.9.0 正式版**（CL 61469031）
- Visual Studio（安装 C++ 与游戏开发相关的工作负载）
- Git LFS

### 获取并打开

```bash
git lfs install
git clone https://github.com/kukudia/BuiltToBreak.git
cd BuiltToBreak
git lfs pull
```

然后打开 [BuiltToBreak.uproject](BuiltToBreak.uproject)，首次打开时 UE 可能会重新编译缺失的模块。使用 GitHub Desktop、Visual Studio 配置、LFS 检查、分支和 PR 的完整流程，请看 [新成员协作指南](Docs/BuiltToBreak-Onboarding.md)。

> 仓库中的 `.uasset`、`.umap` 等资产通过 **Git LFS** 管理。请使用 `git clone` 或 GitHub Desktop 获取，不要下载源码 ZIP 代替克隆，也不要通过网页直接上传 UE 资产。

## 工程结构

| 路径 | 内容 |
|---|---|
| `Source/` | C++ 源码、编辑器工具和测试 |
| `Content/` | UE 资产、地图、配置、数据表；示例设计在 `Content/Demo/` |
| `Docs/` | 开发说明、协作规范、验收记录、世界观和 README 图片 |
| `ArtSource/` | 美术源文件 |
| `Tools/` | 验证脚本、自动化入口和 Git hooks |
| `Config/` | 工程共享配置 |

`Binaries/`、`Intermediate/`、`Saved/`、`DerivedDataCache/`、`.vs/` 等是本机生成目录，不纳入版本管理。仓库也出于许可和本地资产管理考虑排除了部分第三方/商业美术资源，具体以 [.gitignore](.gitignore) 为准。

## 文档

| 文档 | 用途 |
|---|---|
| [新成员协作指南](Docs/BuiltToBreak-Onboarding.md) | Git / Git LFS 安装、GitHub Desktop 使用、克隆、提交与推送、分支/PR（可选）、UE 编辑器偏好与插件、Unreal MCP、AI 辅助排错 |
| [游戏控制与操作](Docs/Gameplay/Controls-and-Operations.md) | 主菜单、建造工坊、探索、Meridian 攻城和飞行试炼的默认键鼠操作 |
| [UE 开发说明](DEVELOPMENT-UE.md) | 当前玩法与系统、工坊、探索、攻城和验证入口 |
| [协作与规范手册](Docs/BuiltToBreak-Collaboration-Standards.md) | 提交、分支、LFS、资产、命名、验证和交付规范 |
| [构型数据格式](Docs/Migration/DesignFormat.md) | Design 的读取、保存和交换格式 |
| [按功能维护美术资产](Docs/Art-Gameplay-Organization.md) | 美术目录、资产命名与制作验证 |
| [试玩版 V3 故障复盘](Docs/DemoV3-Foundation.md) | 真实故障案例、验收方法和语言表维护 |
| [世界观与设计基准](Docs/BuiltToBreak-World-Bible.md) | 世界观、命名体系与创作参考 |

`Docs/Migration/` 下的很多文件记录了 Unity → UE 的迁移过程和当时的验收数据，属于历史依据；当前开发以 [AGENTS.md](AGENTS.md)、[UE 开发说明](DEVELOPMENT-UE.md) 和 [协作与规范手册](Docs/BuiltToBreak-Collaboration-Standards.md) 为准。

## 协作

项目目前以小团队方式开发。协作者请先读 [新成员协作指南](Docs/BuiltToBreak-Onboarding.md)，再按 [协作与规范手册](Docs/BuiltToBreak-Collaboration-Standards.md) 工作：

- 从最新 `main` 建立 `codex/...` 任务分支；可以直接把修改推送到 `main`，也可以按需要使用 Pull Request，PR 不是强制要求。
- 提交标题必须以 `Summary: ` 开头，正文写清改动和实际验证范围。
- 二进制资产（`.uasset`、`.umap`、图片、模型等）同一时间只让一个人修改，避免 Git 无法合并的冲突。
- 不提交 `Binaries/`、`Intermediate/`、`Saved/` 等生成内容，不强制推送或改写已发布历史。
- 仓库是公开仓库：不要提交密码、令牌、未授权素材或他人的个人信息。

发现缺陷或有改动建议，可以通过 [GitHub Issues](https://github.com/kukudia/BuiltToBreak/issues) 交流；提交较大改动前，请先与维护者确认范围。

## 已知限制

- 目前没有公开可下载的构建包，需要在本地安装 UE 5.9.0 后从 Editor 运行。
- 部分第三方/商业美术资源不随仓库分发；新克隆后若缺少模型或图标，先按指南检查 LFS，再联系维护者。
- 部分系统仍使用灰盒或临时美术，截图、界面和数值会随迭代变化。
- 当前只针对 Windows / Win64 开发与验证。
- 项目使用本地验证入口，自托管的 UE GitHub Actions 检查已经停用；PR 没有报错不等于已经验证。

## 许可证

本仓库目前尚未添加开源许可证文件。除另有说明的第三方内容外，项目代码、美术、文本和游戏内容的版权归各作者所有。公开可见不代表授权复制、商用、转载或再分发；如需复用，请先联系维护者确认授权范围。

---

**最后提醒**：构建或修改前先读 [新成员协作指南](Docs/BuiltToBreak-Onboarding.md)；遇到不确定的 Git 状态，先保存现场并求助，不要点 **Discard all changes** 或强制推送。
