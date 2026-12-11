# 王冠短赛工坊 · Crown Sprint Workshop

**简体中文** · [English](README.en.md) · [日本語](README.ja.md)

基于 Unreal Engine 5.9 的 Windows 3D 弹珠竞速与关卡创作工程，项目名为 `KaijiPachinko3D`。默认地图 **Bog（沼泽）** 是一台立式多层弹珠机。玩家在开赛前布置机关、选择关注的弹珠，开闸后观看 15 颗弹珠通过轨道、转盘和王冠终盘。命运卡、主动技能和无限道具模式提供额外的干预方式。

工程内置两个创作工具。**弹珠工坊**用于设计弹珠外观、尾迹与物理属性，并将作品编入参赛阵容。**赛道工坊**用于搭建多层机关、调整参数、试跑，并将关卡保存到本机关卡库或导出为 `.bogcourse` 文件分享。

## 启动与试玩

1. 准备 Windows 64 位、Unreal Engine 5.9，以及带可用 MSVC x64/x86 工具链和 Windows SDK 的 Visual Studio 或 Build Tools。
2. 从工程根目录运行 `Launch-CrownSprintWorkshop.cmd`。脚本会定位 Epic Games Launcher 登记的 UE 5.9，编译 `Win64 Development Editor`，再启动编辑器。也可用环境变量 `CROWN_UE_ROOT` 指定引擎安装目录。
3. 在编辑器里打开 `Bog` 地图并点击 **运行（Play）**。若试玩先打开弹珠工坊，关闭工坊即可回到机台准备区。

| 按键 | 操作 |
| --- | --- |
| `Enter` / `Space` | 在普通准备区开始倒计时，随后开闸竞速 |
| `V` | 在普通准备区启动试跑 |
| `F5` | 预览王冠终盘的弹簧传送槽 |
| `F6` | 切换无限道具模式 |
| `F7` | 打开弹珠工坊 |
| `F9` | 打开赛道工坊 |

`F5`、`F6`、`F7` 和 `F9` 在试玩中的准备阶段使用。跨电脑启动细节见 [START-HERE.md](START-HERE.md)。

## 工程组成

工程注册了一个 UE C++ 运行时模块 `KaijiPachinko3D`。下表按玩法和工具拆分职责。`APachinkoGameMode` 驱动准备、倒计时、竞速与结算，`APachinkoMachine` 构建机台和物理场景。两个工坊使用 Slate 接入游戏视口。其中，赛道工坊的 `FTrial` 使用自己的固定步长模拟，主赛通过 UE 物理组件运行。

```mermaid
flowchart TD
    Map[默认地图 Bog] --> Mode[APachinkoGameMode]
    Mode --> Machine[APachinkoMachine 与主赛物理]
    Mode --> Rules[卡牌与道具效果]
    Mode --> Display[镜头、HUD 与声光反馈]
    Mode --> Marbles[弹珠工坊]
    Marbles --> Roster[本地弹珠库与参赛阵容]
    Roster --> Mode
    Mode --> Courses[赛道工坊]
    Courses --> Trial[3D 预览与固定步长试跑]
    Courses --> Store[本地关卡库与 bogcourse 文件]
```

| 功能 | 代码与资产 | 交给 AI 的开发任务 | 验收方式 |
| --- | --- | --- | --- |
| 主赛流程 | [`PachinkoGameMode.cpp`](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp)、[`Bog.umap`](Content/Maps/Bog.umap) | 把备赛、倒计时、开闸和结算写成有明确转换条件的状态机。为每个阶段确定输入、弹珠生成时机和重开时需要清理的状态。 | 从准备区开赛并完成结算，再重开一局。检查弹珠数量、排名和上一局状态。 |
| 机台、轨道与弹珠物理 | [`PachinkoMachine.cpp`](Source/KaijiPachinko3D/Private/PachinkoMachine.cpp)、[`PachinkoGameMode.cpp`](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp) | 先实现从出球口到终点的最小可跑路径，再按区段添加导轨、转盘、挡板等机关。让 AI 说明坐标转换、碰撞通道、尺寸单位和每个机关的受力方式。 | 用相同种子对比修改前后的赛况。检查球体卡住、穿模、窄口堵塞和终点漏判，保留复现场景。 |
| 王冠终盘与传送槽 | [`SpringPortalCourse.cpp`](Source/KaijiPachinko3D/Private/SpringPortalCourse.cpp)、[`SpringPortalCourseDefinition.h`](Source/KaijiPachinko3D/Public/SpringPortalCourseDefinition.h)、[`CourseModules/Finale`](Content/CourseModules/Finale) | 将弹簧推力、风场和传送门位置放入 `UDataAsset`，由 Actor 消费同一份配置，分别接入 F5 预览与正式终盘。 | 在 F5 预览里放球并重置，再验证正式比赛能进入和离开该模块。检查连续进门时的行为。 |
| 命运卡与主动技能 | [`PachinkoRogue.cpp`](Source/KaijiPachinko3D/Private/PachinkoRogue.cpp)、[`PachinkoSkill.cpp`](Source/KaijiPachinko3D/Private/PachinkoSkill.cpp)、[`FateCards`](Content/FateCards) | 先定义卡牌 ID、触发条件、目标、持续时间和恢复规则。再接入卡牌数据、效果逻辑、HUD 和卡图。 | 分别验证选卡、合法与非法目标、效果到期和换局复位，确认实际效果与卡面描述一致。 |
| 无限道具 | [`BogInfiniteItems.h`](Source/KaijiPachinko3D/Public/BogInfiniteItems.h)、[`PachinkoInfiniteItems.cpp`](Source/KaijiPachinko3D/Private/PachinkoInfiniteItems.cpp) | 为道具定义摆放、碰撞、拾取或触发、消耗和到期的规则。把摆放校验、可见模型与每颗球的效果状态接起来。 | 在 F6 模式验证放置与撤回、通路检查、道具触发和重开清理。新增道具时同步验证赛道工坊里对应零件的表现。 |
| 弹珠工坊 | [`MarbleWorkshop.h`](Source/KaijiPachinko3D/Public/MarbleWorkshop.h)、[`MarbleWorkshop.cpp`](Source/KaijiPachinko3D/Private/MarbleWorkshop.cpp)、[`SBogMarbleWorkshop.cpp`](Source/KaijiPachinko3D/Private/SBogMarbleWorkshop.cpp) | 分别实现弹珠规格、属性预算、外观预览、Slate 操作、SaveGame 和参赛槽位。让 AI 同时检查预览和主赛使用的属性。 | 设计弹珠、保存并编入阵容，重启后确认作品与槽位可读。检查超出属性预算的输入和启用自定义物理后的效果。 |
| 赛道工坊 | [`SBogCourseEditor.cpp`](Source/KaijiPachinko3D/Private/SBogCourseEditor.cpp)、[`BogCourseEditorData.h`](Source/KaijiPachinko3D/Private/BogCourseEditorData.h)、[`BogCourseEditorCatalog.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorCatalog.cpp)、[`BogCourseEditorScene.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorScene.cpp)、[`BogCourseEditorTrial.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorTrial.cpp) | 先定义工作区、机台和零件的数据，再把目录、参数表、3D 预览和试跑接到同一份零件定义。用最小关卡验证深度、旋转、拾取和碰撞方向。 | 在 F9 添加并调整轨道零件，试跑普通与多层示例。预览与碰撞应对齐，错误深度的终点应判为未命中。 |
| 存档与关卡交换 | [`BogCourseEditorData.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorData.cpp)、[`BogCourseFile.cpp`](Source/KaijiPachinko3D/Private/BogCourseFile.cpp) | 为草稿、发布关卡和版本化 `.bogcourse` JSON 设计保存与校验。要求 AI 用旧存档和损坏输入作为测试数据。 | 验证保存重载、另存副本、草稿与已发布关卡独立、导出再导入，以及对未知版本或非法零件的拒绝。 |
| 镜头、HUD 与声光反馈 | [`PachinkoHUD.cpp`](Source/KaijiPachinko3D/Private/PachinkoHUD.cpp)、[`PachinkoFeedback.cpp`](Source/KaijiPachinko3D/Private/PachinkoFeedback.cpp)、[`PachinkoGameMode.cpp`](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp) | 给 AI 一份事件清单，规定倒计时、碰撞、道具触发和过线时哪些数据应出现在 HUD，哪些事件触发灯光、音效或镜头动作。 | 回放同一类事件，检查反馈时机、读数和遮挡。在不同窗口大小下验证 HUD 与点击区域对齐。 |
| 美术资产与构建 | [`Tripo3D`](Content/Tripo3D)、[`WorkshopUI`](Content/WorkshopUI)、[`PachinkoMaterials`](Content/PachinkoMaterials)、[`PachinkoMaterialCommandlet.cpp`](Source/KaijiPachinko3D/Private/PachinkoMaterialCommandlet.cpp)、[`DefaultGame.ini`](Config/DefaultGame.ini) | 用生成工具制作模型、贴图或界面图，再让编码 AI 统一路径、尺度和材质参数。让 AI 用 UE 编辑器或命令行工具生成 `.uasset`，并检查原始模型和图片是否随包分发。 | 检查模型朝向、比例、碰撞、材质和缺失资源时的日志。验证编辑器构建，并在打包后的程序里打开主地图和两个工坊。 |

## 如何用 AI 从零开发并组装这些模块

下面是一套可复用的开发流程。编码代理负责读写工程、执行构建和测试。图像或 3D 生成工具提供源资产，再由代理经 UE 工具导入和验证。人提供玩法目标、参考风格和验收反馈，AI 可以承担从拆解到集成的实现工作。这节描述一种复现方法，当前仓库可用来对照实际的代码边界和资产路径。

1. **给 AI 玩法说明和验收条件。** 先写一页规则，明确每局从哪里开始、玩家能做什么、怎样判定完成。指定 UE 5.9、Win64、目标地图、坐标单位和需要交付的 C++、资源、配置及测试。视觉需求可附参考图，注明哪些元素要遵循现有项目风格。
2. **先做一条能玩的路径。** 让 AI 从默认地图、`GameMode`、机台 Actor 和最小赛道开始。第一版只需要从放球到过线。确认编译且能在编辑器试玩后，再接入多球、结算、卡牌和道具。每接一项都跑一次正常入口。
3. **逐个模块交付可验证的改动。** 每次让 AI 先读入口代码，说明本模块的数据由谁持有、谁调用、何时初始化和清理。任务里列出正常、边界和失败场景。对源文件、UE 资源与配置的修改一起提交，避免交付一段无法接入当前工程的示例代码。
4. **在引擎里制作和检查资源。** 由 AI 先列出模型、材质、UI 图和数据资产的清单与引用路径。生成源资产后，用引擎工具导入、缩放、配置材质并保存，再实际加载地图。赛道零件同时检查画面、碰撞和试跑。通过文件路径读取的模型或贴图，还要用打包版验证。
5. **让 AI 用构建、日志和画面迭代。** 每个任务先跑编译，再执行相关自动化测试。需要画面或手感时，通过编辑器试玩、截图和日志复核。遇到问题，先固定种子、操作步骤和输入样例，再让 AI 定位最小失败条件并重跑。每轮保留实际命令、结果和未验证的操作。

例如，下面的任务把一个赛道零件从数据定义接到试玩和文件交换，可以直接交给能操作当前仓库的编码代理。

```text
为 UE 5.9 的赛道工坊添加一种只能向前通过的单向挡板。
先读 BogCourseEditorData.h、BogCourseEditorCatalog.cpp、BogCourseEditorScene.cpp、
BogCourseEditorTrial.cpp、BogCourseFile.cpp 和现有测试。列出数据、渲染、碰撞和存档的接线点。

实现零件的默认尺寸、角度、3D 预览、拖动和试跑碰撞。明确哪一侧放行，
并让预览能看出方向。保留已保存零件的编号与读取行为，验证 .bogcourse 往返。

补充可重复的测试，覆盖正向放行、反向阻挡、旋转后方向一致和其他深度不受挡板影响。
运行工程的仅编译脚本和 CrownSprint.CourseEditor 测试组，再在 F9 里复核添加与试跑。
最后列出改动文件、实际执行的命令、测试结果和仍需确认的部分。
```

## 编译与回归验证

在工程根目录的 PowerShell 中运行以下命令进行编译检查。

```powershell
.\Launch-CrownSprintWorkshop.cmd --build-only
```

赛道工坊已有 `CrownSprint.CourseEditor` 自动化测试组，覆盖试跑、立体机关、多层示例、关卡库、工作区、零件目录和文件交换。可在 Unreal Editor 的 **工具 → 测试自动化** 中运行，也可使用下面的命令将报告写入 `Saved/Automation/CourseEditor`。[测试源码](Source/KaijiPachinko3D/Private/BogCourseEditorTests.cpp) · [Epic 测试运行文档](https://dev.epicgames.com/documentation/en-us/unreal-engine/run-automation-tests-in-unreal-engine)

```powershell
$ueRoot = 'D:\Epic Games\UE_5.9' # 改为本机安装路径
$project = (Resolve-Path '.\KaijiPachinko3D.uproject').Path
$report = Join-Path (Get-Location).Path 'Saved\Automation\CourseEditor'
& "$ueRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $project `
  -unattended -nullrhi -nosound -nosplash `
  '-ExecCmds=Automation RunTest CrownSprint.CourseEditor;Quit' `
  "-ReportExportPath=$report"
```

报告用来验证数据和试跑逻辑。Slate 操作、画面、音效与完整竞速需要在有渲染的试玩会话中复核。改动跨模块时，至少从 `Bog` 完成一次开赛、结算、重开，以及 F7 和 F9 的打开与返回。

`GameMode` 还提供几个从 `Bog` 进入游戏时使用的开发参数。AI 可以按改动范围选择对应入口，把输出日志和退出状态纳入验收。[启动参数实现](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp)

| 启动参数 | 检查内容 |
| --- | --- |
| `-BogSeed=6219 -BogSmoke=1` | 使用指定种子自动跑一局，在日志中查看 `BOG SMOKE` 结果。 |
| `-SpringPortalAudit` | 运行弹簧传送槽的自检，在日志中查看 `SPRING PORTAL AUDIT` 结果。 |
| `-BogInfiniteItemsAudit` | 运行无限道具自检，覆盖摆放、触发和比赛状态。 |
| `-BogWorkshopPersistence=write` / `-BogWorkshopPersistence=read` | 分两次启动写入与读取测试存档，查看 `WS PERSIST` 日志。 |
