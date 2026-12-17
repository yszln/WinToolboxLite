/*
 * WinToolboxLite base: downloads and runs tools, owns the single tray icon and
 * the tool panel, and checks GitHub releases for updates.
 */
#ifndef TOOLBOX_H
#define TOOLBOX_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#define TOOLBOX_NAME         L"WinToolboxLite"
#define TOOLBOX_MUTEX        L"WinToolboxLite_SingleInstance"
#define TOOLBOX_HOST_CLASS   L"WinToolboxLiteHost"
#define TOOLBOX_REPO         L"yszln/WinToolboxLite"
#define TOOLBOX_SELF_ASSET   L"WinToolboxLite.exe"
#define WM_TOOLBOX_SHOWPANEL (WM_APP + 2)   /* posted to the first instance by a second launch */

/* Lifecycle, called from wWinMain. */
BOOL Toolbox_Init(HINSTANCE hInst);
void Toolbox_Shutdown(void);
BOOL Toolbox_PreTranslate(MSG *msg);

/* Redraws the tray tooltip and the panel, and notices tools that exited. */
void Toolbox_Refresh(void);

/* Tool information. Indexes run from 0 to Toolbox_ToolCount() - 1. */
int           Toolbox_ToolCount(void);
const wchar_t *Toolbox_ToolName(int i);
const wchar_t *Toolbox_ToolDesc(int i);
const wchar_t *Toolbox_InstalledVersion(int i);   /* "" when not installed */
const wchar_t *Toolbox_LatestText(int i);         /* latest version, or a status word */
BOOL          Toolbox_IsInstalled(int i);
BOOL          Toolbox_IsRunning(int i);
BOOL          Toolbox_HasUpdate(int i);
void          Toolbox_GetStatus(int i, wchar_t *buf, size_t cap);

/* Actions. */
void Toolbox_SetRunning(int i, BOOL on);   /* start or stop, and remember the choice */
void Toolbox_Install(int i);               /* download the latest release, then start it */
void Toolbox_OpenTool(int i);
void Toolbox_CheckUpdates(void);           /* checks every tool, one request each */
void Toolbox_CheckSelf(void);              /* checks WinToolboxLite itself */
void Toolbox_ShowPanel(void);

#endif /* TOOLBOX_H */
