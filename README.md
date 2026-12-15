# TYcapture-AI

TYcapture-AI 是 Windows x64 摄像头采集工具，支持多路预览、截图、录像和本机 Agent。使用说明可从程序的帮助菜单或 `F1` 打开。运行 `Setup` 后可从桌面或开始菜单启动，也可解压 `Portable` 包直接运行。 [下载和更新](https://github.com/hoursjl/TYCapture-AI/releases/latest)

## 在线更新

在程序内选择 **帮助 → 检查更新**。确认后程序后台下载安装包并核对 SHA-256。安装向导沿用首次选择的目录，原位替换程序并保留开始菜单入口。发现 TYcapture-AI 正在运行时会提示，可选择自动关闭。请先结束录像和截图任务。从便携版迁移后可从开始菜单快捷方式启动安装版。当前安装包使用 SHA-256 完整性校验，Windows 可能提示发布者未知。

## 构建与发布

- 安装 Visual Studio 2022 Build Tools 的 C++ x64 工具链及 Windows SDK，在仓库根目录运行 `build.bat`。便携 EXE 输出至 `build`。
- 用 Inno Setup 6.4.3 的 `ISCC.exe` 运行 `./installer/package-release.ps1 -Compiler <ISCC.exe 路径>`，生成安装包、便携 ZIP 和 `update-windows-x64.txt`。新版本应同步更新 `src/version.h`、适用的用户文档、`assets/help/manual-version.txt` 和 `CHANGELOG.md`。
- 推送与程序版本一致的 `vX.Y.Z` 标签后，GitHub Actions 从该标签检出源码并构建。安装包、便携包和更新清单齐全后才发布 Release。

高亮 LED 可从主界面 **属性** 或 **视图 → 预览明暗** 将软件 Gamma 降至 0.10、白场亮度降至 5%。原厂页面可从 **属性 → 驱动属性** 打开。 [用户手册](assets/help/TYcapture-AI-manual.docx)
