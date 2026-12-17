# WinToolboxLite

纯 C 编写的轻量 Windows 工具箱基座。工具各自放在独立仓库，基座从 GitHub Release 下载它们，并以子进程的方式运行。基座是所有工具下载、安装、更新的唯一入口。

## 功能

- 托盘图标只有一个。右键菜单按工具显示版本和状态，可以启动、停止、打开，执行工具动作。
- 工具面板列出所有工具的状态、已装版本和最新版本，可以启动或停止、安装或更新、打开，也可以检查更新。
- 更新是手动的：点击「检查工具更新」或「检查基座更新」才访问 GitHub。检查和下载在后台线程执行，不阻塞界面，多个请求排队执行。
- 运行中的工具在基座退出时一起关闭。下次启动时恢复上次的启动状态。

## 工具列表（tools.ini）

工具不写死在代码里。程序目录下的 `tools.ini` 定义了工具列表，修改后重启基座即可生效：

```ini
[toolbox]
tools=cnlaunch,keepscreen          ; 工具 id，按显示顺序排列
repo=yszln/WinToolboxLite          ; 基座自己的发布仓库（检查基座更新用）
asset_prefix=WinToolboxLite-Setup- ; 基座安装包的资源名前缀和后缀
asset_suffix=.exe

[cnlaunch]                         ; 每个工具一个以 id 命名的分节
name=CNLaunch
desc=...
repo=yszln/CNLaunch
asset_prefix=CNLaunch-             ; 按前缀和后缀匹配 Release 资源
asset_suffix=-portable.exe
exe=cnlaunch.exe                   ; 安装后的文件名
main_class=CNLaunchWnd             ; 主窗口的窗口类名
action1_label=快捷键管理...         ; 托盘菜单里的动作（最多 4 个）
action1_message=WinToolboxLite.Settings

[keepscreen]
repo=yszln/WinKeepScreen
asset_name=KeepScreen.exe          ; 也可以按完整资源名匹配
...
```

`tools.ini` 使用 UTF-8 编码。

## 目录结构

安装后，工具放在程序目录下的 `tools` 文件夹中：

```
%LOCALAPPDATA%\Programs\WinToolboxLite\
  WinToolboxLite.exe
  tools.ini
  tools\
    cnlaunch\cnlaunch.exe
    keepscreen\KeepScreen.exe
```

用户设置保存在 `%APPDATA%\WinToolboxLite\toolbox.ini`。

## 工具需要满足的约定

基座通过命令行和窗口消息控制工具。工具需要：

- 支持启动参数 `--embedded`，此时不创建托盘图标。
- 主窗口是顶层窗口，窗口类名与 `tools.ini` 中的 `main_class` 一致，收到 `WM_CLOSE` 时退出。
- 注册消息 `WinToolboxLite.Open`（打开窗口），以及 `tools.ini` 中列出的动作消息。
- 每个发布版本的 Release 中包含可直接运行的 exe，资源名与 `tools.ini` 中的规则匹配。

## 构建

需要 MinGW-w64（gcc、windres、make），例如 w64devkit 或 MSYS2 UCRT64：

```
make
```

输出为 `build/WinToolboxLite.exe`，同时把 `tools.ini` 复制到 `build/`。

## 安装包

安装包使用 Inno Setup 6 构建，每用户安装，不需要管理员权限：

```
iscc /DAppVersion=0.1.0 installer\WinToolboxLite.iss
```

输出为 `dist/WinToolboxLite-Setup-<版本>.exe`。卸载时会删除 `tools` 文件夹。

## 发布

版本号写在 `src/version.h` 的 `APP_VERSION` 中。打 tag `v<版本>` 后，GitHub Actions 检查 tag 与版本号一致，构建并发布安装包。

## 图标

`assets/icon.ico` 为多尺寸图标（16 至 256 像素）：深蓝色圆角底，白色工具箱，右上角的琥珀色闪光表示「轻量」。
