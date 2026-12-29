#if !defined(_M_IX86)
#error "Better-Aura-Kingdom-Client-Fix must be compiled as 32-bit x86."
#endif

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Real version.dll export forwarding
 * Note: for 32-bit processes on 64-bit Windows, GetSystemDirectoryW returns
 * System32 and WoW64 transparently redirects it to SysWOW64\version.dll.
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

    BOOL ok = TRUE;
#define RESOLVE(name) \
    fp_##name = GetProcAddress(g_RealVersion, #name); \
    if (!fp_##name) { ok = FALSE; }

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

    if (!ok) {
        FreeLibrary(g_RealVersion);
        g_RealVersion = NULL;
        return FALSE;
    }

    return TRUE;
}

/* ---------------------------------------------------------------------------
 * Process scoping: only activate hooks/DPI inside game.bin.
 * Any other 32-bit process in the folder gets pure version.dll forwarding.
 * --------------------------------------------------------------------------- */

static BOOL IsTargetGameProcess(void) {
    WCHAR exePath[MAX_PATH];
    DWORD len = GetModuleFileNameW(NULL, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return FALSE;
    }

    const WCHAR* base = exePath;
    for (const WCHAR* p = exePath; *p != L'\0'; ++p) {
        if (*p == L'\\' || *p == L'/') {
            base = p + 1;
        }
    }

    return _wcsicmp(base, L"game.bin") == 0;
}

static BOOL HasXignCodeDir(HINSTANCE hinstDLL) {
    WCHAR path[MAX_PATH];
    DWORD len = GetModuleFileNameW(hinstDLL, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return FALSE;
    }

    WCHAR* lastSep = wcsrchr(path, L'\\');
    WCHAR* lastFwd = wcsrchr(path, L'/');
    if (lastFwd > lastSep) {
        lastSep = lastFwd;
    }
    if (!lastSep) {
        return FALSE;
    }

    size_t dirLen = (size_t)((lastSep + 1) - path);
    if (dirLen + 9 >= MAX_PATH) {
        return FALSE;
    }

    wcscpy_s(lastSep + 1, MAX_PATH - dirLen, L"xigncode");
    DWORD attrs = GetFileAttributesW(path);
    return (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

/* ---------------------------------------------------------------------------
 * Optional ak-fix.ini configuration (wide-char APIs for non-ASCII paths)
 * --------------------------------------------------------------------------- */

static BOOL g_PreserveRefreshRate = TRUE;
static BOOL g_BlockWorkingSetTrim = TRUE;
static BOOL g_BlockErrorLogs      = TRUE;
static BOOL g_PerMonitorDpiAware  = TRUE;
static BOOL g_DebugLog            = FALSE;

static WCHAR g_DllDir[MAX_PATH] = {0};

static void LoadConfig(HINSTANCE hinstDLL) {
    WCHAR iniPath[MAX_PATH];
    DWORD len = GetModuleFileNameW(hinstDLL, iniPath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return;
    }

    WCHAR* lastSep = wcsrchr(iniPath, L'\\');
    WCHAR* lastFwd = wcsrchr(iniPath, L'/');
    if (lastFwd > lastSep) {
        lastSep = lastFwd;
    }
    if (!lastSep) {
        return;
    }

    size_t dirLen = (size_t)((lastSep + 1) - iniPath);
    if (dirLen + 11 >= MAX_PATH) {
        return;
    }

    memcpy(g_DllDir, iniPath, dirLen * sizeof(WCHAR));
    g_DllDir[dirLen] = L'\0';

    wcscpy_s(lastSep + 1, MAX_PATH - dirLen, L"ak-fix.ini");

    g_PreserveRefreshRate = GetPrivateProfileIntW(L"AKFix", L"PreserveRefreshRate", 1, iniPath) != 0;
    g_BlockWorkingSetTrim = GetPrivateProfileIntW(L"AKFix", L"BlockWorkingSetTrim", 1, iniPath) != 0;
    g_BlockErrorLogs      = GetPrivateProfileIntW(L"AKFix", L"BlockErrorLogs",      1, iniPath) != 0;
    g_PerMonitorDpiAware  = GetPrivateProfileIntW(L"AKFix", L"PerMonitorDpiAware",  1, iniPath) != 0;
    g_DebugLog            = GetPrivateProfileIntW(L"AKFix", L"DebugLog",            0, iniPath) != 0;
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

static void WriteLogLineRaw(const char* line, DWORD len) {
    DWORD bytesWritten = 0;
    WriteFile(g_LogFile, line, len, &bytesWritten, NULL);
}

static void FormatAndLog(BOOL useLock, const char* fmt, va_list args) {
    if (g_LogFile == INVALID_HANDLE_VALUE) {
        return;
    }

    SYSTEMTIME st;
    GetLocalTime(&st);

    char body[512];
    vsnprintf_s(body, sizeof(body), _TRUNCATE, fmt, args);

    char line[600];
    int written = sprintf_s(line, sizeof(line), "[%02u:%02u:%02u.%03u] %s\r\n",
                            st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, body);
    if (written <= 0) {
        return;
    }

    if (useLock && g_LogLockInit) {
        EnterCriticalSection(&g_LogLock);
        if (g_LogFile != INVALID_HANDLE_VALUE) {
            WriteLogLineRaw(line, (DWORD)written);
        }
        LeaveCriticalSection(&g_LogLock);
    } else if (g_LogFile != INVALID_HANDLE_VALUE) {
        WriteLogLineRaw(line, (DWORD)written);
    }
}

static void LogMsg(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    FormatAndLog(TRUE, fmt, args);
    va_end(args);
}

static void LogMsgUnlocked(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    FormatAndLog(FALSE, fmt, args);
    va_end(args);
}

static void InitDebugLog(void) {
    if (!g_DebugLog || g_DllDir[0] == L'\0') {
        return;
    }

    WCHAR logPath[MAX_PATH];
    if (swprintf_s(logPath, MAX_PATH, L"%sak-fix.log", g_DllDir) <= 0) {
        return;
    }

    InitializeCriticalSection(&g_LogLock);
    g_LogLockInit = TRUE;

    g_LogFile = CreateFileW(logPath, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (g_LogFile == INVALID_HANDLE_VALUE) {
        DeleteCriticalSection(&g_LogLock);
        g_LogLockInit = FALSE;
        return;
    }

    LogMsg("Better-Aura-Kingdom-Client-Fix (version.dll) loaded");
    LogMsg("Config: PreserveRefreshRate=%d BlockWorkingSetTrim=%d BlockErrorLogs=%d PerMonitorDpiAware=%d DebugLog=%d",
           g_PreserveRefreshRate, g_BlockWorkingSetTrim, g_BlockErrorLogs, g_PerMonitorDpiAware, g_DebugLog);
}

static void CloseDebugLog(BOOL processTerminating) {
    if (g_LogFile != INVALID_HANDLE_VALUE) {
        if (processTerminating) {
            /* At process exit, other threads are already terminated and may have
             * died holding g_LogLock. Write unlocked and do not delete the lock. */
            LogMsgUnlocked(
                "Summary: DisplayBlocked=%ld DisplayPassed=%ld WorkingSetTrimBlocked=%ld ErrorLogBlocked=%ld UILogBlocked=%ld LoadFailLogBlocked=%ld",
                g_CountDisplayBlocked, g_CountDisplayPassed, g_CountTrimBlocked,
                g_CountErrorLogBlocked, g_CountUiLogBlocked, g_CountLoadFailBlocked);
            FlushFileBuffers(g_LogFile);
            CloseHandle(g_LogFile);
            g_LogFile = INVALID_HANDLE_VALUE;
            return;
        }

        LogMsg("Summary: DisplayBlocked=%ld DisplayPassed=%ld WorkingSetTrimBlocked=%ld ErrorLogBlocked=%ld UILogBlocked=%ld LoadFailLogBlocked=%ld",
               g_CountDisplayBlocked, g_CountDisplayPassed, g_CountTrimBlocked,
               g_CountErrorLogBlocked, g_CountUiLogBlocked, g_CountLoadFailBlocked);
        FlushFileBuffers(g_LogFile);
        CloseHandle(g_LogFile);
        g_LogFile = INVALID_HANDLE_VALUE;
    }

    if (!processTerminating && g_LogLockInit) {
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
            DWORD err = GetLastError();
            if (err == ERROR_ACCESS_DENIED) {
                LogMsg("DPI: awareness already set (SetProcessDpiAwarenessContext err=%lu)", err);
                return;
            }
            LogMsg("DPI: SetProcessDpiAwarenessContext failed (err=%lu), trying fallback", err);
        }
    }

    if (SetProcessDPIAware()) {
        LogMsg("DPI: fallback SetProcessDPIAware() returned TRUE");
    } else {
        LogMsg("DPI: fallback SetProcessDPIAware() returned FALSE (err=%lu)", GetLastError());
    }
}

/* ---------------------------------------------------------------------------
 * Fix 1: Native-Hz borderless fullscreen
 *        Hooks USER32.DLL!ChangeDisplaySettingsA and ChangeDisplaySettingsExA
 * --------------------------------------------------------------------------- */

typedef LONG (WINAPI *PFN_ChangeDisplaySettingsA)(DEVMODEA*, DWORD);
typedef LONG (WINAPI *PFN_ChangeDisplaySettingsExA)(LPCSTR, DEVMODEA*, HWND, DWORD, LPVOID);

static PFN_ChangeDisplaySettingsA   g_RealChangeDisplaySettingsA   = NULL;
static PFN_ChangeDisplaySettingsExA g_RealChangeDisplaySettingsExA = NULL;

static BOOL ShouldBlockDisplayChange(LPCSTR lpszDeviceName, DEVMODEA* lpDevMode, DWORD dwFlags, const char* fnLabel) {
    if (lpDevMode == NULL) {
        InterlockedIncrement(&g_CountDisplayPassed);
        LogMsg("%s PASSED: lpDevMode=NULL (restore default, flags=0x%lX)", fnLabel, dwFlags);
        return FALSE;
    }

    const DWORD requiredFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    if ((lpDevMode->dmFields & requiredFields) != requiredFields) {
        InterlockedIncrement(&g_CountDisplayPassed);
        LogMsg("%s PASSED: missing width/height dmFields=0x%lX (flags=0x%lX)",
               fnLabel, lpDevMode->dmFields, dwFlags);
        return FALSE;
    }

    DEVMODEA cur;
    ZeroMemory(&cur, sizeof(cur));
    cur.dmSize = sizeof(cur);

    if (EnumDisplaySettingsA(lpszDeviceName, ENUM_CURRENT_SETTINGS, &cur)) {
        BOOL sizeMatches = (lpDevMode->dmPelsWidth == cur.dmPelsWidth &&
                            lpDevMode->dmPelsHeight == cur.dmPelsHeight);
        BOOL bppMatches  = ((lpDevMode->dmFields & DM_BITSPERPEL) == 0 ||
                            lpDevMode->dmBitsPerPel == cur.dmBitsPerPel);

        if (sizeMatches && bppMatches) {
            InterlockedIncrement(&g_CountDisplayBlocked);
            LogMsg("%s BLOCKED: requested %lux%lu@%luHz, kept desktop %lux%lu@%luHz (flags=0x%lX)",
                   fnLabel,
                   lpDevMode->dmPelsWidth, lpDevMode->dmPelsHeight, lpDevMode->dmDisplayFrequency,
                   cur.dmPelsWidth, cur.dmPelsHeight, cur.dmDisplayFrequency, dwFlags);
            return TRUE;
        }

        InterlockedIncrement(&g_CountDisplayPassed);
        LogMsg("%s PASSED: requested %lux%lu@%luHz vs desktop %lux%lu@%luHz (flags=0x%lX)",
               fnLabel,
               lpDevMode->dmPelsWidth, lpDevMode->dmPelsHeight, lpDevMode->dmDisplayFrequency,
               cur.dmPelsWidth, cur.dmPelsHeight, cur.dmDisplayFrequency, dwFlags);
    }

    return FALSE;
}

static LONG WINAPI Hook_ChangeDisplaySettingsA(DEVMODEA* lpDevMode, DWORD dwFlags) {
    if (ShouldBlockDisplayChange(NULL, lpDevMode, dwFlags, "ChangeDisplaySettingsA")) {
        return DISP_CHANGE_SUCCESSFUL;
    }
    if (g_RealChangeDisplaySettingsA != NULL) {
        return g_RealChangeDisplaySettingsA(lpDevMode, dwFlags);
    }
    return DISP_CHANGE_FAILED;
}

static LONG WINAPI Hook_ChangeDisplaySettingsExA(
    LPCSTR lpszDeviceName,
    DEVMODEA* lpDevMode,
    HWND hwnd,
    DWORD dwFlags,
    LPVOID lParam)
{
    if (ShouldBlockDisplayChange(lpszDeviceName, lpDevMode, dwFlags, "ChangeDisplaySettingsExA")) {
        return DISP_CHANGE_SUCCESSFUL;
    }
    if (g_RealChangeDisplaySettingsExA != NULL) {
        return g_RealChangeDisplaySettingsExA(lpszDeviceName, lpDevMode, hwnd, dwFlags, lParam);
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
        if (hProcess == GetCurrentProcess() || GetProcessId(hProcess) == GetCurrentProcessId()) {
            LONG count = InterlockedIncrement(&g_CountTrimBlocked);
            LogMsg("SetProcessWorkingSetSize(-1, -1) BLOCKED (total=%ld)", count);
            return TRUE;
        }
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

#define WRITE_LIKE_ACCESS \
    (GENERIC_WRITE | GENERIC_ALL | MAXIMUM_ALLOWED | FILE_WRITE_DATA | FILE_APPEND_DATA)

typedef HANDLE (WINAPI *PFN_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE (WINAPI *PFN_CreateFileW)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);

static PFN_CreateFileA g_RealCreateFileA = NULL;
static PFN_CreateFileW g_RealCreateFileW = NULL;

static volatile LONG* GetBlockedLogCounterA(LPCSTR path, const char** outLabel) {
    const char* name = path;
    for (const char* p = path; *p != '\0'; ++p) {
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
    for (const wchar_t* p = path; *p != L'\0'; ++p) {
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
    if ((dwDesiredAccess & WRITE_LIKE_ACCESS) != 0 && lpFileName != NULL) {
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
    if ((dwDesiredAccess & WRITE_LIKE_ACCESS) != 0 && lpFileName != NULL) {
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
    MEMORY_BASIC_INFORMATION mbi;
    DWORD targetProt = PAGE_READWRITE;
    if (VirtualQuery(&iatThunk->u1.Function, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        if (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) {
            targetProt = PAGE_EXECUTE_READWRITE;
        }
    }

    DWORD oldProt = 0;
    *outReal = (void*)iatThunk->u1.Function;
    if (VirtualProtect(&iatThunk->u1.Function, sizeof(DWORD), targetProt, &oldProt)) {
        iatThunk->u1.Function = (DWORD)hookFn;
        VirtualProtect(&iatThunk->u1.Function, sizeof(DWORD), oldProt, &oldProt);
        LogMsg("IAT hook installed: %s", label);
    } else {
        LogMsg("IAT hook FAILED (VirtualProtect err=%lu): %s", GetLastError(), label);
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
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_IMPORT) {
        return;
    }

    IMAGE_DATA_DIRECTORY* importDir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (importDir->VirtualAddress == 0 || importDir->Size == 0) {
        return;
    }

    IMAGE_IMPORT_DESCRIPTOR* desc = (IMAGE_IMPORT_DESCRIPTOR*)(base + importDir->VirtualAddress);
    for (; desc->Name != 0; ++desc) {
        if (desc->OriginalFirstThunk == 0 || desc->FirstThunk == 0) {
            continue;
        }

        const char* dllName = (const char*)(base + desc->Name);
        BOOL isUser32   = (_stricmp(dllName, "USER32.DLL") == 0);
        BOOL isKernel32 = (_stricmp(dllName, "KERNEL32.DLL") == 0);

        if (!isUser32 && !isKernel32) {
            continue;
        }

        IMAGE_THUNK_DATA32* origThunk = (IMAGE_THUNK_DATA32*)(base + desc->OriginalFirstThunk);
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
                } else if (g_PreserveRefreshRate && strcmp(fnName, "ChangeDisplaySettingsExA") == 0) {
                    PatchIatEntry(iatThunk, (void*)&Hook_ChangeDisplaySettingsExA,
                                  (void**)&g_RealChangeDisplaySettingsExA, "USER32.DLL!ChangeDisplaySettingsExA");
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
        if (!LoadRealVersionDll()) {
            return FALSE;
        }
        if (!IsTargetGameProcess()) {
            return TRUE; /* Transparent proxy only for non-game.bin 32-bit processes */
        }
        if (HasXignCodeDir(hinstDLL)) {
            return TRUE; /* Unconditional safety guard: never hook XIGNCODE3 clients */
        }

        /* Pin DLL in memory so patched IAT entries can never dangle on FreeLibrary */
        HMODULE self = NULL;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                           (LPCWSTR)&DllMain, &self);

        LoadConfig(hinstDLL);
        InitDebugLog();
        ApplyDpiAwareness();
        InstallIatHooks();
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        BOOL processTerminating = (lpReserved != NULL);
        CloseDebugLog(processTerminating);
        if (!processTerminating && g_RealVersion != NULL) {
            FreeLibrary(g_RealVersion);
            g_RealVersion = NULL;
        }
    }
    return TRUE;
}
