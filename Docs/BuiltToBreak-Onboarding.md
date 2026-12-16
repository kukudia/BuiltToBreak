# Built to Break 新成员协作指南

- **适用对象**：第一次使用 Git / GitHub 的协作者
- **更新日期**：2026-12-16
- **项目仓库**：[kukudia/BuiltToBreak](https://github.com/kukudia/BuiltToBreak)
- **引擎**：Unreal Engine 5.9.0 正式版，CL 61469031，Win64

> 你不需要先成为 Git 高手。先按本文完成安装、克隆和第一次打开工程，再照着“日常流程”提交自己的任务即可。
> 本文是入门说明，不替代项目规则。若与 [AGENTS](../AGENTS.md)、[UE 开发说明](../DEVELOPMENT-UE.md) 或 [协作与规范手册](BuiltToBreak-Collaboration-Standards.md) 冲突，以后者为准。

> [!IMPORTANT]
> **开始前先记住这七条重点**
>
> 1. 优先用 GitHub Desktop 克隆仓库，不要点网页的普通 **Download ZIP**；网络中断时按 4.4 节改用分步方式。
> 2. 不要在网页上直接上传 `.uasset`、`.umap` 等 UE 资产；本项目使用 Git LFS 管理它们。
> 3. 开工前先拉取最新的 `main`；建议每项任务使用独立分支。
> 4. 保存并关闭 UE 编辑器后，再切换分支、拉取或合并代码。
> 5. 遇到冲突、权限或 LFS 报错先停下，**不要**强制推送，也不要**丢弃未提交修改**（GitHub Desktop 里的 **Discard all changes**）；这类报错推荐先交给 AI 助手分析。
> 6. 提交标题必须用 `Summary: ` 开头。
> 7. **卡住时推荐先用 AI 助手分析。** 给 AI 完整报错和刚才的操作，但不要提供密码、令牌或未脱敏的私人信息；AI 给的破坏性命令不要直接执行。

> 文中会用警告框标出重点；看到 **推荐用 AI** 的提示框时，可以先把问题交给 AI 助手排查。

## 目录

1. [项目是什么](#1-项目是什么)
2. [Git 与 GitHub 五分钟入门](#2-git-与-github-五分钟入门)
3. [安装与 Git 环境配置](#3-安装与-git-环境配置)
4. [克隆仓库与检查 Git LFS](#4-克隆仓库与检查-git-lfs)
   - [4.1 克隆步骤](#41-克隆步骤)
   - [4.2 检查克隆结果](#42-检查克隆结果)
   - [4.3 启用仓库自带的提交检查（推荐）](#43-启用仓库自带的提交检查推荐)
   - [4.4 克隆中断与网络不稳时的备选方式](#44-克隆中断与网络不稳时的备选方式)
5. [第一次打开 Unreal 项目](#5-第一次打开-unreal-项目)
   - [5.1 首次打开与构建](#51-首次打开与构建)
   - [5.2 编辑器偏好](#52-编辑器偏好)
   - [5.3 项目设置](#53-项目设置)
   - [5.4 插件设置](#54-插件设置)
   - [5.5 Unreal MCP（可选）](#55-unreal-mcp可选)
   - [5.6 打开和编辑时的约定](#56-打开和编辑时的约定)
6. [GitHub Desktop 日常使用](#6-github-desktop-日常使用)
7. [多人协作工作流](#7-多人协作工作流)
8. [项目规则与安全边界](#8-项目规则与安全边界)
9. [常见问题排查与 AI 助手](#9-常见问题排查与-ai-助手)
10. [第一次开工前的自查](#10-第一次开工前的自查)
11. [延伸阅读](#11-延伸阅读)

---

## 1. 项目是什么

**Built to Break**（中文名 **《生而为碎》**）是一款以模块化方块建造为核心的太空舰船、建筑与据点攻防游戏。玩家用部件拼装载具、建筑和基地，把它们保存为 **Design**，再进入探索或攻城场景使用。

仓库主线目前处于**试玩版 V4** 的持续迭代中。当前可以从主菜单进入建造工坊、探索和 Meridian 攻城，内容包括：

- **建造工坊**：用方块、连接点、供电、推进器、炮塔、机库等部件拼装舰船、建筑和基地；保存、读取和复用 Design。
- **探索模式**：探索前哨与建筑，面对守军和天气威胁，进行打捞、货运、损毁与修复。
- **Meridian 攻城**：在 Meridian 基地部署防守舰，通过机库补充舰船，保护核心并应对分波进攻的舰船。
- **共用系统**：供电网络、结构连接与断裂、推进与飞行、战斗与伤害、维修和回收机器人、货舱、特效、HUD 与中英文界面。

这是一个 **Windows / Win64 的 Unreal Engine C++ 项目**，同时大量使用 Blueprint、Data Asset、DataTable 和可编辑资产。玩法数据通常放在资产里，而不是写死在代码中。当前 C++ 模块有三个：

| 模块 | 主要职责 |
|---|---|
| `BTBRuntime` | 共享规则与仿真层：Design、建造、供电、战斗、飞行、导航等 |
| `BTBAudio` | 音频运行时 |
| `BuiltToBreak` | 游戏玩法、UI、关卡流程和编辑器工具 |

常用目录：

| 路径 | 用途 |
|---|---|
| [BuiltToBreak.uproject](../BuiltToBreak.uproject) | 工程入口 |
| `Source/` | C++ 源码和编辑器工具 |
| `Content/` | UE 资产、地图、数据表；示例构型在 `Content/Demo/` |
| `Docs/` | 当前开发说明、协作规范、验收记录和世界观 |
| `ArtSource/` | 美术源文件 |
| `Tools/` | 验证脚本和 Git hooks |
| `Config/` | 工程共享配置 |

### 三个容易混淆的词

- **Design**：玩家保存或重建的载具、建筑、基地设计。中文界面同样保留 **Design**，不要自行翻译成“蓝图”或“设计图”。
- **UE Blueprint**：Unreal Engine 的脚本资产，文件名前缀为 `BP_`。它和玩家的 Design 不是同一个概念。
- **`Summary:`**：本项目提交标题的固定前缀。提交标题必须写成 `Summary: 简短说明`。

当前有效的开发规则主要看 [AGENTS](../AGENTS.md)、[UE 开发说明](../DEVELOPMENT-UE.md) 和 [协作与规范手册](BuiltToBreak-Collaboration-Standards.md)。`Docs/Migration/` 下的很多内容是 Unity 到 UE 迁移阶段的历史记录，保留了当时的命令和结果；不要把其中的旧门槛当成现在的日常要求。

游戏内默认键鼠操作速查见 [游戏控制与操作](Gameplay/Controls-and-Operations.md)。

---

## 2. Git 与 GitHub 五分钟入门

可以先这样理解：

> 本机上的修改是草稿；**commit** 是本地存档点；**push** 把存档点上传到 GitHub；**pull** 把远端更新取回本地；**PR（Pull Request）** 是“请把我的分支并入 main”的申请；**merge** 才是真正合并。

GitHub 不是网盘，也不是实时同步盘。它记录的是你在某一刻主动提交的内容。两个人同时改同一块二进制资产，Git 通常无法自动合并。

| 术语 | 含义 |
|---|---|
| 仓库 Repository | 带有完整历史的项目目录 |
| 克隆 Clone | 把 GitHub 上的仓库和 LFS 资产下载到本机 |
| 主分支 `main` | 团队共同使用的主线 |
| 分支 Branch | 从主线分出的独立工作区，适合隔离一项任务 |
| 提交 Commit | 记录一组本地修改及说明 |
| 推送 Push | 把本地提交上传到 GitHub |
| 拉取 Pull | 把 GitHub 上的新提交取回本地 |
| Pull Request（PR） | 请求把某个分支的修改审查并合并进 `main` |
| 合并 Merge | 把另一条分支的修改并入当前分支 |
| 冲突 Conflict | Git 无法自动决定保留哪一方，需要人处理 |
| Git LFS | 把 UE 资产等大文件存在单独的对象存储中，Git 里只记录指针 |

一次完整协作大致是：

```text
main 最新
   │
   ├─ 建分支 codex/我的任务
   │      ├─ 修改并保存
   │      ├─ Commit（Summary: ...）
   │      └─ Push
   │             └─ Pull Request → 审查 → Merge
   │
   └─ 其他人同步新的 main
```

---

## 3. 安装与 Git 环境配置

### 3.1 账号与仓库权限

1. 使用已经创建好的 GitHub 账号登录。
2. 仓库目前是公开仓库，读取代码不一定需要邀请；但**推送分支**需要维护者把你添加为 Collaborator，或者由你使用 Fork 提交 PR。
3. 如果收到 Collaborator 邀请，请在 GitHub 的通知或邮件中接受。
4. 把 GitHub 用户名告诉维护者，方便确认权限和 PR 作者。

添加协作者的入口和权限说明见 GitHub 官方文档：[Adding collaborators to a personal repository](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/managing-repository-access/adding-collaborators-to-a-personal-repository)。

### 3.2 需要安装的软件

| 软件 | 用途 | 说明 |
|---|---|---|
| [GitHub Desktop](https://desktop.github.com/) | 图形化管理克隆、拉取、提交和 PR | **必须安装**，日常操作主要用它 |
| [Git for Windows](https://git-scm.com/downloads/win) | 提供 `git`、Git Bash 和排错工具 | 建议单独安装，即使 GitHub Desktop 自带 Git |
| [Git LFS](https://git-lfs.com/) | 管理 `.uasset`、`.umap` 等大文件 | **必须安装并初始化** |
| Unreal Engine **5.9.0 正式版** | 打开和运行工程 | 必须与团队一致，CL 为 61469031；不要用 5.8、5.10 或自动“升级”工程 |
| Visual Studio | 编译 C++ 模块 | 建议安装 2022，并勾选“使用 C++ 的游戏开发”和“使用 C++ 的桌面开发”工作负载 |
| VS Code（可选） | 编辑文档、解决文本冲突、查看日志 | 它不是 C++ 编译器，不能替代 Visual Studio |

> UE 和工作负载会占用较大磁盘空间。把仓库放在空间充足的盘上，并避免放进 OneDrive 等云同步目录。项目以 Windows 为准；使用 macOS 或其他系统前先与维护者确认。

### 3.3 配置 Git 身份

打开 GitHub Desktop，登录 GitHub 账号。然后可以在 **File → Options → Git** 中填写提交作者信息。也可以从开始菜单搜索并打开 Git Bash，执行：

```bash
git --version
git lfs version
git lfs install

git config --global user.name "你的名字"
git config --global user.email "你的 GitHub 邮箱或 noreply 地址"
git config --global core.longpaths true
```

说明：

- `user.name` 和 `user.email` 会写进每次提交。建议使用能关联到 GitHub 账号的邮箱；不想公开邮箱时，可在 GitHub 的 **Settings → Emails** 中开启邮箱隐私选项，并使用页面给出的 `…@users.noreply.github.com` 地址。
- `git lfs install` 对当前 Windows 用户执行一次即可，不需要每克隆一个仓库都做。
- 本项目用 [.gitattributes](../.gitattributes) 统一文本换行和 LFS 规则。如果克隆后突然出现大量只有换行差异的改动，不要直接提交，先与维护者核对 `core.autocrlf` 等本地设置。
- `core.longpaths true` 可以减少 Windows 长路径问题，建议设置。
- 检查当前配置：

```bash
git config --global --get user.name
git config --global --get user.email
git lfs version
```

GitHub Desktop 登录后会自动处理 GitHub 身份验证。**不要把密码、个人访问令牌（PAT）写进文档、代码或提交里。**

---

## 4. 克隆仓库与检查 Git LFS

### 4.1 克隆步骤

1. 打开 GitHub Desktop。
2. 选择 **File → Clone Repository**。
3. 选择 **URL** 标签，粘贴：

   ```text
   https://github.com/kukudia/BuiltToBreak.git
   ```

4. 选择本地路径，例如 `D:\Projects\BuiltToBreak`。建议使用**较短、纯英文、非 OneDrive 同步目录**的路径，也不要放到已有仓库内部。
5. 点击 **Clone**。
6. 如果软件提示初始化 Git LFS，接受并点击 **Initialize Git LFS**，然后等待 LFS 资产下载完成。不要在下载过程中强制关闭软件。

克隆完成后，项目文件夹里应该有 `.uproject`、`Source/`、`Content/` 等目录。

> [!WARNING]
> **重点：不要用普通的 Download ZIP 代替克隆，也不要在网页上直接上传 UE 资产。** GitHub 的源码 ZIP 默认只包含 LFS 指针而不包含实际资产内容；只有维护者提供完整的种子包，或在仓库设置中启用了“Include Git LFS objects in archives”后重新生成的 ZIP 才可用。网页上传也不会正确走本地 Git LFS 流程；详见 [GitHub 官方说明](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/managing-repository-settings/managing-git-lfs-objects-in-archives-of-your-repository)。

> [!TIP]
> **网络不稳、克隆卡住？** 不要反复点 Clone 重新开始。先看 [4.4 节](#44-克隆中断与网络不稳时的备选方式)：可以跳过 LFS 先克隆源码，再分批下载资源。

### 4.2 检查克隆结果

在项目根目录打开 Git Bash（可在开始菜单搜索 Git Bash，或在文件夹右键菜单选择 **Open Git Bash here**），执行：

```bash
cd /d/Projects/BuiltToBreak
git status
git lfs ls-files
git lfs status
```

请把路径换成你的实际位置。正常情况下：

- `git status` 显示 `On branch main` 和 `nothing to commit, working tree clean`；
- `git lfs ls-files` 会列出大量 `.uasset`、`.umap`、图片和音频等 LFS 文件（本文更新时约有 300 个，之后数量会变化）；
- `git lfs status` 不会报错，且没有需要你手动处理的未完成对象。

如果 `git lfs ls-files` 没有输出、模型贴图缺失，或 `.uasset` 只有几 KB，先执行：

```bash
git lfs install
git lfs pull
```

然后重新打开 GitHub Desktop 和 UE。仍不正常时，把 `git lfs status` 的完整输出发给维护者。

> [!TIP]
> **推荐用 AI 助手排查 LFS 问题。** 把 `git lfs version`、`git lfs ls-files`、`git lfs status` 的完整输出，以及哪些模型/图标缺失或 `.uasset` 只有几 KB 的情况交给 AI，请它先判断是“Git LFS 未安装”“当前仓库没有初始化 LFS”还是“资产没有下载完”，再给你一次一步的修复步骤。不要让它删除 `.git`、重置仓库或把指针文件当成资产提交。提问模板见第 9 节。

### 4.3 启用仓库自带的提交检查（推荐）

项目在 `Tools/GitHooks/` 提供了提交标题检查 hook，要求提交主题行以 `Summary: ` 开头。克隆后可以在项目根目录执行一次：

```bash
git config core.hooksPath Tools/GitHooks
git config --get core.hooksPath
```

第二条命令应输出 `Tools/GitHooks`。这个设置只影响当前克隆，不会修改项目文件，也不会自动提交任何内容。启用后，如果提交主题没有以 `Summary: ` 开头，Git 会拒绝提交并提示：

```text
Commit subject must begin with Summary: followed by a description.
```

不启用 hook 也必须手工遵守同样规则。注意 `Summary:` 使用英文冒号，后面有一个空格。

### 4.4 克隆中断与网络不稳时的备选方式

先判断失败发生在哪一步：

- 如果还停在 `Cloning into ...`、`Receiving objects` 等 **Git 阶段**，Git 元数据通常没有完成。Git clone 主体不支持断点续传，重新点 GitHub Desktop 的 Clone 通常会从头开始。
- 如果已经出现 `Downloading LFS objects`、`Filtering content`，或克隆完成后打开工程缺模型和贴图，通常只是 **LFS 阶段**没下完。只要仓库目录和 `.git` 还能被 Git 识别，就不要删除整个目录，直接补 LFS。
- 先运行 `git status` 判断仓库是否完整。仓库完整但资源缺失时，执行 `git lfs pull`；如果 Git 本身已经无法识别仓库，再用下面的完整克隆方案或种子包。

截至 2026-12-16，这个仓库的 Git 提交数据约 16 MiB，当前版本的 LFS 内容约 174 MiB；其中 `Content/BTB/Art/VFX` 约 139 MiB、`Docs` 的图片约 21 MiB。你本机 `.git/lfs` 可能因为历史版本达到 GB 级，但新克隆不需要全部历史对象。

> [!IMPORTANT]
> Git LFS 的 HTTP 下载支持 Range 续传；已经下载完成的 LFS 对象会保留。失败后重新执行同一条 `git lfs pull` 命令，通常可以继续剩余部分。**不要删除还能识别的 `.git`，也不要把 `.uasset` 指针文件当成资源提交。**

#### 方式一：先跳过 LFS 浅克隆，再分批补资源（推荐）

在 Git Bash 中执行。`GIT_LFS_SKIP_SMUDGE=1` 只对这一次 clone 生效，先让 Git 仓库本身完整落地：

```bash
GIT_LFS_SKIP_SMUDGE=1 git clone --depth 1 https://github.com/kukudia/BuiltToBreak.git
cd BuiltToBreak
git lfs install
git config lfs.concurrenttransfers 1
git config lfs.activitytimeout 300
```

此时 `.uasset` 还是 LFS 指针文件，**先不要打开 UE**。接着按“先小后大”的顺序下载；如果某一条失败，重新执行同一条即可：

```bash
git lfs pull --include="Content/BTB/Data/**"
git lfs pull --include="Content/BTB/Maps/**"
git lfs pull --include="Content/BTB/Input/**"
git lfs pull --include="Content/BTB/UI/**"
git lfs pull --include="Content/BTB/World/**"
git lfs pull --include="Content/BTB/Vehicles/**"
git lfs pull --include="Content/BTB/Art/Audio/**"
git lfs pull --include="Content/BTB/Art/Cargo/**"
git lfs pull --include="Content/BTB/Art/Structure/**"
git lfs pull --include="Content/BTB/Art/VFX/Destruction/Textures/**"
git lfs pull --include="Content/BTB/Art/VFX/**"
git lfs pull --include="ArtSource/**"
git lfs pull --include="Docs/**"
```

- 最大的一组是 VFX。先单独拉 `Destruction/Textures`（约 119 MiB），再拉其余 VFX，可减少一次失败丢失的进度。
- 如果纹理组仍然反复失败，用 `git lfs ls-files | grep " - "` 找出未完成文件，再按精确路径单独拉，例如：

  ```bash
  git lfs pull --include="Content/BTB/Art/VFX/Destruction/Textures/T_Ref_004.uasset"
  ```

- `Docs/**` 是验收截图等图片，可以最后再拉；只改代码/文档时暂时缺少这些图片也能工作。
- 全部完成后检查是否还有指针文件：

  ```bash
  git lfs ls-files | grep " - "
  ```

  没有输出就表示当前没有未取回的 LFS 文件；也可以再执行一次 `git lfs pull` 作为兜底。
- 需要完整 Git 历史时再执行 `git fetch --unshallow`；日常提交和推送不需要。之后可以用 GitHub Desktop 的 **File → Add Local Repository** 添加这个目录。

#### 方式二：使用同事制作的“种子包”

如果连 Git 阶段都反复失败，让网络正常的维护者或同事在一台能正常下载的机器上做一份**新鲜浅克隆**：

```bash
git clone --depth 1 https://github.com/kukudia/BuiltToBreak.git BuiltToBreak-seed
cd BuiltToBreak-seed
git lfs pull
```

然后把整个 `BuiltToBreak-seed` 文件夹（**必须包含隐藏的 `.git` 和 `.git/lfs`**）通过 7-Zip 压缩，用局域网、U 盘或网盘交给新成员。接收方解压后：

```bash
cd /d/Projects/BuiltToBreak-seed
git status
git lfs status
```

确认仓库可用后，在 GitHub Desktop 中用 **File → Add Local Repository** 添加它，之后正常 Fetch / Pull。种子包请用新鲜浅克隆制作，不要把 `Saved/`、`Intermediate/`、`Binaries/`、`Builds/`、`DerivedDataCache/`、`LocalArtifacts/` 或 `.vs/` 一起打包；也不要放入个人凭据。

#### 方式三：带 LFS 的 ZIP 快照（仅适合查看或试玩）

仓库维护者可以在 GitHub 的 **Settings → General → Archives** 中启用 **Include Git LFS objects in archives**，然后用 **Code → Download ZIP** 生成包含 LFS 内容的快照。

- 这种方式只有当前文件，没有 Git 历史和提交能力；适合临时查看、试玩或核对资源。
- 要提交修改、创建分支或使用 PR，仍然需要种子包或 Git clone。
- 未启用该设置时，普通 ZIP 里的 `.uasset` 仍然只是指针，不能当作可运行项目。

#### 网络排查

如果 Git 阶段在 16 MiB 左右仍反复中断，优先换一个更稳定的网络，并检查代理/VPN 是否同时影响 Git 和 Git LFS。不要从不可信的第三方镜像下载项目；如果只是需要查看代码和文档，可先在 GitHub 网页阅读，等网络恢复后再完成克隆。

---

## 5. 第一次打开 Unreal 项目

### 5.1 首次打开与构建

1. 确认本机安装的是 **UE 5.9.0 正式版（CL 61469031）**，版本与团队一致。
2. 在资源管理器中双击 [BuiltToBreak.uproject](../BuiltToBreak.uproject)。
3. 如果 UE 提示找不到引擎版本，或询问是否升级工程，**不要升级**。先关闭提示并安装/选择正确的 5.9.0。
4. 首次打开时，若提示模块缺失或需要使用不同版本重新编译，且本机已安装 Visual Studio，可以允许 UE 重新编译模块。第一次打开还会生成派生数据和缓存，耗时可能较长。
5. 如果自动编译没有进行，可在 `.uproject` 上使用 **Generate Visual Studio project files**，打开生成的 `.sln`，编译 `BuiltToBreakEditor` 的 `Development Editor` 配置。生成的 `.sln` 和编译输出不要提交。
6. 进入编辑器后，先打开主菜单，确认建造工坊、探索和 Meridian 攻城等入口能正常进入。完成后再开始改自己的任务。

> [!TIP]
> **Visual Studio 组件不全？** 项目根目录的 [.vsconfig](../.vsconfig) 是推荐的组件清单。可以在 Visual Studio Installer 中选择“更多 → 导入配置”，再选择它；装完后重启 Visual Studio 和 UE。

如果编译失败，请保存完整报错（至少包含第一个错误和 `Saved/Logs/` 中对应日志），连同 UE 版本、Visual Studio 版本和刚执行的操作一起发给维护者。不要只发最后一行“Build failed”。

> [!TIP]
> **推荐先用 AI 助手读一遍编译日志。** 让它先指出“第一个错误”和可能缺少的组件，再给出一次一步的检查方法。安装依赖、修改引擎或项目配置前，仍要和维护者确认；不要直接照搬 AI 给出的安装命令。

### 5.2 编辑器偏好

先分清三类容易混淆的设置：

| 入口 | 作用范围 | 是否提交到 Git |
|---|---|---|
| **Edit → Editor Preferences** | 你这台电脑上的编辑器偏好 | 不提交，属于本机个人设置 |
| **Edit → Project Settings** | 项目级设置，团队共享 | 会导致 `Config/Default*.ini` 等共享配置变化 |
| **Edit → Plugins** | 项目启用的插件 | 项目级开关会写进 [.uproject](../BuiltToBreak.uproject) |

打开 **Edit → Editor Preferences**，在设置页顶部搜索关键词，找到需要的选项即可。下表中的项目值得先检查，但都可以按自己的习惯调整：

| 设置 | 建议 | 说明 |
|---|---|---|
| **Auto Save** | 保持开启，间隔 5–10 分钟 | 减少崩溃丢失；自动保存不是 Git 提交，切换分支前仍要保存并关闭 UE |
| **Source Code Editor** | Visual Studio | 双击编译错误时可以跳到对应的 IDE；VS Code 不是 C++ 编译器 |
| **Play In Editor** | 选择自己顺手的窗口模式 | `Selected Viewport` 和 `New Editor Window (PIE)` 都可以；验证仍要进入真实游戏入口 |
| **Editor Language**（如有） | 按个人习惯选择 | 只改变编辑器界面语言，不改变游戏内的中英文文本 |

- 编辑器偏好只在本机生效。队友的编辑器看起来和你不一样是正常的。
- 如果你为了排查 bug 或复现画面偏离了这些设置，报告时请说明实际使用值。
- 不要为了“让编辑器快一点”复制网上的随机优化设置；涉及渲染、编译或资产的设置，先和任务要求核对。
- 项目当前没有在 UE 内连接 Perforce、Plastic 等其他版本控制服务。日常 Git 操作请使用 GitHub Desktop 或 Git 命令；如果编辑器提示连接源码管理，先取消并确认。

### 5.3 项目设置

**Project Settings** 是团队共享的设置。当前比较常用的入口：

| 位置 | 当前内容或用途 | 注意 |
|---|---|---|
| **Maps & Modes → Editor Startup Map / Game Default Map** | 当前指向 `/Game/BTB/Maps/L_FinchPreview` | 不要为了自己测试方便修改默认地图；用 **File → Open Level** 直接打开目标地图 |
| **Game → BTB UI** | 项目 UI 主题和共用视觉设置 | 修改会影响游戏界面，改完要检查实际菜单和布局 |
| **Engine → Input** | 使用 Enhanced Input | 不要在没有任务要求时关闭输入插件或删除输入配置 |
| **Packaging** | `MapsToCook` 和 Cook 目录集合 | 不要随手删除地图或目录，否则打包后可能缺内容 |
| **Agentic Workflows → Model Context Protocol** | 可选的 MCP 客户端说明 | 项目级设置；改动会共享，详见 5.5 节 |

- 可在 Project Settings 顶部搜索设置名。找不到某个设置时，先确认是否在 **Editor Preferences**，或者它其实是 `/Game` 资产里的参数。
- 常用地图在 Content Browser 的 `/Game/BTB/Maps` 下：`L_FinchPreview`、`L_Exploration`、`L_ExplorationOutpost`、`L_MeridianSiege`、`L_BuildWorkshop`。用 **File → Open Level** 或双击打开即可，不需要修改默认地图。
- 大量项目设置保存在 `Config/Default*.ini` 中，这些文件受 Git 管理；在 GitHub Desktop 里看到它们的变化时，先读清楚再决定是否提交。
- `Config/User*.ini` 是本机本地配置，已被忽略，不属于团队共享内容。
- 只为了个人使用习惯改的东西放 **Editor Preferences**；会改变玩法、界面或打包结果的设置才放进 **Project Settings**。
- 修改项目设置后先确认影响范围，再按 [8.4 节验证](#84-验证) 或任务要求验证。

### 5.4 插件设置

打开 **Edit → Plugins**，可以搜索、启用或禁用插件。插件状态分两类：

| 插件 | 项目状态 | 作用 | 注意 |
|---|---|---|---|
| `EnhancedInput` | 已启用 | 输入系统 | 运行时必需，不要关闭 |
| `ModelingToolsEditorMode` | 已启用，仅 Editor | 建模工具模式 | 保留项目设置，不要为了省内存随手禁用 |
| `ProceduralMeshComponent` | 已启用 | 运行时程序化网格 | 运行时依赖，不要关闭 |
| `Niagara` | 已启用 | 特效系统 | 运行时依赖，不要关闭 |
| `Fab` | **已禁用** | Epic 资产生态集成 | 项目有意关闭；见下方警告，不要为了下载素材重新启用 |

> [!WARNING]
> **重点：不要把 Fab 重新启用。** 本项目默认禁用 Fab，是为了避免本机插件二进制与 UE 构建版本不匹配时阻断编辑器启动。需要第三方素材时先联系维护者，不要从 Fab 或其他插件市场直接往项目里装。

- 项目和插件列表保存在 [.uproject](../BuiltToBreak.uproject) 中。启用或禁用插件后，如果 GitHub Desktop 显示 `.uproject` 变化，说明这是项目级改动，提交前先和维护者确认。
- 不要直接手改 `.uproject` 的插件数组；通过 Edit → Plugins 操作。
- 插件状态变化通常要求重启 Editor。操作前先保存全部资产并关闭不需要的 PIE 窗口。
- 插件缺失或不兼容时不要随意下载“兼容版本”。先确认 UE 版本是 5.9.0，再把完整提示发给维护者。
- 外部插件还涉及许可证和团队构建环境，不要在未确认时引入新插件。
- UE 5.9 引擎自带的 **Unreal MCP**、**All Toolsets** 等实验性插件不在项目 `.uproject` 列表中。它们只在需要 AI 连接编辑器时才可能用到，见 5.5 节。

### 5.5 Unreal MCP（可选）

> [!NOTE]
> 这里说的是 **UE 5.9 引擎自带的 Unreal MCP**（插件内部名 `ModelContextProtocol`），不是第三方 UnrealMCP 插件。当前 [AGENTS](../AGENTS.md) 写明日常验证不依赖 MCP；它不是打开项目、提交代码或验收的必要条件。

Unreal MCP 在编辑器里运行一个本地 MCP 服务器，让 Claude Code、Codex、Cursor、Gemini CLI、带 GitHub Copilot 的 VS Code 等支持 MCP 的 AI 客户端连接。连接后，AI 可以查询编辑器状态、选择对象、查看工具集并调用编辑器工具。通常说的“UE5 MCP”就是指这个功能。

**如果你只需要让 AI 看报错，不需要安装 MCP。** 直接用第 9 节的 AI 提示词即可。MCP 适合“希望 AI 直接查看或操作当前编辑器”的进阶场景。

设置步骤：

1. 打开项目，进入 **Edit → Plugins**，搜索 **Unreal MCP** 并确认已启用。需要内置工具集时同时确认 **All Toolsets**；改变插件后按提示重启 Editor。
2. 进入 **Edit → Editor Preferences**，搜索 **Model Context Protocol**。确认 **Auto Start Server** 处于开启状态，并查看 **Status**。服务器运行时通常会显示形如 `Running - http://127.0.0.1:<端口>/mcp` 的地址。
3. 如果没有运行，点击 **Start Server**，或在编辑器控制台执行：

   ```text
   ModelContextProtocol.StartServer
   ```

   需要指定端口时执行 `ModelContextProtocol.StartServer 18590`。UE 5.9 的默认端口是 `8000`，默认路径是 `/mcp`。
4. 在 **MCP Client** 区域选择自己的客户端，然后点击 **Generate Client Config**。安装版引擎通常把配置文件写到项目根目录（例如 `.mcp.json`）；以编辑器 Output Log 显示的路径为准。修改端口或切换客户端后需要重新生成，并从包含该配置文件的目录启动 AI 客户端。
5. 用简单问题测试连接，例如“编辑器当前打开了哪个项目？”或“现在选中了哪些 Actor？”。如果工具列表为空，先在客户端重新连接。

本项目的 [P0 环境说明](Migration/P0-Runbook.md) 历史记录使用端口 `18590`；新安装的 UE 默认是 `8000`。端口是 **Editor Preferences 里的本机设置**，不会随仓库同步，所以一定要让编辑器里的端口和 AI 客户端配置的 URL 一致。

> [!CAUTION]
> **Unreal MCP 是实验性功能，而且默认没有登录鉴权。** 它只应监听本机回环地址；不要把端口暴露到局域网或公网，也不要随意增加“其他允许的源”。任何能访问该本地端口的程序或允许来源的浏览器页面都能调用编辑器工具。

使用 MCP 时还要注意：

- 让 AI 修改工程前，先保存并提交当前工作，或使用任务分支；这样能看到它改了哪些文件，也能回退。
- 插件和工具集变化后可以执行 `ModelContextProtocol.RefreshTools`；新增 C++ 工具函数通常需要重启编辑器。
- 同一台机器同时开多个 Editor 时，每个 Editor 使用不同端口，并分别配置客户端。
- 项目级说明可以写在 **Project Settings → Agentic Workflows → Model Context Protocol → Instructions**，它会影响所有使用该项目的人；个人临时说明放在 **Editor Preferences → Model Context Protocol → Instructions**。
- 各客户端生成的本地 MCP 配置路径（`.mcp.json`、`.cursor/mcp.json`、`.vscode/mcp.json`、`.gemini/settings.json`、`.codex/config.toml`）已加入项目 `.gitignore`，按本机环境处理；如果以后要让全队共用一个配置，先移除对应忽略规则，不要强制提交。
- 服务器没有运行时，先看 Output Log 中的 `LogModelContextProtocol`；端口被占用时换一个端口。客户端看不到工具时，确认服务器先启动、客户端从配置文件所在目录启动、工具集插件已启用，然后重新连接。
- MCP 只是 AI 辅助工具，不能代替编辑器保存/重开、真实入口和 PIE 验证；保持项目对 MCP 的“可选”定位。

官方说明：[Unreal MCP in Unreal Editor](https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor?lang=zh-CN)（可切换中文）。

### 5.6 打开和编辑时的约定

> [!CAUTION]
> **重点：先保存并关闭 UE 编辑器，再切换分支、拉取或合并。** 编辑器打开资产时可能占用文件，也可能在你切换分支后写入旧内容。

- 资产要在 UE 的 **Content Browser** 中移动、重命名和保存，不要在 Windows 资源管理器里直接改 UE 资产路径，否则引用容易断开。
- 不要用文本编辑器打开和修改 `.uasset`、`.umap`；应使用 UE 编辑器。
- 玩家本机的存档、设置和日志通常在 `Saved/` 下，这些目录被 Git 忽略，不用于团队同步。`Content/Demo/` 里的示例构型才是随项目维护的共享内容。
- `.gitignore` 有意排除了 `Binaries/`、`Intermediate/`、`DerivedDataCache/`、`Saved/`、`.vs/`、`*.sln` 等本地生成内容。这些文件出现在硬盘上是正常的，**不要为了让它们消失而修改规则或强制提交**。
- 仓库的 `.gitignore` 还排除了部分商业或本地美术资源。新克隆后若某些模型、图标缺失，**不一定是 Git 或 LFS 出错**；先确认 LFS，再联系维护者获取按许可分发的资源。不要自行寻找同名素材补上，也不要把未授权素材提交到公开仓库。

---

## 6. GitHub Desktop 日常使用

GitHub Desktop 把常用 Git 操作放到了几个按钮里，不需要背命令。不同版本的界面文字可能略有差异，认准对应功能即可。

### 6.1 界面速查

| 位置 | 作用 |
|---|---|
| **Changes** | 查看尚未提交的改动，选择要包含的文件 |
| **History** | 查看提交历史 |
| **Current branch** | 查看或切换分支 |
| **Fetch origin** | 检查 GitHub 上有没有新提交，不会立刻修改本地分支 |
| **Pull origin** | 把远端新提交拉取并合并到当前分支 |
| **Push origin** | 把本地提交上传到 GitHub |
| **Create Pull Request** | 推送后创建 PR，通常会在浏览器中打开 GitHub 页面 |

### 6.2 完成一项任务的步骤（推荐：任务分支 + PR）

下面先给出适合新手的**任务分支 + PR** 流程；如果只是小而明确的改动，或者维护者安排你直接在 `main` 上工作，也可以看本节末尾的直推流程。

1. **同步主线**：打开仓库，确认当前分支是 `main`。点击 **Fetch origin**；如果出现 **Pull origin**，点击拉取，确保从最新主线开始。
2. **建立任务分支**：点击 **Current Branch → New Branch**，输入分支名，例如：

   ```text
   codex/li-settings-text
   ```

   项目默认分支前缀为 `codex/`，后半段建议使用英文小写和连字符，说明这次任务。

3. **修改并保存**：在 UE、Visual Studio 或文档编辑器中完成这项工作。改完后保存全部内容，最好关闭 UE 编辑器。
4. **检查改动**：回到 GitHub Desktop 的 **Changes**，逐个查看文件。只保留本次任务相关的改动；如果看到无关文件或本地生成文件，取消勾选并先确认原因。
5. **写提交信息**：Summary 填第一行，Description 填说明和验证情况。示例：

   ```text
   Summary: Adjust Swift thruster values

   修改 Swift 推进器的 MaxThrustN，并同步示例构型。

   验证：在编辑器中打开示例并运行 DemoFleet。
   未验证：打包版尚未复测。
   ```

   提交标题必须满足 `Summary: ` 前缀。Description 可以写中文。
6. **提交到任务分支**：确认按钮显示的是 **Commit to codex/...**；如果维护者安排你直接改 `main`，按钮才会是 **Commit to main**。提交后，工作区应恢复干净。
7. **推送分支**：点击 **Push origin**。推送到 `main` 时按钮相同。
8. **创建 PR（可选）**：点击 **Create Pull Request**。在浏览器中填写标题和说明，至少写清：做了什么、影响哪些内容、怎么验证的、哪里还没验证。如果使用 PR，第一次参与时建议由维护者确认后再合并。
9. **同步合并结果**：PR 合并或直接推送 `main` 后，切回 `main`，点击 **Fetch origin**，再点击 **Pull origin** 拉取新内容。之后可以删除自己已经合并的分支，但不要删除别人创建的分支。

> [!IMPORTANT]
> **PR 是可选的。** 项目允许直接提交和推送 `main`，**不强制使用 PR**；PR、任务分支或 worktree 按协作需要选用。
>
> 对新手和跨越多文件的改动，本指南仍建议用任务分支和 PR，方便别人查看和回退；但这不是合并前提。如果不想使用 PR，可以在确认已同步最新 `main` 后直接提交并推送 `main`；也可以先在任务分支完成，再切回 `main`、拉取最新内容，把任务分支合并到 `main` 后推送。无论采用哪种方式，都不要把未完成的实验直接混入主线。

**直接在 `main` 上工作的最短流程：**

1. 切到 `main`，点击 **Fetch origin**；有更新就 **Pull origin**。
2. 修改、保存，回到 GitHub Desktop 检查 **Changes** 只包含本次任务。
3. 用 `Summary: ...` 写提交信息，确认目标是 **Commit to main**。
4. 点击 **Push origin**。
5. 如果推送被拒绝，先 **Fetch / Pull** 再试；不要 force push，也不要为了“先推上去”而丢弃本地修改。

### 6.3 不要使用的操作

> [!CAUTION]
> **重点：下面这些操作可能直接丢掉工作，或者破坏团队历史。**

- 不要点 **Discard all changes**。它会丢弃尚未提交的修改，无法从 GitHub 找回。
- 不要使用强制推送（force push），不要改写已经推送到 GitHub 的历史。
- 不要删除或重命名别人的分支、标签或备份分支；只清理自己已经合并的分支。
- 不要把未完成的小实验直接推送到 `main`；先在任务分支完成或等验证后再推送。
- 不要指望 GitHub Desktop 的 History 自动成为备份：只有**推送成功**的内容才在 GitHub 上。

### 6.4 没有写权限、出现 Fork 时

如果你没有 Collaborator 写权限，可以让维护者邀请你；也可以先在 GitHub 网页上 Fork 这个仓库，再克隆自己的 Fork，在 Fork 上建分支并提交，最后向原仓库发 PR。对完全的新手，优先请维护者直接加权限，避免同时处理 upstream、Fork 和 PR 三层关系。

> [!TIP]
> **推荐用 AI 判断权限问题。** 把 GitHub Desktop 或 GitHub 的完整提示、你是否收到并接受了邀请、能否 clone/pull、是否 push 失败、有没有创建 Fork 这些信息交给 AI，请它区分“未登录”“邀请未接受”“没有写权限”和“Fork/upstream 混淆”。AI 可以帮你判断和解释，但**添加 Collaborator、接受邀请或修改仓库权限仍要由你本人和维护者操作**。

---

## 7. 多人协作工作流

### 7.1 分支约定

- `main` 是团队主线，当前合并后的内容应保持可打开、可运行。
- 推荐一项任务一条分支，分支名默认以 `codex/` 开头；也可以按维护者安排直接在 `main` 上做小步提交。
- 完成后可以直接推送 `main`，也可以使用 PR 合并；项目不强制使用 PR。
- 如果后续远端分支规则发生变化，以 GitHub 的实际提示为准。
- 如果使用 PR，一次 PR 只解决一个明确目标。不要把“修 UI 文字”“改推进器参数”“重排所有资产”混在同一个 PR 里。
- 工作放到一半、需要暂停时，可以推送分支并在群里说明；不要为了避免合并而长期保留大量未提交的本地修改。

### 7.2 开工前的沟通

项目没有正式审批流程，但二进制资产无法像文本那样自动合并，协作信息仍然很重要。开始前在项目群里简短说明：

```text
我准备修改：……
预计涉及：……（文件或资产目录）
预计不会碰：……
```

> [!IMPORTANT]
> **重点：同一时间只让一个人改同一份二进制资产。** 如果两个人都要改同一张地图、同一个 Blueprint、同一个 `.uasset` 或同一段 C++，先约好顺序：一个人改，另一个人审核或之后再做。不要各自开分支并行修改后指望 Git 自动合并。

### 7.3 日常同步

- **每次开始工作前**：切到 `main`，Fetch + Pull，再从最新主线建任务分支。
- **提交之前**：看看 `main` 是否已有新提交；如有，先处理同步问题，不要直接 force push。
- **合并或推送之后**：所有还在工作的人都应尽快同步 `main`，再继续自己的分支。
- **切换设备或长时间中断后**：先在 GitHub Desktop 检查当前分支和远端差异。

### 7.4 提交信息和 PR 说明

提交标题：

```text
Summary: 简短说明这次改动
```

正文建议写清：

- 改了什么，为什么改；
- 如何验证（编辑器、PIE、相关自动化、打包版等）；
- 还有什么未验证或已知限制。

PR 标题建议与提交标题一致，PR 描述可以比提交正文更详细。不要把“已经验证”写成事实，除非你真的运行过对应入口。

### 7.5 互相审查

每个人都可以看别人的 PR。至少检查：

- 改动文件是否与 PR 描述一致，有没有夹带无关文件；
- 是否误提交了 `Binaries/`、`Intermediate/`、`Saved/`、`.sln` 等生成内容；
- 是否误升级了引擎版本、改了插件配置或引入了未授权素材；
- 提交标题是否符合 `Summary:` 约定；
- PR 里是否写明了已经验证和尚未验证的范围。

审查意见写在 PR 的 Files changed 页面即可，不需要填写固定表格。发现风险时先评论，不要直接合并；如果不确定，等维护者确认。

### 7.6 处理冲突

GitHub Desktop 或 GitHub 的 PR 页面会提示存在冲突。

> [!CAUTION]
> **重点：冲突时先停手，不要强制推送，也不要盲目选择“保留我的全部更改”。** 不要手工编辑 `.uasset` / `.umap`，也不要为了消除冲突而删除整个目录或重建仓库。

处理原则：

1. **文本文件冲突**（`.cpp`、`.h`、`.md`、`.json` 等）：用 VS Code 打开冲突文件，找到 `<<<<<<<`、`=======`、`>>>>>>>` 标记，根据双方意图手工合并，删除标记并保存。然后按 GitHub Desktop 提示完成合并和提交。
2. **二进制资产冲突**（`.uasset`、`.umap`、图片、模型等）：Git 无法自动合并。通常需要决定保留其中一版，然后在 UE 里把另一版的修改重新做一遍。把双方改动和截图发给维护者，一起确定方案。
3. 如果冲突涉及大量资产或你无法判断，直接保留现场并求助；不要为了“让冲突消失”而删除整个 `Content` 目录或重建仓库。

> [!TIP]
> **推荐用 AI 助手帮你分析冲突。** 把完整冲突提示、分支名、冲突文件列表，以及你原本想改什么交给 AI，请它先判断是文本冲突还是二进制资产冲突，再给一次一步的处理建议。AI 可以帮助比较文本差异、解释冲突原因；但**不要让它直接改 `.uasset` / `.umap`**，二进制文件保留哪一版必须由你和维护者决定。

### 7.7 多人任务示例

```text
A：负责设置菜单中文文案
  分支 codex/a-settings-text
  修改 DT_Localization 中相关行，提交 PR

B：负责 Swift 推进器数值
  分支 codex/b-swift-thrust
  修改 Data Asset / 示例，提交 PR

两人都先基于最新 main 开工。
A 合并后，B 从新的 main 同步，再更新自己的 PR。
```

如果两项任务都要改同一张 `DT_Localization`，则不要同时进行；让一人改完并合并，另一人再基于新版本继续。

---

## 8. 项目规则与安全边界

### 8.1 资产与 Git LFS

- `.gitattributes` 已规定 `.uasset`、`.umap`、`.ubulk`、`.uexp`、图片、音频、视频等走 Git LFS，合作时**不要自行删除或重写这些规则**。
- 新文件类型如果不在现有 LFS 规则里（例如新的音频或模型格式），先问维护者，再决定是否更新规则。
- 不要在 GitHub 网页上上传 UE 资产或用网页编辑二进制文件。网页上传不会替代本地 Git LFS 流程，而且有大小限制。
- 不要在没确认的情况下运行 `git lfs migrate`、清理历史或改写已发布提交。
- 不要提交 `Binaries/`、`Intermediate/`、`Saved/`、`DerivedDataCache/`、`.vs/`、`*.sln`、`Builds/`、`LocalArtifacts/` 等内容。
- 不要使用强制添加的方式提交被忽略的目录。确实需要纳入版本管理时，先与维护者确认。

### 8.2 公共仓库与许可

> [!WARNING]
> **重点：公开仓库不是私人草稿本。** 提交前先检查有没有把密码、令牌、内部信息或未授权素材带进去；已经公开的内容可能被下载、缓存或出现在历史里。

当前仓库是公开仓库。请把提交和 PR 都视为**公开且可能长期保留**：

- 不提交密码、访问令牌、内部服务器信息、他人的个人信息或其他凭据。
- 不提交未取得发行许可的第三方商业素材、外部模型、音效或字体。
- 不把 UE 引擎本体、购买来的插件或授权素材包直接塞进仓库。
- 使用外部素材时，记录来源、许可证和可复现的源文件，具体按 [协作与规范手册](BuiltToBreak-Collaboration-Standards.md) 处理。

### 8.3 命名、文本和资产

- 存档和重建数据统一叫 **Design**；UE 脚本资产叫 **UE Blueprint**，使用 `BP_` 前缀。
- 新提交标题以 `Summary: ` 开头。
- 界面翻译只维护 `/Game/BTB/Data/UI/DT_Localization`，不要在其他地方另建翻译表；具体步骤见 [V3 复盘](DemoV3-Foundation.md)。
- 常见资产前缀：`SM_` 网格、`M_` 材质、`MI_` 材质实例、`T_` 贴图、`NS_` Niagara、`S_` 音频、`BP_` Blueprint、`WBP_` Widget、`DT_` DataTable、`DA_` DataAsset。
- 移动或重命名 UE 资产前先搜索引用，使用编辑器内的移动/重命名功能；批量移动前先确认不会破坏引用。
- 不修改与当前任务无关的资产、配置或历史规划文档。

### 8.4 验证

按改动类型选择相称的验证，不要只写“应该没问题”：

| 改动 | 至少验证什么 |
|---|---|
| 文档 | 链接、路径、版本号和描述是否与当前文件一致 |
| UI 文案 | 打开对应界面，检查中英文和实际布局 |
| 资产 | 在 Editor 中加载、保存、重新打开；必要时进入真实入口和 PIE |
| C++ | 编译 Editor，运行任务相关的测试和真实入口 |
| 玩法 | 通过游戏实际入口检查，不只用数据读取或空场景自动化代替 |

当前自托管的 UE GitHub Actions 检查已停用。**PR 上没有报错不等于验证通过**；请按照项目文档验证，并在 PR 中说明验证范围。不要为了提交一个小改动而默认运行整套重型验证，除非任务需要。

---

## 9. 常见问题排查与 AI 助手

下表可以先帮你快速定位常见问题；如果症状不匹配，或者看完仍不知道下一步，先让 AI 助手按本节的提示词带你排查。

| 现象 | 常见原因 | 处理方法 |
|---|---|---|
| 提示 `git: command not found` | Git 未安装或终端未刷新 | 安装 Git for Windows，关闭并重新打开 Git Bash |
| 提示 `git-lfs` 不存在 | 未安装 Git LFS | 安装 Git LFS，重开终端，执行 `git lfs install` |
| 克隆卡住或中途失败 | 网络不稳，或项目约 174 MiB 的 LFS 资源未下完 | 先看仓库能否 `git status`；能识别就先补 LFS，否则按 [4.4 节](#44-克隆中断与网络不稳时的备选方式) 分步克隆或使用种子包；不要反复点 Clone |
| 克隆后模型或贴图缺失 | LFS 资产没有下载完 | 执行 `git lfs install`、`git lfs pull`；确认 GitHub Desktop 中没有未完成的下载 |
| `.uasset` 只有几 KB 或无法打开 | 文件可能是 LFS 指针 | 按上一条检查；如果是从网页 ZIP 下载的，改用 GitHub Desktop 重新克隆 |
| 打开工程提示引擎版本不匹配 | 本机没有 5.9.0 或版本不对 | 安装正确的 UE 5.9.0；不要选择升级工程 |
| 提示模块缺失或需要重新编译 | 首次打开、未安装 C++ 工具链 | 安装 Visual Studio C++ 工作负载并编译；保留完整报错 |
| 提交按钮不可用 | 没有改动，或未设置 Git 作者 | 检查 Changes 和 **File → Options → Git** |
| 提交被拒绝，提示 `Summary:` | 提交标题缺少固定前缀 | 把 Summary 改成 `Summary: 描述`；尚未推送的提交可撤销后重做 |
| `Push rejected` 或分支落后 | 远端 `main` 有新提交 | 先 Fetch / Pull，按提示同步；不要 force push |
| PR 提示冲突 | 同一内容被不同分支修改 | 按第 7.6 节处理；二进制资产先停止，联系维护者 |
| Changes 中出现 `Binaries/`、`Saved/` | 忽略规则被改动，或文件被强制加入 | 不要提交；告诉维护者检查 `.gitignore` 和暂存状态 |
| 登录或推送提示权限失败 | 未接受邀请、登录账号不对或没有写权限 | 确认 GitHub 账号和 Collaborator 权限；重新登录 GitHub Desktop |
| LFS 报配额或带宽错误 | GitHub LFS 存储/下载额度问题 | 不要强制推送或删除历史；把完整报错发给维护者 |
| 克隆后大量文件显示改动 | 换行符或本地配置异常 | 检查 `core.autocrlf`；不要一次性提交所有文件，先求助 |

### 卡住了？推荐先用 AI 助手

新手最常见的卡点——看不懂 LFS 报错、权限提示、合并冲突、`Push rejected`、编译日志，或者不知道该点哪个按钮——都很适合先让 AI 助手帮你分析。**推荐把 AI 当作“第一响应者”：先让它解释发生了什么，再决定下一步。**

如果希望 AI 直接查看或操作当前编辑器，可以选择配置第 5.5 节的 Unreal MCP；没有连接 MCP 也完全可以用 AI 分析报错、日志和操作步骤。

先把这些信息准备好：

- 完整报错或提示（优先复制文字，截图也可以）
- 当前分支（GitHub Desktop 顶部会出现）
- 你刚刚做了什么（点了哪个按钮、执行了什么命令）
- 你原本想完成什么
- 已经尝试过什么
- 涉及 UE 或编译时，补充 Windows / UE / Visual Studio 版本

> 粘贴前先去掉密码、令牌、私人邮箱、本机用户名和敏感路径；截图也请先遮挡这些信息。

可复制的提示词：

```text
你是我的 Git / Unreal Engine 新手助教，我在参与 Built to Break 项目，请用中文帮我。

我想完成：
当前分支：
我刚刚做了什么：
完整报错或提示：
我原本期望：
我已经尝试过：

请按下面方式回答：
1. 先用简单的话判断问题类型并解释原因；
2. 告诉我现在应该做什么，哪些操作不要做；
3. 每次只给一个步骤，并说明完成后如何确认；
4. 缺少信息时先问我，不要猜；
5. 优先参考仓库中的 AGENTS.md、Docs/BuiltToBreak-Onboarding.md 和 Docs/BuiltToBreak-Collaboration-Standards.md；如果没有读到这些文件，请明确说明，不要编造项目规则；
6. 不要建议强制推送、硬重置、删除 .git、丢弃未提交修改或改写已发布历史；如果确实涉及风险，先解释风险并给出安全替代方案。
```

- **LFS 问题**：附上 `git lfs status` / `git lfs ls-files` 的完整输出，以及哪个模型或图标缺失。
- **权限问题**：说明是否收到并接受了邀请、是否能 clone/pull、是否只有 push 失败、有没有创建 Fork。
- **冲突问题**：附上完整冲突提示、冲突文件列表，以及你本来想修改什么。

**AI 特别适合帮你：**

- 解释报错、界面术语和命令的作用；
- 判断是 LFS、登录/权限、分支同步、冲突还是编译问题；
- 给出一次一步的排查流程；
- 起草提交标题和 PR 说明（但“已验证”必须是真的运行验证过）。

**AI 不能替你：**

- 接受 GitHub 邀请、添加 Collaborator 或修改仓库权限；
- 恢复已经点过 **Discard all changes** 的未提交修改；
- 直接合并 `.uasset` / `.umap` 等二进制资产；
- 代替你打开编辑器、运行 PIE 或判断资产是否可用。

> [!CAUTION]
> **不要让 AI 替你执行破坏性操作。** 如果它建议 `git push --force`、`git reset --hard`、`git clean -fd`、`git checkout -- .`、`git restore .`、删除 `.git`、`git lfs migrate`、直接编辑二进制资产或点 **Discard all changes**，先停下，把建议原文发回给它并问：“这会不会丢数据？有没有不改写历史的做法？”仍然不确定就找维护者。
>
> 如果你使用的 AI 工具可以直接操作文件或仓库，先让它只分析、给计划，不要未经你确认就执行 push、merge、reset、clean 或删除操作。AI 可能会一本正经地给出错误命令，甚至编造不存在的选项；第一次看到新命令时，先让它解释每一步，一次只执行一步，执行后再检查结果。

### 需要找维护者时，这样说明

如果 AI 带你排查后仍没有解决，或者问题涉及仓库权限、许可证、二进制资产取舍、历史改写，请保留现场并联系维护者。如果 AI 的建议和项目文档冲突，以项目文档和源码为准。如果已经问过 AI，请把它给出的关键建议和你实际执行后的结果一并说明，避免重复排查。

```text
我在做什么：
当前分支：
我期望看到：
实际看到：
完整报错或截图：
已经尝试过的操作：
AI 给出的建议 / 已执行的结果：
相关分支 / 提交 / PR：
本机系统与 UE 版本：
```

如果 UE 报错，优先提供 `Saved/Logs/` 中对应的日志。**不要发送 GitHub 密码或个人访问令牌。**

---

## 10. 第一次开工前的自查

- [ ] 已接受 Collaborator 邀请，或已知道如何用 Fork 提交 PR。
- [ ] 已安装 GitHub Desktop、Git for Windows、Git LFS 和 UE 5.9.0。
- [ ] Git 的作者名和邮箱已设置，`git lfs version` 正常。
- [ ] 已用 GitHub Desktop 克隆仓库，并初始化 Git LFS。
- [ ] `git status` 干净，`git lfs ls-files` 能列出资产。
- [ ] 已按第 4.3 节启用提交标题检查 hook（推荐）。
- [ ] 已用 UE 5.9.0 打开工程，能看到主菜单和游戏入口。
- [ ] 知道 **Editor Preferences** 是本机设置、**Project Settings / Plugins** 是共享设置；没有改动 Fab 或提交本机生成配置。
- [ ] 已读过 [AGENTS](../AGENTS.md)、[协作与规范手册](BuiltToBreak-Collaboration-Standards.md) 和 [UE 开发说明](../DEVELOPMENT-UE.md) 的当前部分。
- [ ] 知道不许使用 Download ZIP、网页上传 UE 资产、强制推送和 **Discard all changes**。
- [ ] 已从最新 `main` 开始工作，知道如何提交、推送 `main` 或创建 PR。
- [ ] 遇到 LFS、权限或冲突问题时，知道如何向 AI 助手提供完整信息，并在执行前复核建议。

---

## 11. 延伸阅读

### 项目文档

- [AGENTS.md](../AGENTS.md)：项目约束和发布验收要点。
- [UE 开发说明](../DEVELOPMENT-UE.md)：当前试玩版、建造工坊、探索、Meridian 攻城、验证入口。
- [协作与规范手册](BuiltToBreak-Collaboration-Standards.md)：提交、分支、LFS、资产、验证和交付规范。
- [按功能维护美术资产](Art-Gameplay-Organization.md)：美术目录、命名和资产验证。
- [试玩版 V3 故障复盘](DemoV3-Foundation.md)：真实故障案例和验收方法，适合理解为什么要按入口验证。
- [世界观与设计基准](BuiltToBreak-World-Bible.md)：世界观、命名体系与文案参考；其中旧阶段安排不构成当前门槛。

### Git / GitHub 官方资料

- [GitHub Desktop 下载](https://desktop.github.com/)
- [GitHub Desktop：克隆仓库](https://docs.github.com/en/desktop/adding-and-cloning-repositories/cloning-a-repository-from-github-to-github-desktop)
- [GitHub Desktop：配置 Git 身份](https://docs.github.com/en/desktop/configuring-and-customizing-github-desktop/configuring-git-for-github-desktop)
- [Git LFS 简介](https://docs.github.com/en/repositories/working-with-files/managing-large-files/about-git-large-file-storage)
- [Git for Windows 下载](https://git-scm.com/downloads/win)
- [Git LFS 官网](https://git-lfs.com/)

### Unreal Engine 官方资料

- [Unreal MCP in Unreal Editor](https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor?lang=zh-CN)：UE 5.9 自带的 Unreal MCP，含插件、服务器、客户端配置和安全说明。

---

**最后提醒**：遇到不确定的 Git 状态，先保存现场、截图和日志，再问人。保住你的修改，比立刻让仓库“变干净”更重要。
