# Gakumas 游戏内 MOD 管理器 · RC5

管理器和 Runtime 编译在同一个 `xinput1_3.dll` 内。RC5 使用自己生成的 Unity UGUI 预制体，不需要打开设置页。保留 RC4 的 MOD 格式、冲突处理和运行时热更新语义。

## 安装与使用

更新游戏根目录的 `xinput1_3.dll` 和 `gakumas-mod` 下的 `gmi_manager.bundle`、`gmi_shaders.bundle`。保留已有配置和 mods。通过 DMM 启动游戏，在主页菜单打开「MOD 管理」。点底部「服装」「发型」切换分类，开关旁会显示需要重启、配置错误或目标冲突等状态。点击右上角「返回」关闭。

## 代码边界

- [CampusUiProbe.cpp](src/CampusUiProbe.cpp) 负责菜单按钮、通用 Unity 接口解析、游戏内名称与缩略图，以及开关结果。入口使用普通菜单按钮，按实例识别并消费点击。
- [ManagerScreen.inl](src/ManagerScreen.inl) 创建独立覆盖层。主菜单留在底层，关闭时销毁该层并释放本次打开所持的对象句柄。列表按快照建立，两页各自保留滚动位置。标题和目标文字禁用富文本。
- [BuildManager.cs](unity/BuildManager.cs) 生成页面、开关和滚动区。每个按钮只向本页的信号对象写入点击。输入更新后检查公共标志，有点击时才查找对应行。菜单上的文字提供字体，缩略图不可用时显示类别占位。
- `RuntimeClient` 通过 API v1 读取快照、请求变更和回读状态。管理器不写模型或配置文件。预制体缺失或损坏时保持原菜单，不改造系统设置。
- RC4 的设置页实现可从提交 `4bd864c` 查阅。旧版签名和研究资料仅供历史排查。

## 重建与测试

常规编译直接使用仓库中的 UI bundle，无须安装 Unity。修改预制体后，在 PowerShell 7 运行 `manager\unity\Build.ps1`，可用 `-Editor` 指定 Unity 6000.0.67f1 的 Unity.exe。脚本在 build 下创建隔离工程，构建后回读并验证事件目标、射线命中、左右键隔离、空页和长列表，成功后更新 packaging。测试需要图形设备。普通 MOD 作者不用执行这一步。

管理器日志位于 `gakumas-mod\mod-manager.log`。将已有配置的 logLevel 设为 info 可查看 `independent RC5 UI installed`、`independent canvas ready`、`independent screen closed`。错误默认可见。模型与物理仍记录到 `mod-plugin.log`。

具体实机步骤见 [UI 验收](docs/UI_FLOW.md)。
