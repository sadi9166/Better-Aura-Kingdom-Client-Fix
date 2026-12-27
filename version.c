#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Real version.dll export forwarding (SysWOW64 / System32)
 * --------------------------------------------------------------------------- */

static HMODULE g_RealVersion = NULL;

#define PROXY_STUB(name) \
    static FARPROC fp_##name = NULL; \
    __declspec(naked) void Proxy_##name(void) { \
        __asm { jmp dword ptr [fp_##name] } \
    }

PROXY_STUB(GetFileVersionInfoA)
PROXY_STUB(GetFileVersionInfoByHandle)
PROXY_STUB(GetFileVersionInfoExA)
PROXY_STUB(GetFileVersionInfoExW)
PROXY_STUB(GetFileVersionInfoSizeA)
PROXY_STUB(GetFileVersionInfoSizeExA)
PROXY_STUB(GetFileVersionInfoSizeExW)
PROXY_STUB(GetFileVersionInfoSizeW)
PROXY_STUB(GetFileVersionInfoW)
PROXY_STUB(VerFindFileA)
PROXY_STUB(VerFindFileW)
PROXY_STUB(VerInstallFileA)
PROXY_STUB(VerInstallFileW)
PROXY_STUB(VerLanguageNameA)
PROXY_STUB(VerLanguageNameW)
PROXY_STUB(VerQueryValueA)
PROXY_STUB(VerQueryValueW)

#undef PROXY_STUB

static BOOL LoadRealVersionDll(void) {
    WCHAR sysDir[MAX_PATH];
    UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (len == 0 || len + 13 >= MAX_PATH) {
        return FALSE;
    }

    wcscat_s(sysDir, MAX_PATH, L"\\version.dll");
    g_RealVersion = LoadLibraryW(sysDir);
    if (!g_RealVersion) {
        return FALSE;
    }

#define RESOLVE(name) fp_##name = GetProcAddress(g_RealVersion, #name)
    RESOLVE(GetFileVersionInfoA);
    RESOLVE(GetFileVersionInfoByHandle);
    RESOLVE(GetFileVersionInfoExA);
    RESOLVE(GetFileVersionInfoExW);
    RESOLVE(GetFileVersionInfoSizeA);
    RESOLVE(GetFileVersionInfoSizeExA);
    RESOLVE(GetFileVersionInfoSizeExW);
    RESOLVE(GetFileVersionInfoSizeW);
    RESOLVE(GetFileVersionInfoW);
    RESOLVE(VerFindFileA);
    RESOLVE(VerFindFileW);
    RESOLVE(VerInstallFileA);
    RESOLVE(VerInstallFileW);
    RESOLVE(VerLanguageNameA);
    RESOLVE(VerLanguageNameW);
    RESOLVE(VerQueryValueA);
    RESOLVE(VerQueryValueW);
#undef RESOLVE

    return TRUE;
}

/* ---------------------------------------------------------------------------
 * Optional ak-fix.ini configuration
 * --------------------------------------------------------------------------- */

static BOOL g_PreserveRefreshRate = TRUE;
static BOOL g_BlockWorkingSetTrim = TRUE;
static BOOL g_BlockErrorLogs      = TRUE;
static BOOL g_PerMonitorDpiAware  = TRUE;
static BOOL g_DebugLog            = FALSE;

static char g_DllDir[MAX_PATH] = {0};

static void LoadConfig(HINSTANCE hinstDLL) {
    char iniPath[MAX_PATH];
    DWORD len = GetModuleFileNameA(hinstDLL, iniPath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return;
    }

    char* lastSep = strrchr(iniPath, '\\');
    char* lastFwd = strrchr(iniPath, '/');
    if (lastFwd > lastSep) {
        lastSep = lastFwd;
    }
    if (!lastSep || (size_t)((lastSep + 1) - iniPath) + 11 >= MAX_PATH) {
        return;
    }

    size_t dirLen = (size_t)((lastSep + 1) - iniPath);
    memcpy(g_DllDir, iniPath, dirLen);
    g_DllDir[dirLen] = '\0';

    strcpy_s(lastSep + 1, MAX_PATH - dirLen, "ak-fix.ini");

    g_PreserveRefreshRate = GetPrivateProfileIntA("AKFix", "PreserveRefreshRate", 1, iniPath) != 0;
    g_BlockWorkingSetTrim = GetPrivateProfileIntA("AKFix", "BlockWorkingSetTrim", 1, iniPath) != 0;
    g_BlockErrorLogs      = GetPrivateProfileIntA("AKFix", "BlockErrorLogs",      1, iniPath) != 0;
    g_PerMonitorDpiAware  = GetPrivateProfileIntA("AKFix", "PerMonitorDpiAware",  1, iniPath) != 0;
    g_DebugLog            = GetPrivateProfileIntA("AKFix", "DebugLog",            0, iniPath) != 0;
}

/* ---------------------------------------------------------------------------
 * Opt-in debug logger (writes ak-fix.log next to version.dll when DebugLog=1)
 * --------------------------------------------------------------------------- */

static HANDLE g_LogFile = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION g_LogLock;
static BOOL g_LogLockInit = FALSE;

static volatile LONG g_CountDisplayBlocked  = 0;
static volatile LONG g_CountDisplayPassed   = 0;
static volatile LONG g_CountTrimBlocked     = 0;
static volatile LONG g_CountErrorLogBlocked = 0;
static volatile LONG g_CountUiLogBlocked    = 0;
static volatile LONG g_CountLoadFailBlocked = 0;

static void LogMsg(const char* fmt, ...) {
    if (g_LogFile == INVALID_HANDLE_VALUE) {
        return;
    }

    SYSTEMTIME st;
    GetLocalTime(&st);

    char body[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf_s(body, sizeof(body), _TRUNCATE, fmt, args);
    va_end(args);

    char line[600];
    int written = sprintf_s(line, sizeof(line), "[%02u:%02u:%02u.%03u] %s\r\n",
                            st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, body);
    if (written <= 0) {
        return;
    }

    EnterCriticalSection(&g_LogLock);
    if (g_LogFile != INVALID_HANDLE_VALUE) {
        DWORD bytesWritten = 0;
        WriteFile(g_LogFile, line, (DWORD)written, &bytesWritten, NULL);
    }
    LeaveCriticalSection(&g_LogLock);
}

static void InitDebugLog(void) {
    if (!g_DebugLog || g_DllDir[0] == '\0') {
        return;
    }

    char logPath[MAX_PATH];
    if (sprintf_s(logPath, sizeof(logPath), "%sak-fix.log", g_DllDir) <= 0) {
        return;
    }

    InitializeCriticalSection(&g_LogLock);
    g_LogLockInit = TRUE;

    g_LogFile = CreateFileA(logPath, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (g_LogFile == INVALID_HANDLE_VALUE) {
        return;
    }

    LogMsg("ak-refresh-fix (version.dll) loaded");
    LogMsg("Config: PreserveRefreshRate=%d BlockWorkingSetTrim=%d BlockErrorLogs=%d PerMonitorDpiAware=%d DebugLog=%d",
           g_PreserveRefreshRate, g_BlockWorkingSetTrim, g_BlockErrorLogs, g_PerMonitorDpiAware, g_DebugLog);
}

static void CloseDebugLog(void) {
    if (g_LogFile != INVALID_HANDLE_VALUE) {
        LogMsg("Summary: DisplayBlocked=%ld DisplayPassed=%ld WorkingSetTrimBlocked=%ld ErrorLogBlocked=%ld UILogBlocked=%ld LoadFailLogBlocked=%ld",
               g_CountDisplayBlocked, g_CountDisplayPassed, g_CountTrimBlocked,
               g_CountErrorLogBlocked, g_CountUiLogBlocked, g_CountLoadFailBlocked);
        FlushFileBuffers(g_LogFile);
        CloseHandle(g_LogFile);
        g_LogFile = INVALID_HANDLE_VALUE;
    }
    if (g_LogLockInit) {
        DeleteCriticalSection(&g_LogLock);
        g_LogLockInit = FALSE;
    }
}

/* ---------------------------------------------------------------------------
 * Fix 4: Per-Monitor DPI awareness (matches newer X-Legend 64-bit client)
 * --------------------------------------------------------------------------- */

typedef BOOL (WINAPI *PFN_SetProcessDpiAwarenessContext)(HANDLE);

static void ApplyDpiAwareness(void) {
    if (!g_PerMonitorDpiAware) {
        LogMsg("DPI: disabled via ak-fix.ini");
        return;
    }

    HMODULE user32 = GetModuleHandleA("user32.dll");
    if (user32 != NULL) {
        PFN_SetProcessDpiAwarenessContext pfnSetContext =
            (PFN_SetProcessDpiAwarenessContext)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (pfnSetContext != NULL) {
            /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (DPI_AWARENESS_CONTEXT)-4 */
            if (pfnSetContext((HANDLE)-4)) {
                LogMsg("DPI: SetProcessDpiAwarenessContext(PER_MONITOR_AWARE_V2) succeeded");
                return;
            }
        }
    }

    if (SetProcessDPIAware()) {
        LogMsg("DPI: fallback SetProcessDPIAware() succeeded");
    } else {
        LogMsg("DPI: SetProcessDPIAware() returned FALSE (may already be set)");
    }
}

/* ---------------------------------------------------------------------------
 * Fix 1: Native-Hz borderless fullscreen (USER32.DLL!ChangeDisplaySettingsA)
 * --------------------------------------------------------------------------- */

typedef LONG (WINAPI *PFN_ChangeDisplaySettingsA)(DEVMODEA*, DWORD);
static PFN_ChangeDisplaySettingsA g_RealChangeDisplaySettingsA = NULL;

static LONG WINAPI Hook_ChangeDisplaySettingsA(DEVMODEA* lpDevMode, DWORD dwFlags) {
    if (lpDevMode != NULL) {
        DEVMODEA cur;
        ZeroMemory(&cur, sizeof(cur));
        cur.dmSize = sizeof(cur);

        if (EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &cur)) {
            if (lpDevMode->dmPelsWidth == cur.dmPelsWidth &&
                lpDevMode->dmPelsHeight == cur.dmPelsHeight) {
                InterlockedIncrement(&g_CountDisplayBlocked);
                LogMsg("ChangeDisplaySettingsA BLOCKED: requested %lux%lu@%luHz, kept desktop %lux%lu@%luHz (flags=0x%lX)",
                       lpDevMode->dmPelsWidth, lpDevMode->dmPelsHeight, lpDevMode->dmDisplayFrequency,
                       cur.dmPelsWidth, cur.dmPelsHeight, cur.dmDisplayFrequency, dwFlags);
                return DISP_CHANGE_SUCCESSFUL;
            }

            InterlockedIncrement(&g_CountDisplayPassed);
            LogMsg("ChangeDisplaySettingsA PASSED: requested %lux%lu@%luHz vs desktop %lux%lu@%luHz (flags=0x%lX)",
                   lpDevMode->dmPelsWidth, lpDevMode->dmPelsHeight, lpDevMode->dmDisplayFrequency,
                   cur.dmPelsWidth, cur.dmPelsHeight, cur.dmDisplayFrequency, dwFlags);
        }
    } else {
        InterlockedIncrement(&g_CountDisplayPassed);
        LogMsg("ChangeDisplaySettingsA PASSED: lpDevMode=NULL (restore default, flags=0x%lX)", dwFlags);
    }

    if (g_RealChangeDisplaySettingsA != NULL) {
        return g_RealChangeDisplaySettingsA(lpDevMode, dwFlags);
    }

    return DISP_CHANGE_FAILED;
}

/* ---------------------------------------------------------------------------
 * Fix 2: Block working-set RAM eviction (KERNEL32.DLL!SetProcessWorkingSetSize)
 * --------------------------------------------------------------------------- */

typedef BOOL (WINAPI *PFN_SetProcessWorkingSetSize)(HANDLE, SIZE_T, SIZE_T);
static PFN_SetProcessWorkingSetSize g_RealSetProcessWorkingSetSize = NULL;

static BOOL WINAPI Hook_SetProcessWorkingSetSize(HANDLE hProcess, SIZE_T dwMin, SIZE_T dwMax) {
    if (dwMin == (SIZE_T)-1 && dwMax == (SIZE_T)-1) {
        LONG count = InterlockedIncrement(&g_CountTrimBlocked);
        LogMsg("SetProcessWorkingSetSize(-1, -1) BLOCKED (total=%ld)", count);
        return TRUE;
    }

    if (g_RealSetProcessWorkingSetSize != NULL) {
        return g_RealSetProcessWorkingSetSize(hProcess, dwMin, dwMax);
    }

    return FALSE;
}

/* ---------------------------------------------------------------------------
 * Fix 3: User-space log silencer (CreateFileA/W for error.log, UI.log, LoadFail.log)
 *        Leaves CEGUI.log, main.log, and route_msg.log untouched.
 * --------------------------------------------------------------------------- */

typedef HANDLE (WINAPI *PFN_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE (WINAPI *PFN_CreateFileW)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);

static PFN_CreateFileA g_RealCreateFileA = NULL;
static PFN_CreateFileW g_RealCreateFileW = NULL;

static volatile LONG* GetBlockedLogCounterA(LPCSTR path, const char** outLabel) {
    const char* name = path;
    const char* p;
    for (p = path; *p != '\0'; ++p) {
        if (*p == '\\' || *p == '/') {
            name = p + 1;
        }
    }
    if (_stricmp(name, "error.log") == 0) {
        *outLabel = "error.log";
        return &g_CountErrorLogBlocked;
    }
    if (_stricmp(name, "UI.log") == 0) {
        *outLabel = "UI.log";
        return &g_CountUiLogBlocked;
    }
    if (_stricmp(name, "LoadFail.log") == 0) {
        *outLabel = "LoadFail.log";
        return &g_CountLoadFailBlocked;
    }
    return NULL;
}

static volatile LONG* GetBlockedLogCounterW(LPCWSTR path, const char** outLabel) {
    const wchar_t* name = path;
    const wchar_t* p;
    for (p = path; *p != L'\0'; ++p) {
        if (*p == L'\\' || *p == L'/') {
            name = p + 1;
        }
    }
    if (_wcsicmp(name, L"error.log") == 0) {
        *outLabel = "error.log";
        return &g_CountErrorLogBlocked;
    }
    if (_wcsicmp(name, L"UI.log") == 0) {
        *outLabel = "UI.log";
        return &g_CountUiLogBlocked;
    }
    if (_wcsicmp(name, L"LoadFail.log") == 0) {
        *outLabel = "LoadFail.log";
        return &g_CountLoadFailBlocked;
    }
    return NULL;
}

static HANDLE WINAPI Hook_CreateFileA(
    LPCSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile)
{
    if ((dwDesiredAccess & GENERIC_WRITE) != 0 && lpFileName != NULL) {
        const char* label = NULL;
        volatile LONG* counter = GetBlockedLogCounterA(lpFileName, &label);
        if (counter != NULL) {
            LONG count = InterlockedIncrement(counter);
            if (g_LogFile != INVALID_HANDLE_VALUE && (count == 1 || (count % 100) == 0)) {
                LogMsg("CreateFileA(%s) BLOCKED (total=%ld)", label, count);
            }
            SetLastError(ERROR_ACCESS_DENIED);
            return INVALID_HANDLE_VALUE;
        }
    }

    return g_RealCreateFileA(lpFileName, dwDesiredAccess, dwShareMode,
                             lpSecurityAttributes, dwCreationDisposition,
                             dwFlagsAndAttributes, hTemplateFile);
}

static HANDLE WINAPI Hook_CreateFileW(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile)
{
    if ((dwDesiredAccess & GENERIC_WRITE) != 0 && lpFileName != NULL) {
        const char* label = NULL;
        volatile LONG* counter = GetBlockedLogCounterW(lpFileName, &label);
        if (counter != NULL) {
            LONG count = InterlockedIncrement(counter);
            if (g_LogFile != INVALID_HANDLE_VALUE && (count == 1 || (count % 100) == 0)) {
                LogMsg("CreateFileW(%s) BLOCKED (total=%ld)", label, count);
            }
            SetLastError(ERROR_ACCESS_DENIED);
            return INVALID_HANDLE_VALUE;
        }
    }

    return g_RealCreateFileW(lpFileName, dwDesiredAccess, dwShareMode,
                             lpSecurityAttributes, dwCreationDisposition,
                             dwFlagsAndAttributes, hTemplateFile);
}

/* ---------------------------------------------------------------------------
 * Zero-offset PE Import Address Table (IAT) hook installer
 * --------------------------------------------------------------------------- */

static void PatchIatEntry(IMAGE_THUNK_DATA32* iatThunk, void* hookFn, void** outReal, const char* label) {
    DWORD oldProt = 0;
    *outReal = (void*)iatThunk->u1.Function;
    if (VirtualProtect(&iatThunk->u1.Function, sizeof(DWORD), PAGE_READWRITE, &oldProt)) {
        iatThunk->u1.Function = (DWORD)hookFn;
        VirtualProtect(&iatThunk->u1.Function, sizeof(DWORD), oldProt, &oldProt);
        LogMsg("IAT hook installed: %s", label);
    } else {
        LogMsg("IAT hook FAILED (VirtualProtect): %s", label);
    }
}

static void InstallIatHooks(void) {
    BYTE* base = (BYTE*)GetModuleHandleA(NULL);
    if (!base) {
        return;
    }

    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return;
    }

    IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return;
    }

    IMAGE_DATA_DIRECTORY* importDir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (importDir->VirtualAddress == 0 || importDir->Size == 0) {
        return;
    }

    IMAGE_IMPORT_DESCRIPTOR* desc = (IMAGE_IMPORT_DESCRIPTOR*)(base + importDir->VirtualAddress);
    for (; desc->Name != 0; ++desc) {
        const char* dllName = (const char*)(base + desc->Name);
        BOOL isUser32   = (_stricmp(dllName, "USER32.DLL") == 0);
        BOOL isKernel32 = (_stricmp(dllName, "KERNEL32.DLL") == 0);

        if (!isUser32 && !isKernel32) {
            continue;
        }

        DWORD oftRva = desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk;
        IMAGE_THUNK_DATA32* origThunk = (IMAGE_THUNK_DATA32*)(base + oftRva);
        IMAGE_THUNK_DATA32* iatThunk  = (IMAGE_THUNK_DATA32*)(base + desc->FirstThunk);

        for (; origThunk->u1.AddressOfData != 0; ++origThunk, ++iatThunk) {
            if (IMAGE_SNAP_BY_ORDINAL32(origThunk->u1.Ordinal)) {
                continue;
            }

            IMAGE_IMPORT_BY_NAME* imp = (IMAGE_IMPORT_BY_NAME*)(base + origThunk->u1.AddressOfData);
            const char* fnName = (const char*)imp->Name;

            if (isUser32) {
                if (g_PreserveRefreshRate && strcmp(fnName, "ChangeDisplaySettingsA") == 0) {
                    PatchIatEntry(iatThunk, (void*)&Hook_ChangeDisplaySettingsA,
                                  (void**)&g_RealChangeDisplaySettingsA, "USER32.DLL!ChangeDisplaySettingsA");
                }
            } else if (isKernel32) {
                if (g_BlockWorkingSetTrim && strcmp(fnName, "SetProcessWorkingSetSize") == 0) {
                    PatchIatEntry(iatThunk, (void*)&Hook_SetProcessWorkingSetSize,
                                  (void**)&g_RealSetProcessWorkingSetSize, "KERNEL32.DLL!SetProcessWorkingSetSize");
                } else if (g_BlockErrorLogs && strcmp(fnName, "CreateFileA") == 0) {
                    PatchIatEntry(iatThunk, (void*)&Hook_CreateFileA,
                                  (void**)&g_RealCreateFileA, "KERNEL32.DLL!CreateFileA");
                } else if (g_BlockErrorLogs && strcmp(fnName, "CreateFileW") == 0) {
                    PatchIatEntry(iatThunk, (void*)&Hook_CreateFileW,
                                  (void**)&g_RealCreateFileW, "KERNEL32.DLL!CreateFileW");
                }
            }
        }
    }
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        if (!LoadRealVersionDll()) {
            return FALSE;
        }
        LoadConfig(hinstDLL);
        InitDebugLog();
        ApplyDpiAwareness();
        InstallIatHooks();
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        CloseDebugLog();
        if (lpReserved == NULL && g_RealVersion != NULL) {
            FreeLibrary(g_RealVersion);
            g_RealVersion = NULL;
        }
    }
    return TRUE;
}
