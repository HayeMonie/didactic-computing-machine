# 王冠短赛工坊跨电脑测试包

适用于 Windows 64 位，使用 Unreal Engine 5.9。C++ 编译需要 Visual Studio 2022 或相应 Build Tools，安装 MSVC x64/x86 工具和 Windows SDK。通过 Visual Studio Installer 配置时，可选择「使用 C++ 的游戏开发」工作负载并确认相关组件已安装。

1. 将 ZIP 完整解压到可写目录。
2. 双击项目目录中的 Launch-CrownSprintWorkshop.cmd。脚本查找 Epic Launcher 登记的 UE 5.9，也接受环境变量 CROWN_UE_ROOT 指定的 UE 5.9 安装目录。若未找到，可在窗口中直接输入，例如 `D:\Epic Games\UE_5.9`。
3. 首次运行会编译 Win64 Development Editor。打开 Unreal Editor 后，点击「运行」（Play）进入默认地图 Bog。后续重新启动前，先保存并关闭之前打开的同一个工程。
4. 回到机台准备区后，按 F5 预览弹簧传送槽，按 F6 进入无限道具模式，按 F7 打开弹珠工坊，按 F9 打开赛道工坊。

包内包含工程描述、配置、C++ 源码及工程 Content 中的地图、材质、模型、贴图和卡牌资源。首次启动会生成编译产物和本机缓存。工坊存档从空白开始。
