gakumas-mod-runtime
===================

学园偶像大师 DMM Windows 版的 AssetBundle Mod 运行库，内含游戏内 Mod 管理界面。

安装
----

把本压缩包的内容解压到**游戏根目录**（`gakumas.exe` 所在的目录），解压后应该是：

    <游戏目录>\xinput1_3.dll
    <游戏目录>\gakumas-mod\config.json
    <游戏目录>\gakumas-mod\gmi_manager.bundle
    <游戏目录>\gakumas-mod\gmi_shaders.bundle

项目与第三方许可说明位于压缩包根目录的 `LICENSE`、`third-party-notices.md` 和
`licenses\`。这些文件不影响运行，重新分发本包时必须一并保留。

升级时同时更新 xinput1_3.dll 和上面两个 bundle。gakumas-mod\config.json 若已存在
请勿覆盖，那是你自己的设置。

Mod 放在：

    <游戏目录>\gakumas-mod\mods\<mod-id>\
        mod.json
        your-mod.bundle

组合底模还需要同目录的 your-mod.bundle.native.bundle。请使用同一次导出的三个文件。
普通 MOD 沿用原文件。更换物理结构后请完全退出游戏，再通过 DMM 启动。
日志中 Applied native base 表示已应用，BodyRamp 的 cache=hit 表示复用。
出现 Missing or empty native base 时，请检查是否漏装或重命名了第二个 bundle。

启动游戏后从主页菜单进入「MOD 管理」，在服装或发型页切换开关，点右上角「返回」关闭。
无需先打开系统设置。若页面无法打开，请检查 gmi_manager.bundle 和 gakumas-mod\mod-manager.log。

config.json
-----------

两个键，都可以省略：

    modManagerUi  游戏内管理界面开关，默认 true。写 false 只关界面，
                  Mod 替换照常工作。
    logLevel      "info" / "warn" / "error"，默认 "error"。
                  出问题时改成 "info" 再复现一次，然后看日志。

日志在 `<游戏目录>\gakumas-mod\` 下的 `mod-plugin.log` 和 `mod-manager.log`。
无论等级如何，每次启动都会写一行 `[BOOT]`，里面有版本号——报问题时请附上它。
如果连这一行都没有，说明 DLL 根本没被加载。

卸载
----

删掉 `xinput1_3.dll` 即可。`gakumas-mod\` 目录可以保留，里面是你的 Mod 和设置。
