#include <stdio.h>
#include "core/runner.h"

#define CLOSE_TIMEOUT_MS 3000

typedef struct FindCtx {
    DWORD pid;
    const wchar_t *cls;
    HWND found;
} FindCtx;

static BOOL CALLBACK FindMainCb(HWND hwnd, LPARAM lParam)
{
    FindCtx *ctx = (FindCtx *)lParam;
    DWORD pid = 0;
    wchar_t cls[128];
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != ctx->pid) return TRUE;
    if (GetClassNameW(hwnd, cls, 128) > 0 && wcscmp(cls, ctx->cls) == 0) {
        ctx->found = hwnd;
        return FALSE;
    }
    return TRUE;
}

/* Top-level window of the tool process with the given class, or NULL. */
static HWND FindMain(DWORD pid, const wchar_t *cls)
{
    FindCtx ctx;
    ctx.pid = pid;
    ctx.cls = cls;
    ctx.found = NULL;
    EnumWindows(FindMainCb, (LPARAM)&ctx);
    return ctx.found;
}

BOOL Runner_Start(const wchar_t *exePath, HANDLE *process, DWORD *pid)
{
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    wchar_t cmd[MAX_PATH * 2];
    wchar_t dir[MAX_PATH];
    wchar_t *slash;

    _snwprintf(cmd, MAX_PATH * 2 - 1, L"\"%ls\" --embedded", exePath);
    cmd[MAX_PATH * 2 - 1] = L'\0';
    wcsncpy(dir, exePath, MAX_PATH - 1);
    dir[MAX_PATH - 1] = L'\0';
    slash = wcsrchr(dir, L'\\');
    if (slash) *slash = L'\0';

    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    if (!CreateProcessW(exePath, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) return FALSE;

    CloseHandle(pi.hThread);
    *process = pi.hProcess;
    *pid = pi.dwProcessId;
    return TRUE;
}

BOOL Runner_IsAlive(HANDLE process)
{
    return process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
}

void Runner_Stop(const ToolSpec *spec, HANDLE *process, DWORD pid)
{
    if (!*process) return;
    if (Runner_IsAlive(*process)) {
        HWND main = FindMain(pid, spec->main_class);
        if (main) PostMessageW(main, WM_CLOSE, 0, 0);
        if (WaitForSingleObject(*process, CLOSE_TIMEOUT_MS) != WAIT_OBJECT_0) {
            TerminateProcess(*process, 1);
            WaitForSingleObject(*process, 1000);
        }
    }
    CloseHandle(*process);
    *process = NULL;
}

BOOL Runner_PostByName(const ToolSpec *spec, DWORD pid, const wchar_t *messageName)
{
    UINT msg = RegisterWindowMessageW(messageName);
    HWND main = FindMain(pid, spec->main_class);
    if (!msg || !main) return FALSE;
    return PostMessageW(main, msg, 0, 0);
}
