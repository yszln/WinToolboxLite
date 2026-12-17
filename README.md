# WinToolboxLite

纯 C 编写的轻量 Windows 工具箱基座。工具各自放在独立仓库，基座从 GitHub Release 下载它们，并以子进程的方式运行。

## 功能

- 托盘图标只有一个，右键菜单按工具显示版本、状态，并可启动、停止、打开、执行工具动作。
- 工具面板列出所有工具的状态、已装版本和最新版本，可启动/停止、安装/更新、打开，也可以检查更新。
- 更新是手动的：点击「检查工具更新」或「检查基座更新」才会访问 GitHub。检查和下载在后台线程执行，不阻塞界面。
- 运行中的工具退出时会一并关闭，下次启动时恢复上次的启动状态。

## 已接入的工具

| 工具 | 仓库 | 下载的资源 |
| --- | --- | --- |
| CNLaunch | yszln/CNLaunch | `CNLaunch-<版本>-portable.exe` |
| KeepScreen | yszln/WinKeepScreen | `KeepScreen.exe` |

工具列表在 `src/tools/registry.c` 中定义。

## 工具需要满足的约定

基座通过命令行和窗口消息控制工具，工具需要支持以下内容：

- 启动参数 `--embedded`：不创建托盘图标。
- 主窗口的类名与 `registry.c` 中的 `main_class` 一致。主窗口是顶层窗口，收到 `WM_CLOSE` 时退出。
- 注册消息 `WinToolboxLite.Open`（打开窗口），以及 `registry.c` 中列出的动作消息。

## 文件位置

- 设置：`%APPDATA%\WinToolboxLite\toolbox.ini`
- 已安装的工具：`%LOCALAPPDATA%\WinToolboxLite\tools\<工具>\`

## 构建

需要 MinGW-w64（gcc、windres、make），例如 w64devkit 或 MSYS2 UCRT64：

```
make
```

输出为 `build/WinToolboxLite.exe`。

## 发布

版本号写在 `src/version.h` 的 `APP_VERSION` 中。打 tag `v<版本>`（例如 `v0.1.0`）后，GitHub Actions 会检查 tag 与版本号一致，构建并发布 `WinToolboxLite.exe`。

## 图标

`assets/icon.ico` 为多尺寸图标（16 至 256 像素）：深蓝色圆角底、白色工具箱，右上角的琥珀色闪光表示「轻量」。
