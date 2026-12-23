# 学马原生 MOD 管理页 · RC5 Native

安装 `xinput1_3.dll` 和 `gakumas-mod\gmi_shaders.bundle`。保留现有配置、MOD 和原生物理底模。管理页使用客户端自己的控件，不需要 gmi_manager.bundle 或额外的 Unity 工程。

## 页面与事件

1. 从主页菜单点击「MOD 管理」。管理器通过 Resources.Load 读取设置页预制体，单独克隆 ScreenCanvas。不会创建 SettingTopScreenPresenter，也不查找或修改当前的系统设置页。
2. 在未激活的克隆中移除配置页和旧的绑定，创建服装和发型两张 CampusSimpleTabPage。使用首尾原生按钮，按实际栏宽均分。克隆的 CampusVerticalScrollView 填入独立的 MOD 行，行样式取自原生开关模板。
3. CampusSimpleTab 负责切换效果，CampusButtonBase 和 SwitchButton 处理点击、音效与开关动画。Runtime API v1 提供 MOD 状态，输入结束后校验开关，遇到写入失败或冲突时恢复实际值。
4. 底部栏复制当前 OutGameFooter 的 Canvas。返回关闭本页，主页、帮助和全局菜单请求交回客户端。返回后不重载设置，不恢复或改写游戏偏好。
5. 页面退出时销毁独立根节点，释放本次打开保留的托管句柄。模板结构不匹配时停止构建，保留正常菜单。

## 切换与重载

列表副标题显示角色和原版服装或发型名称。未穿戴的目标在下次加载时应用。切换当前目标时，整对象和物理融合 MOD 优先在同一角色上恢复网格、骨骼和材质。需要重建时，主页和换装预览使用各自的角色加载接口。只有尝试重载后仍未通过检查才提示重新进入换装。配置错误和写入失败会单独显示。

## 验证

[控件检查工具](tools/check_native_screen.py) 使用 UnityPy 读取本机 DMM 游戏数据，参数为 gakumas_Data 目录。离线检查覆盖资源路径、原生类、开关时间轴和底部栏结构。原生组件的动画、声音和异步回调需要在客户端验收。

默认 `logLevel` 为 `error`。排查时可临时设为 `info`，重启游戏后在 `gakumas-mod\mod-manager.log` 查找 `ready switches=`、`setModEnabled succeeded` 和 `actor reload verified`。写入失败和角色重载失败会在默认等级记录。界面布局、缩略图绑定和逐次切页不再输出。

在 `gakumas-mod\mod-plugin.log` 中，`hotInstances` 表示直接更新的实例数，`sameActor` 表示在原角色上恢复的实例数。两者为零时先确认是否穿戴目标，再查管理器日志判断异步重建是否通过网格检查。仅凭开关保存成功无法确认画面已切换。皮肤 Ramp 的实际修复、恢复和失败会在默认等级记录，正常同步不记为修复。

具体步骤见 [UI 验收](docs/UI_FLOW.md)。
