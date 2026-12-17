/*
 * Describes a tool that WinToolboxLite downloads from GitHub and runs as a child
 * process. The tool itself lives in its own repository (see tools/registry.c).
 */
#ifndef TOOL_H
#define TOOL_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#define TOOLBOX_MAX_TOOLS 16

typedef struct ToolActionSpec {
    const wchar_t *label;    /* tray menu text */
    const wchar_t *message;  /* registered message name, posted to the tool's main window */
} ToolActionSpec;

typedef struct ToolSpec {
    const wchar_t *id;             /* ini key and install folder name, ASCII */
    const wchar_t *name;           /* display name */
    const wchar_t *desc;           /* one-line description */
    const wchar_t *repo;           /* GitHub "owner/name" */
    const wchar_t *asset_name;     /* exact release asset name, or NULL */
    const wchar_t *asset_prefix;   /* used when asset_name is NULL */
    const wchar_t *asset_suffix;
    const wchar_t *exe_name;       /* file name inside the install folder */
    const wchar_t *main_class;     /* window class of the tool's top-level main window */
    const ToolActionSpec *actions; /* array ended by an entry whose label is NULL */
} ToolSpec;

/* All tools known to the base, NULL-terminated. */
extern const ToolSpec *const g_toolSpecs[];

#endif /* TOOL_H */
