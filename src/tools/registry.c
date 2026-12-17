/*
 * Tools known to WinToolboxLite. Each tool lives in its own GitHub repository and
 * publishes a standalone exe as a release asset. Add a tool by adding an entry here.
 *
 * The base starts a tool with --embedded (no tray icon), opens it by posting
 * WinToolboxLite.Open, and runs the actions below by posting their messages.
 */
#include "core/tool.h"

static const ToolActionSpec g_cnlaunchActions[] = {
    { L"快捷键管理...", L"WinToolboxLite.Settings" },
    { L"重新扫描应用", L"WinToolboxLite.Rescan" },
    { NULL, NULL },
};

static const ToolActionSpec g_keepscreenActions[] = {
    { L"暂停 / 恢复微移", L"WinToolboxLite.Pause" },
    { L"设置微移间隔...", L"WinToolboxLite.Interval" },
    { NULL, NULL },
};

static const ToolSpec g_cnlaunch = {
    .id = L"cnlaunch",
    .name = L"CNLaunch",
    .desc = L"中文友好的应用启动器，支持拼音搜索，默认热键 Alt+Space",
    .repo = L"yszln/CNLaunch",
    .asset_name = NULL,
    .asset_prefix = L"CNLaunch-",
    .asset_suffix = L"-portable.exe",
    .exe_name = L"cnlaunch.exe",
    .main_class = L"CNLaunchWnd",
    .actions = g_cnlaunchActions,
};

static const ToolSpec g_keepscreen = {
    .id = L"keepscreen",
    .name = L"KeepScreen",
    .desc = L"防休眠防锁屏：空闲一段时间后微移鼠标，锁屏时不操作",
    .repo = L"yszln/WinKeepScreen",
    .asset_name = L"KeepScreen.exe",
    .asset_prefix = NULL,
    .asset_suffix = NULL,
    .exe_name = L"KeepScreen.exe",
    .main_class = L"KeepScreenHiddenWindowClass",
    .actions = g_keepscreenActions,
};

const ToolSpec *const g_toolSpecs[] = {
    &g_cnlaunch,
    &g_keepscreen,
    NULL,
};
