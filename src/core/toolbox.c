/*
 * Base host. Owns the tray icon and menu, the tool processes, toolbox.ini,
 * update checks, and the one message loop that drives all of them.
 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <stdio.h>
#include "core/toolbox.h"
#include "core/tool.h"
#include "core/panel.h"
#include "core/runner.h"
#include "core/update.h"
#include "resource.h"
#include "version.h"

#define WIDEN2(x)         L##x
#define WIDEN(x)          WIDEN2(x)
#define TOOLBOX_VERSION_W WIDEN(APP_VERSION)

#define WM_TRAYICON   (WM_APP + 1)
#define TRAY_ID       1
#define TIMER_REFRESH 1

#define TOOL_SLOTS    32        /* command ids reserved per tool */
#define SLOT_TOGGLE   0         /* start, stop, or install when not installed */
#define SLOT_OPEN     1
#define SLOT_INSTALL  2         /* download the latest release */
#define SLOT_ACTION   3         /* first tool action; SLOT_ACTION + n */
#define IDM_TOOL_BASE 4000
#define IDM_PANEL     3001
#define IDM_AUTOSTART 3002
#define IDM_CHECK     3003
#define IDM_SELF      3004
#define IDM_ABOUT     3005
#define IDM_EXIT      3006

#define RUN_KEY   L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define RUN_VALUE L"WinToolboxLite"

static BOOL AutostartEnabled(void);
static void AutostartSet(BOOL on);

typedef struct ToolState {
    HANDLE process;                 /* NULL when not running */
    DWORD pid;
    wchar_t installed[32];          /* installed version, "" when not installed */
    wchar_t latest[32];             /* latest release version, "" when unknown */
    wchar_t latestUrl[512];         /* download URL of the latest asset */
    BOOL checkFailed;
} ToolState;

static ToolState g_st[TOOLBOX_MAX_TOOLS];
static int g_count;
static HINSTANCE g_hInst;
static HWND g_host;
static UINT g_wmTaskbarCreated;
static NOTIFYICONDATAW g_nid;
static BOOL g_trayAdded;
static wchar_t g_tip[128];

/* ---------- background jobs ----------
 * Network work runs on one worker thread at a time. The worker writes only its own
 * result struct and posts WM_TOOLBOX_JOB_DONE; the UI thread applies the result. */
#define WM_TOOLBOX_JOB_DONE (WM_APP + 3)
#define JOB_CHECK   1
#define JOB_SELF    2
#define JOB_INSTALL 3

typedef struct CheckResult {
    BOOL ok[TOOLBOX_MAX_TOOLS];
    ReleaseInfo rel[TOOLBOX_MAX_TOOLS];
    BOOL selfOk;
    ReleaseInfo self;
} CheckResult;

typedef struct InstallResult {
    BOOL ok;
    ReleaseInfo rel;
} InstallResult;

static CheckResult g_check;
static InstallResult g_install;
static HANDLE g_jobThread;
static HWND g_jobHost;
static BOOL g_installing;
static BOOL g_pendingInstall[TOOLBOX_MAX_TOOLS];
static BOOL g_pendingCheck;
static BOOL g_pendingSelf;
static int g_jobTool;
static wchar_t g_installExe[MAX_PATH];


/* ---------- paths and settings ---------- */

/* %APPDATA%\WinToolboxLite, created if missing. */
static void DataDir(wchar_t *out, size_t cap)
{
    wchar_t base[MAX_PATH] = L"";
    SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, base);
    _snwprintf(out, cap - 1, L"%ls\\WinToolboxLite", base);
    out[cap - 1] = L'\0';
    CreateDirectoryW(out, NULL);
}

/* %LOCALAPPDATA%\WinToolboxLite\tools\<id>, created if missing. */
static void ToolDir(const ToolSpec *s, wchar_t *out, size_t cap)
{
    wchar_t base[MAX_PATH] = L"";
    wchar_t tools[MAX_PATH];
    SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base);
    _snwprintf(out, cap - 1, L"%ls\\WinToolboxLite", base);
    out[cap - 1] = L'\0';
    CreateDirectoryW(out, NULL);
    _snwprintf(tools, MAX_PATH - 1, L"%ls\\tools", out);
    tools[MAX_PATH - 1] = L'\0';
    CreateDirectoryW(tools, NULL);
    _snwprintf(out, cap - 1, L"%ls\\%ls", tools, s->id);
    out[cap - 1] = L'\0';
    CreateDirectoryW(out, NULL);
}

static void ExePath(const ToolSpec *s, wchar_t *out, size_t cap)
{
    wchar_t dir[MAX_PATH];
    ToolDir(s, dir, MAX_PATH);
    _snwprintf(out, cap - 1, L"%ls\\%ls", dir, s->exe_name);
    out[cap - 1] = L'\0';
}

static void IniPath(wchar_t *out, size_t cap)
{
    DataDir(out, cap);
    wcsncat(out, L"\\toolbox.ini", cap - wcslen(out) - 1);
}

static BOOL ReadEnabled(const ToolSpec *s)
{
    wchar_t ini[MAX_PATH];
    IniPath(ini, MAX_PATH);
    return GetPrivateProfileIntW(L"tools", s->id, 1, ini) != 0;
}

static void WriteEnabled(const ToolSpec *s, BOOL on)
{
    wchar_t ini[MAX_PATH];
    IniPath(ini, MAX_PATH);
    WritePrivateProfileStringW(L"tools", s->id, on ? L"1" : L"0", ini);
}

static void ReadInstalled(const ToolSpec *s, wchar_t *out, size_t cap)
{
    wchar_t ini[MAX_PATH];
    IniPath(ini, MAX_PATH);
    GetPrivateProfileStringW(L"installed", s->id, L"", out, (DWORD)cap, ini);
}

static void WriteInstalled(const ToolSpec *s, const wchar_t *version)
{
    wchar_t ini[MAX_PATH];
    IniPath(ini, MAX_PATH);
    WritePrivateProfileStringW(L"installed", s->id, version[0] ? version : NULL, ini);
}

/* "v1.2.0" -> "1.2.0" */
static void CopyVersion(wchar_t *dst, size_t cap, const wchar_t *tag)
{
    if (*tag == L'v' || *tag == L'V') tag++;
    wcsncpy(dst, tag, cap - 1);
    dst[cap - 1] = L'\0';
}

/* ---------- tool table access ---------- */

static const ToolSpec *SpecAt(int i)
{
    return (i >= 0 && i < g_count) ? g_toolSpecs[i] : NULL;
}

int Toolbox_ToolCount(void)
{
    return g_count;
}

const wchar_t *Toolbox_ToolName(int i)
{
    const ToolSpec *s = SpecAt(i);
    return s ? s->name : L"";
}

const wchar_t *Toolbox_ToolDesc(int i)
{
    const ToolSpec *s = SpecAt(i);
    return s ? s->desc : L"";
}

const wchar_t *Toolbox_InstalledVersion(int i)
{
    return (i >= 0 && i < g_count) ? g_st[i].installed : L"";
}

const wchar_t *Toolbox_LatestText(int i)
{
    if (i < 0 || i >= g_count) return L"";
    if (g_st[i].checkFailed) return L"检查失败";
    if (!g_st[i].latest[0]) return (g_jobThread && !g_installing) ? L"检查中…" : L"未检查";
    return g_st[i].latest;
}

BOOL Toolbox_IsInstalled(int i)
{
    return i >= 0 && i < g_count && g_st[i].installed[0] != L'\0';
}

BOOL Toolbox_IsRunning(int i)
{
    return i >= 0 && i < g_count && g_st[i].process != NULL;
}

BOOL Toolbox_HasUpdate(int i)
{
    if (!Toolbox_IsInstalled(i) || !g_st[i].latest[0]) return FALSE;
    return Version_Compare(g_st[i].latest, g_st[i].installed) > 0;
}

void Toolbox_GetStatus(int i, wchar_t *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    buf[0] = L'\0';
    if (g_pendingInstall[i]) {
        _snwprintf(buf, cap - 1, L"排队中");
        buf[cap - 1] = L'\0';
        return;
    }
    if (g_installing && i == g_jobTool) {
        _snwprintf(buf, cap - 1, L"下载安装中…");
        buf[cap - 1] = L'\0';
        return;
    }
    if (!Toolbox_IsInstalled(i)) {
        _snwprintf(buf, cap - 1, L"未安装");
    } else if (Toolbox_IsRunning(i)) {
        _snwprintf(buf, cap - 1, L"运行中 (PID %lu)", (unsigned long)g_st[i].pid);
    } else {
        _snwprintf(buf, cap - 1, L"已停止");
    }
    buf[cap - 1] = L'\0';
}

/* ---------- actions ---------- */

void Toolbox_SetRunning(int i, BOOL on)
{
    const ToolSpec *s = SpecAt(i);
    ToolState *st = &g_st[i];
    if (!s) return;

    if (!on) {
        Runner_Stop(s, &st->process, st->pid);
        WriteEnabled(s, FALSE);
    } else if (!Toolbox_IsRunning(i)) {
        wchar_t exe[MAX_PATH];
        if (!Toolbox_IsInstalled(i)) {
            MessageBoxW(g_host, L"该工具尚未安装，请先下载安装。", TOOLBOX_NAME, MB_OK | MB_ICONINFORMATION);
            return;
        }
        ExePath(s, exe, MAX_PATH);
        if (!Runner_Start(exe, &st->process, &st->pid)) {
            MessageBoxW(g_host, L"启动失败，请检查文件是否完整。", TOOLBOX_NAME, MB_OK | MB_ICONERROR);
            return;
        }
        WriteEnabled(s, TRUE);
    }
    Toolbox_Refresh();
}

static DWORD WINAPI CheckWorker(LPVOID arg)
{
    int kind = (int)(INT_PTR)arg;
    if (kind == JOB_CHECK) {
        for (int i = 0; i < g_count; i++) {
            const ToolSpec *s = g_toolSpecs[i];
            g_check.ok[i] = Update_FetchLatest(s->repo, s->asset_name, s->asset_prefix,
                                               s->asset_suffix, &g_check.rel[i]);
        }
    } else {
        g_check.selfOk = Update_FetchLatest(TOOLBOX_REPO, TOOLBOX_SELF_ASSET, NULL, NULL, &g_check.self);
    }
    PostMessageW(g_jobHost, WM_TOOLBOX_JOB_DONE, (WPARAM)kind, 0);
    return 0;
}

static DWORD WINAPI InstallWorker(LPVOID arg)
{
    const ToolSpec *s = g_toolSpecs[(int)(INT_PTR)arg];
    g_install.ok = Update_FetchLatest(s->repo, s->asset_name, s->asset_prefix, s->asset_suffix,
                                      &g_install.rel) &&
                   Update_DownloadFile(g_install.rel.downloadUrl, g_installExe);
    PostMessageW(g_jobHost, WM_TOOLBOX_JOB_DONE, (WPARAM)JOB_INSTALL, 0);
    return 0;
}

static BOOL StartJob(LPTHREAD_START_ROUTINE fn, int arg)
{
    if (g_jobThread) return FALSE;
    g_jobHost = g_host;
    g_jobThread = CreateThread(NULL, 0, fn, (LPVOID)(INT_PTR)arg, 0, NULL);
    return g_jobThread != NULL;
}

static void FinishJobThread(void)
{
    if (g_jobThread) {
        WaitForSingleObject(g_jobThread, INFINITE);
        CloseHandle(g_jobThread);
        g_jobThread = NULL;
    }
}

/* Starts the next queued request, if no job is running. Requests never open a dialog while busy. */
static void PumpJobs(void)
{
    if (g_jobThread) return;
    for (int i = 0; i < g_count; i++) {
        if (!g_pendingInstall[i]) continue;
        const ToolSpec *s = g_toolSpecs[i];
        g_pendingInstall[i] = FALSE;
        Runner_Stop(s, &g_st[i].process, g_st[i].pid);
        ExePath(s, g_installExe, MAX_PATH);
        g_jobTool = i;
        g_installing = TRUE;
        if (!StartJob(InstallWorker, i)) {
            g_installing = FALSE;
            MessageBoxW(g_host, L"无法启动下载线程。", TOOLBOX_NAME, MB_OK | MB_ICONERROR);
        }
        return;
    }
    if (g_pendingCheck) {
        g_pendingCheck = FALSE;
        StartJob(CheckWorker, JOB_CHECK);
        return;
    }
    if (g_pendingSelf) {
        g_pendingSelf = FALSE;
        StartJob(CheckWorker, JOB_SELF);
    }
}

static void OnJobDone(int kind)
{
    FinishJobThread();
    if (kind == JOB_CHECK) {
        for (int i = 0; i < g_count; i++) {
            ToolState *st = &g_st[i];
            if (g_check.ok[i]) {
                CopyVersion(st->latest, 32, g_check.rel[i].tag);
                wcsncpy(st->latestUrl, g_check.rel[i].downloadUrl, 511);
                st->latestUrl[511] = L'\0';
                st->checkFailed = FALSE;
            } else {
                st->latest[0] = L'\0';
                st->checkFailed = TRUE;
            }
        }
    } else if (kind == JOB_SELF) {
        if (!g_check.selfOk) {
            MessageBoxW(g_host, L"无法获取发布信息，请检查网络后重试。", TOOLBOX_NAME, MB_OK | MB_ICONWARNING);
        } else if (Version_Compare(g_check.self.tag, TOOLBOX_VERSION_W) > 0) {
            wchar_t text[512];
            _snwprintf(text, 511, L"发现新版本 %ls（当前 v%ls）。\n是否打开发布页下载？",
                       g_check.self.tag, TOOLBOX_VERSION_W);
            text[511] = L'\0';
            if (MessageBoxW(g_host, text, TOOLBOX_NAME, MB_YESNO | MB_ICONINFORMATION) == IDYES) {
                ShellExecuteW(NULL, L"open", g_check.self.pageUrl, NULL, NULL, SW_SHOWNORMAL);
            }
        } else {
            MessageBoxW(g_host, L"当前已是最新版本。", TOOLBOX_NAME, MB_OK | MB_ICONINFORMATION);
        }
    } else if (kind == JOB_INSTALL) {
        int i = g_jobTool;
        const ToolSpec *s = SpecAt(i);
        ToolState *st = &g_st[i];
        g_installing = FALSE;
        if (s && g_install.ok) {
            wchar_t ver[32];
            CopyVersion(ver, 32, g_install.rel.tag);
            wcsncpy(st->installed, ver, 31);
            st->installed[31] = L'\0';
            wcsncpy(st->latest, ver, 31);
            st->latest[31] = L'\0';
            wcsncpy(st->latestUrl, g_install.rel.downloadUrl, 511);
            st->latestUrl[511] = L'\0';
            st->checkFailed = FALSE;
            WriteInstalled(s, ver);
            if (Runner_Start(g_installExe, &st->process, &st->pid)) WriteEnabled(s, TRUE);
        } else {
            MessageBoxW(g_host, L"下载或安装失败，请检查网络后重试。", TOOLBOX_NAME, MB_OK | MB_ICONERROR);
        }
    }
    PumpJobs();
    Toolbox_Refresh();
}

void Toolbox_Install(int i)
{
    if (!SpecAt(i)) return;
    g_pendingInstall[i] = TRUE;
    PumpJobs();
    Toolbox_Refresh();
}

void Toolbox_OpenTool(int i)
{
    const ToolSpec *s = SpecAt(i);
    if (s && Toolbox_IsRunning(i)) Runner_PostByName(s, g_st[i].pid, L"WinToolboxLite.Open");
}

void Toolbox_CheckUpdates(void)
{
    g_pendingCheck = TRUE;
    PumpJobs();
    Toolbox_Refresh();
}

void Toolbox_CheckSelf(void)
{
    g_pendingSelf = TRUE;
    PumpJobs();
    Toolbox_Refresh();
}

void Toolbox_ShowPanel(void)
{
    Panel_Show();
}

/* ---------- status line in the tray tooltip and panel ---------- */

static void Tray_Add(void)
{
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_host;
    g_nid.uID = TRAY_ID;
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wcscpy(g_nid.szTip, TOOLBOX_NAME);
    wcscpy(g_tip, TOOLBOX_NAME);
    g_trayAdded = Shell_NotifyIconW(NIM_ADD, &g_nid);
}

static void Tray_Remove(void)
{
    if (g_trayAdded) {
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        g_trayAdded = FALSE;
    }
}

void Toolbox_Refresh(void)
{
    wchar_t tip[128];
    int running = 0;
    for (int i = 0; i < g_count; i++) {
        if (g_st[i].process && !Runner_IsAlive(g_st[i].process)) {
            CloseHandle(g_st[i].process);
            g_st[i].process = NULL;
        }
        if (Toolbox_IsRunning(i)) running++;
    }
    _snwprintf(tip, 127, L"%ls  ·  %d/%d 个工具运行中", TOOLBOX_NAME, running, g_count);
    tip[127] = L'\0';
    if (g_trayAdded && wcscmp(tip, g_tip) != 0) {
        wcscpy(g_tip, tip);
        wcscpy(g_nid.szTip, tip);
        g_nid.uFlags = NIF_TIP;
        Shell_NotifyIconW(NIM_MODIFY, &g_nid);
    }
    Panel_Refresh();
}

/* ---------- tray menu ---------- */

static const ToolActionSpec *ActionAt(const ToolSpec *s, int n)
{
    int k = 0;
    if (!s->actions) return NULL;
    for (; s->actions[k].label; k++) {
        if (k == n) return &s->actions[k];
    }
    return NULL;
}

static HMENU BuildToolMenu(int i)
{
    const ToolSpec *s = SpecAt(i);
    HMENU sub = CreatePopupMenu();
    UINT base = IDM_TOOL_BASE + (UINT)i * TOOL_SLOTS;
    BOOL running = Toolbox_IsRunning(i);
    BOOL installed = Toolbox_IsInstalled(i);
    wchar_t line[256], status[160];

    if (!sub) return NULL;
    if (installed) _snwprintf(line, 255, L"已安装 v%ls", g_st[i].installed);
    else _snwprintf(line, 255, L"未安装");
    line[255] = L'\0';
    AppendMenuW(sub, MF_STRING | MF_GRAYED, 0, line);
    _snwprintf(line, 255, L"最新版本: %ls", Toolbox_LatestText(i));
    line[255] = L'\0';
    AppendMenuW(sub, MF_STRING | MF_GRAYED, 0, line);
    if (s->desc) AppendMenuW(sub, MF_STRING | MF_GRAYED, 0, s->desc);
    Toolbox_GetStatus(i, status, 160);
    AppendMenuW(sub, MF_STRING | MF_GRAYED, 0, status);
    AppendMenuW(sub, MF_SEPARATOR, 0, NULL);

    if (!installed) {
        AppendMenuW(sub, MF_STRING, base + SLOT_TOGGLE, L"下载安装并启动");
    } else {
        AppendMenuW(sub, MF_STRING, base + SLOT_TOGGLE, running ? L"停止" : L"启动");
        if (running) AppendMenuW(sub, MF_STRING, base + SLOT_OPEN, L"打开");
    }
    if (Toolbox_HasUpdate(i)) {
        wchar_t label[64];
        _snwprintf(label, 63, L"更新到 v%ls", g_st[i].latest);
        label[63] = L'\0';
        AppendMenuW(sub, MF_STRING, base + SLOT_INSTALL, label);
    }
    if (running && s->actions && s->actions[0].label) {
        AppendMenuW(sub, MF_SEPARATOR, 0, NULL);
        for (int j = 0; j < TOOL_SLOTS - SLOT_ACTION && s->actions[j].label; j++) {
            AppendMenuW(sub, MF_STRING, base + SLOT_ACTION + j, s->actions[j].label);
        }
    }
    return sub;
}

static void ShowTrayMenu(void)
{
    HMENU menu = CreatePopupMenu();
    POINT pt;
    wchar_t head[128];

    if (!menu) return;
    _snwprintf(head, 127, L"%ls  v%ls", TOOLBOX_NAME, TOOLBOX_VERSION_W);
    head[127] = L'\0';
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, head);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);

    for (int i = 0; i < g_count; i++) {
        BOOL running = Toolbox_IsRunning(i);
        wchar_t title[160];
        HMENU sub = BuildToolMenu(i);
        if (!sub) continue;
        _snwprintf(title, 159, L"%ls  ·  %ls", Toolbox_ToolName(i),
                   Toolbox_IsInstalled(i) ? (running ? L"运行中" : L"已停止") : L"未安装");
        title[159] = L'\0';
        AppendMenuW(menu, MF_POPUP | (running ? MF_CHECKED : 0), (UINT_PTR)sub, title);
    }

    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_PANEL, L"打开工具面板");
    AppendMenuW(menu, MF_STRING, IDM_CHECK, L"检查工具更新");
    AppendMenuW(menu, MF_STRING, IDM_SELF, L"检查基座更新");
    AppendMenuW(menu, MF_STRING | (AutostartEnabled() ? MF_CHECKED : 0), IDM_AUTOSTART, L"开机自启");
    AppendMenuW(menu, MF_STRING, IDM_ABOUT, L"关于");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"退出");

    GetCursorPos(&pt);
    SetForegroundWindow(g_host);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_host, NULL);
    PostMessageW(g_host, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

static void HandleCommand(UINT id)
{
    if (id == IDM_PANEL) {
        Toolbox_ShowPanel();
    } else if (id == IDM_CHECK) {
        Toolbox_CheckUpdates();
        Toolbox_ShowPanel();
    } else if (id == IDM_SELF) {
        Toolbox_CheckSelf();
    } else if (id == IDM_AUTOSTART) {
        AutostartSet(!AutostartEnabled());
    } else if (id == IDM_ABOUT) {
        MessageBoxW(g_host, L"WinToolboxLite 是一个用纯 C 编写的轻量工具箱。\n"
                    L"工具从 GitHub Release 下载，以子进程方式运行。",
                    L"关于 WinToolboxLite", MB_OK | MB_ICONINFORMATION);
    } else if (id == IDM_EXIT) {
        DestroyWindow(g_host);
    } else if (id >= IDM_TOOL_BASE) {
        UINT rel = id - IDM_TOOL_BASE;
        int i = (int)(rel / TOOL_SLOTS);
        UINT slot = rel % TOOL_SLOTS;
        const ToolSpec *s = SpecAt(i);
        if (!s) return;
        if (slot == SLOT_TOGGLE) {
            if (Toolbox_IsInstalled(i)) Toolbox_SetRunning(i, !Toolbox_IsRunning(i));
            else Toolbox_Install(i);
        } else if (slot == SLOT_OPEN) {
            Toolbox_OpenTool(i);
        } else if (slot == SLOT_INSTALL) {
            Toolbox_Install(i);
        } else {
            const ToolActionSpec *a = ActionAt(s, (int)(slot - SLOT_ACTION));
            if (a && Toolbox_IsRunning(i)) Runner_PostByName(s, g_st[i].pid, a->message);
        }
        Toolbox_Refresh();
    }
}

/* ---------- auto-start at sign-in (HKCU\...\Run) ---------- */

static BOOL AutostartEnabled(void)
{
    return RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE, RRF_RT_REG_SZ,
                        NULL, NULL, NULL) == ERROR_SUCCESS;
}

static void AutostartSet(BOOL on)
{
    if (on) {
        wchar_t exe[MAX_PATH], val[MAX_PATH + 4];
        if (GetModuleFileNameW(NULL, exe, MAX_PATH) == 0) return;
        _snwprintf(val, MAX_PATH + 3, L"\"%ls\"", exe);
        val[MAX_PATH + 3] = L'\0';
        RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE, REG_SZ, val,
                        (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE);
    }
}

/* ---------- host window ---------- */

static LRESULT CALLBACK HostProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (g_wmTaskbarCreated && msg == g_wmTaskbarCreated) {
        Tray_Add();
        Toolbox_Refresh();
        return 0;
    }
    switch (msg) {
    case WM_TRAYICON:
        if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_CONTEXTMENU) {
            ShowTrayMenu();
        } else if (LOWORD(lParam) == WM_LBUTTONDBLCLK) {
            Toolbox_ShowPanel();
        }
        return 0;
    case WM_TOOLBOX_SHOWPANEL:
        Toolbox_ShowPanel();
        return 0;
    case WM_TOOLBOX_JOB_DONE:
        OnJobDone((int)wParam);
        return 0;
    case WM_TIMER:
        if (wParam == TIMER_REFRESH) Toolbox_Refresh();
        return 0;
    case WM_COMMAND:
        HandleCommand(LOWORD(wParam));
        return 0;
    case WM_DESTROY:
        Tray_Remove();
        g_host = NULL;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/* ---------- lifecycle ---------- */

static void LoadToolStates(void)
{
    for (int i = 0; i < g_count; i++) {
        const ToolSpec *s = g_toolSpecs[i];
        wchar_t exe[MAX_PATH];
        ReadInstalled(s, g_st[i].installed, 32);
        ExePath(s, exe, MAX_PATH);
        if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) g_st[i].installed[0] = L'\0';
    }
}

BOOL Toolbox_Init(HINSTANCE hInst)
{
    WNDCLASSEXW wc;

    g_hInst = hInst;
    g_wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    g_count = 0;
    while (g_count < TOOLBOX_MAX_TOOLS && g_toolSpecs[g_count]) g_count++;
    LoadToolStates();

    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HostProc;
    wc.hInstance = hInst;
    wc.lpszClassName = TOOLBOX_HOST_CLASS;
    if (!RegisterClassExW(&wc)) return FALSE;

    g_host = CreateWindowExW(0, TOOLBOX_HOST_CLASS, TOOLBOX_NAME, WS_OVERLAPPED,
                             0, 0, 0, 0, NULL, NULL, hInst, NULL);
    if (!g_host) return FALSE;

    if (!Panel_Create(hInst)) return FALSE;

    if (AutostartEnabled()) AutostartSet(TRUE);   /* refresh the path if the exe moved */

    for (int i = 0; i < g_count; i++) {
        if (Toolbox_IsInstalled(i) && ReadEnabled(g_toolSpecs[i])) {
            Toolbox_SetRunning(i, TRUE);
        }
    }

    Tray_Add();
    SetTimer(g_host, TIMER_REFRESH, 1000, NULL);
    Toolbox_Refresh();
    return TRUE;
}

BOOL Toolbox_PreTranslate(MSG *msg)
{
    return Panel_PreTranslate(msg);
}

void Toolbox_Shutdown(void)
{
    /* Let a running download or check finish briefly, then stop the tools. */
    if (g_jobThread) {
        WaitForSingleObject(g_jobThread, 3000);
        CloseHandle(g_jobThread);
        g_jobThread = NULL;
    }
    /* Stop tools without changing the saved choices, so they start again next time. */
    if (g_host) KillTimer(g_host, TIMER_REFRESH);
    Panel_Destroy();
    for (int i = 0; i < g_count; i++) {
        Runner_Stop(g_toolSpecs[i], &g_st[i].process, g_st[i].pid);
    }
    Tray_Remove();
    if (g_host) {
        DestroyWindow(g_host);
        g_host = NULL;
    }
}
