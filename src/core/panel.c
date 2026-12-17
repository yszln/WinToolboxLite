/*
 * Tool panel. Closing the panel hides it; tools keep running.
 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include "core/panel.h"
#include "core/toolbox.h"
#include "resource.h"

#define PANEL_CLASS  L"WinToolboxLitePanel"
#define PANEL_TITLE  L"WinToolboxLite - 工具面板"
#define IDC_LIST     2001
#define IDC_TOGGLE   2002
#define IDC_INSTALL  2003
#define IDC_OPEN     2004
#define IDC_CHECK    2005
#define IDC_CLOSE    2006

#define CLIENT_W     820
#define CLIENT_H     330
#define PAD          12
#define LIST_H       240
#define BTN_Y        (PAD + LIST_H + PAD)
#define BTN_H        30
#define BTN_W        110
#define BTN_GAP      8

static HWND g_panel, g_list, g_btnToggle, g_btnInstall, g_btnOpen;
static HFONT g_font;
static BOOL g_classReg;

static int SelectedRow(void)
{
    return (int)SendMessageW(g_list, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
}

static void UpdateButtons(void)
{
    int sel = SelectedRow();
    BOOL hasSel = sel >= 0;
    BOOL installed, running;

    if (!g_list) return;
    if (!hasSel) {
        EnableWindow(g_btnToggle, FALSE);
        EnableWindow(g_btnInstall, FALSE);
        EnableWindow(g_btnOpen, FALSE);
        SetWindowTextW(g_btnToggle, L"启动");
        return;
    }
    installed = Toolbox_IsInstalled(sel);
    running = Toolbox_IsRunning(sel);

    EnableWindow(g_btnToggle, TRUE);
    SetWindowTextW(g_btnToggle, !installed ? L"下载安装" : (running ? L"停止" : L"启动"));

    if (!installed) {
        SetWindowTextW(g_btnInstall, L"下载安装");
        EnableWindow(g_btnInstall, FALSE);
    } else {
        SetWindowTextW(g_btnInstall, L"更新");
        EnableWindow(g_btnInstall, Toolbox_HasUpdate(sel));
    }
    EnableWindow(g_btnOpen, running);
}

static void FillRows(void)
{
    int total = Toolbox_ToolCount();
    ListView_DeleteAllItems(g_list);
    for (int i = 0; i < total; i++) {
        LVITEMW item;
        ZeroMemory(&item, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = (LPWSTR)Toolbox_ToolName(i);
        ListView_InsertItem(g_list, &item);
        ListView_SetItemText(g_list, i, 4, (LPWSTR)Toolbox_ToolDesc(i));
    }
}

static void AddColumns(void)
{
    static const struct { const wchar_t *title; int width; } cols[] = {
        { L"工具", 120 }, { L"状态", 190 }, { L"已装版本", 100 }, { L"最新版本", 100 }, { L"说明", 266 },
    };
    for (int i = 0; i < (int)(sizeof(cols) / sizeof(cols[0])); i++) {
        LVCOLUMNW col;
        ZeroMemory(&col, sizeof(col));
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = (LPWSTR)cols[i].title;
        col.cx = cols[i].width;
        ListView_InsertColumn(g_list, i, &col);
    }
}

static void RefreshRows(void)
{
    int total = Toolbox_ToolCount();
    wchar_t status[160], installed[64];
    for (int i = 0; i < total; i++) {
        Toolbox_GetStatus(i, status, 160);
        ListView_SetItemText(g_list, i, 1, status);
        if (Toolbox_IsInstalled(i)) _snwprintf(installed, 63, L"v%ls", Toolbox_InstalledVersion(i));
        else _snwprintf(installed, 63, L"-");
        installed[63] = L'\0';
        ListView_SetItemText(g_list, i, 2, installed);
        ListView_SetItemText(g_list, i, 3, (LPWSTR)Toolbox_LatestText(i));
    }
    UpdateButtons();
}

static HWND MakeButton(HWND parent, HINSTANCE hi, const wchar_t *text, int id, int x)
{
    HWND b = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                             x, BTN_Y, BTN_W, BTN_H, parent, (HMENU)(INT_PTR)id, hi, NULL);
    SendMessageW(b, WM_SETFONT, (WPARAM)g_font, TRUE);
    return b;
}

static void CreateControls(HWND h, HINSTANCE hi)
{
    g_font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

    g_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                             PAD, PAD, CLIENT_W - 2 * PAD, LIST_H, h, (HMENU)(INT_PTR)IDC_LIST, hi, NULL);
    SendMessageW(g_list, WM_SETFONT, (WPARAM)g_font, TRUE);
    ListView_SetExtendedListViewStyle(g_list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    g_btnToggle = MakeButton(h, hi, L"启动", IDC_TOGGLE, PAD);
    g_btnInstall = MakeButton(h, hi, L"更新", IDC_INSTALL, PAD + (BTN_W + BTN_GAP));
    g_btnOpen = MakeButton(h, hi, L"打开", IDC_OPEN, PAD + 2 * (BTN_W + BTN_GAP));
    MakeButton(h, hi, L"检查更新", IDC_CHECK, PAD + 3 * (BTN_W + BTN_GAP));
    MakeButton(h, hi, L"关闭", IDC_CLOSE, CLIENT_W - PAD - BTN_W);

    AddColumns();
    FillRows();
    RefreshRows();
    if (Toolbox_ToolCount() > 0) {
        ListView_SetItemState(g_list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
}

static LRESULT CALLBACK PanelProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_CREATE:
        CreateControls(h, GetModuleHandleW(NULL));
        return 0;

    case WM_NOTIFY: {
        NMHDR *nh = (NMHDR *)lParam;
        if (nh->idFrom == IDC_LIST) {
            if (nh->code == LVN_ITEMCHANGED) {
                UpdateButtons();
            } else if (nh->code == NM_DBLCLK) {
                int sel = SelectedRow();
                if (sel >= 0 && Toolbox_IsRunning(sel)) Toolbox_OpenTool(sel);
            }
        }
        return 0;
    }

    case WM_COMMAND: {
        int sel = SelectedRow();
        switch (LOWORD(wParam)) {
        case IDC_TOGGLE:
            if (sel >= 0) {
                if (Toolbox_IsInstalled(sel)) Toolbox_SetRunning(sel, !Toolbox_IsRunning(sel));
                else Toolbox_Install(sel);
            }
            return 0;
        case IDC_INSTALL:
            if (sel >= 0) Toolbox_Install(sel);
            return 0;
        case IDC_OPEN:
            if (sel >= 0) Toolbox_OpenTool(sel);
            return 0;
        case IDC_CHECK:
            Toolbox_CheckUpdates();
            return 0;
        case IDC_CLOSE:
            ShowWindow(h, SW_HIDE);
            return 0;
        }
        return 0;
    }

    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        return 0;
    }
    return DefWindowProcW(h, msg, wParam, lParam);
}

BOOL Panel_Create(HINSTANCE hInst)
{
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc = { 0, 0, CLIENT_W, CLIENT_H };

    if (!g_classReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = PanelProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                     0, 0, LR_DEFAULTSIZE | LR_SHARED);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = PANEL_CLASS;
        if (!RegisterClassExW(&wc)) return FALSE;
        g_classReg = TRUE;
    }

    AdjustWindowRectEx(&rc, style, FALSE, 0);
    g_panel = CreateWindowExW(0, PANEL_CLASS, PANEL_TITLE, style, 0, 0,
                              rc.right - rc.left, rc.bottom - rc.top,
                              NULL, NULL, hInst, NULL);
    return g_panel != NULL;
}

void Panel_Destroy(void)
{
    if (g_panel) DestroyWindow(g_panel);
    g_panel = g_list = g_btnToggle = g_btnInstall = g_btnOpen = NULL;
    if (g_font) {
        DeleteObject(g_font);
        g_font = NULL;
    }
}

void Panel_Show(void)
{
    RECT wa, rc;
    if (!g_panel) return;
    if (!IsWindowVisible(g_panel)) {
        int x, y;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        GetWindowRect(g_panel, &rc);
        x = wa.left + (wa.right - wa.left - (rc.right - rc.left)) / 2;
        y = wa.top + (wa.bottom - wa.top - (rc.bottom - rc.top)) / 3;
        SetWindowPos(g_panel, HWND_TOP, x, y, 0, 0, SWP_NOSIZE);
    }
    ShowWindow(g_panel, SW_SHOWNORMAL);
    SetForegroundWindow(g_panel);
    RefreshRows();
}

void Panel_Refresh(void)
{
    if (!g_panel || !g_list || !IsWindowVisible(g_panel)) return;
    RefreshRows();
}

BOOL Panel_PreTranslate(MSG *msg)
{
    return g_panel && IsWindowVisible(g_panel) && IsDialogMessageW(g_panel, msg);
}
