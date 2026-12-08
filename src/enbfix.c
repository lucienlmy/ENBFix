// ENBFix.asi - forces GTA V (Legacy) to use ENBSeries d3d11.dll from the game folder
// when the game loads C:\Windows\System32\d3d11.dll by its full path.
// Loaded by the ASI loader (dinput8.dll). Writes ENBFix.log next to GTA5.exe.
#include <windows.h>
#include <dxgi.h>
#include <wchar.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "MinHook.h"

typedef HMODULE (WINAPI *LoadLibraryExW_t)(LPCWSTR, HANDLE, DWORD);
static LoadLibraryExW_t g_origLoadLibraryExW = NULL;

static HMODULE g_self = NULL;
static HMODULE g_enb = NULL;
static ULONG_PTR g_enbBase = 0, g_enbEnd = 0;
static WCHAR g_sysD3D11[MAX_PATH];
static WCHAR g_sysNative[MAX_PATH];
static WCHAR g_enbPath[MAX_PATH];
static WCHAR g_logPath[MAX_PATH];
static CRITICAL_SECTION g_logCs;
static DWORD g_tlsBusy = TLS_OUT_OF_INDEXES;
static volatile LONG g_redirects;
static BOOL g_legacy;
static BOOL g_windowRoute = TRUE;
static BOOL g_windowHookActive;
static WCHAR g_routes[4096];
static volatile LONG g_evReported, g_pairReported;

static void ReportExporters(void);

static void Log(const char *fmt, ...)
{
    char buf[1024];
    SYSTEMTIME st; GetLocalTime(&st);
    int n = _snprintf(buf, sizeof(buf), "%02d:%02d:%02d.%03d [%5lu] ",
                      st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, GetCurrentThreadId());
    va_list ap; va_start(ap, fmt);
    int written = vsnprintf(buf + n, sizeof(buf) - n - 2, fmt, ap);
    va_end(ap);
    if (written < 0) return;
    n += written;
    if (n > (int)sizeof(buf) - 3) n = (int)sizeof(buf) - 3;
    buf[n++] = '\r'; buf[n++] = '\n';
    EnterCriticalSection(&g_logCs);
    HANDLE h = CreateFileW(g_logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, buf, n, &w, NULL); CloseHandle(h); }
    LeaveCriticalSection(&g_logCs);
}

static void ModuleNameFromAddr(void *addr, char *out, size_t cap)
{
    HMODULE m = NULL; out[0] = 0;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)addr, &m) && m) {
        char p[MAX_PATH];
        DWORD len = GetModuleFileNameA(m, p, MAX_PATH);
        if (len && len < MAX_PATH) {
            const char *s = strrchr(p, '\\');
            snprintf(out, cap, "%s", s ? s + 1 : p);
            return;
        }
    }
    _snprintf(out, cap, "?");
}

static void SetEnbRange(HMODULE m)
{
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)m;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((BYTE *)m + dos->e_lfanew);
    g_enbBase = (ULONG_PTR)m;
    g_enbEnd = g_enbBase + nt->OptionalHeader.SizeOfImage;
}

// True if any frame of the current call stack is inside ENB's d3d11.dll
static BOOL CalledFromEnb(void)
{
    if (!g_enbBase) return FALSE;
    void *frames[48];
    USHORT n = RtlCaptureStackBackTrace(0, 48, frames, NULL);
    for (USHORT i = 0; i < n; i++) {
        ULONG_PTR a = (ULONG_PTR)frames[i];
        if (a >= g_enbBase && a < g_enbEnd) return TRUE;
    }
    return FALSE;
}

static BOOL IsSystemD3D11(LPCWSTR name)
{
    if (!name) return FALSE;
    if (!_wcsnicmp(name, L"\\\\?\\", 4)) name += 4;
    return !_wcsicmp(name, g_sysD3D11) || (g_sysNative[0] && !_wcsicmp(name, g_sysNative));
}

static HMODULE LoadEnb(void)
{
    if (g_enb) return g_enb;
    TlsSetValue(g_tlsBusy, (LPVOID)1);
    HMODULE m = g_origLoadLibraryExW(g_enbPath, NULL, 0);
    DWORD error = GetLastError();
    TlsSetValue(g_tlsBusy, (LPVOID)0);
    if (m) {
        // extra reference so nobody can unload ENB with a single FreeLibrary
        HMODULE extra = NULL;
        GetModuleHandleExW(0, g_enbPath, &extra);
        SetEnbRange(m);
        g_enb = m;
        Log("ENB loaded: %ls at %p", g_enbPath, m);
    } else {
        Log("ERROR: failed to load ENB %ls, Win32=%lu", g_enbPath, error);
    }
    return m;
}


// ---- Route non-game callers (Social Club overlay etc.) around ENB ----
typedef HRESULT (WINAPI *CreateDevice_t)(void*, int, HMODULE, UINT, const void*, UINT, UINT, void**, void*, void**);
typedef HRESULT (WINAPI *CreateDeviceAndSwapChain_t)(void*, int, HMODULE, UINT, const void*, UINT, UINT, const void*, void**, void**, void*, void**);
static CreateDevice_t g_enbCreateDevice = NULL;
static CreateDeviceAndSwapChain_t g_enbCreateDeviceAndSwapChain = NULL;
static HMODULE g_sys = NULL;
static HMODULE g_game = NULL;

// Read-only samples of the public ENB entry points. A change is observable;
// its author and its effect on rendering cannot be inferred from these bytes.
static struct {
    const char *name;
    const BYTE *entry;
    BYTE last[8];
    unsigned changes;
} g_watch[] = { {"D3D11CreateDevice", NULL, {0}, 0}, {"D3D11CreateDeviceAndSwapChain", NULL, {0}, 0} };

static void ObserveExports(const char *checkpoint, BOOL initial)
{
    EnterCriticalSection(&g_logCs);
    for (unsigned i=0; i<sizeof(g_watch)/sizeof(g_watch[0]); ++i) {
        if (initial) g_watch[i].entry=(const BYTE *)GetProcAddress(g_enb,g_watch[i].name);
        if (!g_watch[i].entry) {
            if (initial) Log("WARN: local d3d11.dll does not export %s",g_watch[i].name);
            continue;
        }
        BYTE now[8];
        SIZE_T read=0;
        if (!ReadProcessMemory(GetCurrentProcess(),g_watch[i].entry,now,sizeof(now),&read) || read!=sizeof(now)) continue;
        if (!initial && memcmp(now,g_watch[i].last,sizeof(now))) {
            ++g_watch[i].changes;
            Log("%s %s entry bytes changed at checkpoint=%s, observed changes=%u; writer unknown",
                g_legacy || g_watch[i].changes>1 ? "CONFLICT RISK:" : "INFO:",
                g_watch[i].name,checkpoint,g_watch[i].changes);
        }
        memcpy(g_watch[i].last,now,sizeof(now));
    }
    LeaveCriticalSection(&g_logCs);
}

static void ReportExporters(void)
{
    if (!GetModuleHandleW(L"EVEM.asi")) return;
    if (!InterlockedExchange(&g_evReported, 1))
        Log("%s EVEM.asi loaded; ENBFix export hooks=%s", g_legacy || g_windowHookActive ? "CONFLICT RISK:" : "INFO:",
            g_legacy ? "legacy device routing" : g_windowHookActive ? "swap-chain window filter; verify Present and export" : "off");
    const WCHAR *names[] = { L"ExtendedVideoExport.asi", L"EVER.asi", L"MMEVE.asi" };
    for (unsigned i = 0; i < sizeof(names)/sizeof(names[0]); ++i)
        if (GetModuleHandleW(names[i]) && !InterlockedExchange(&g_pairReported, 1))
            Log("CONFLICT: EVEM.asi and %ls are both loaded; EVEM documents these exporters as incompatible", names[i]);
}

static BOOL RouteToEnb(void *ret, const char **reason)
{
    HMODULE owner = NULL;
    WCHAR path[MAX_PATH];
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)ret, &owner)) {
        DWORD n = GetModuleFileNameW(owner, path, MAX_PATH);
        if (n && n < MAX_PATH) {
            WCHAR *base = wcsrchr(path, L'\\');
            base = base ? base + 1 : path;
            size_t len = wcslen(base);
            for (const WCHAR *p = g_routes; *p; p += wcslen(p) + 1) {
                if (!_wcsnicmp(p, base, len) && p[len] == L'=') {
                    if (!_wcsicmp(p+len+1,L"enb")) { *reason="INI override"; return TRUE; }
                    if (!_wcsicmp(p+len+1,L"system")) { *reason="INI override"; return FALSE; }
                }
            }
        }
    }
    *reason = owner == g_game ? "game executable" : "explicit system path from another module";
    return owner == g_game;
}

static HMODULE SysD3D11(void)
{
    if (!g_sys) {
        TlsSetValue(g_tlsBusy, (LPVOID)1);
        g_sys = g_origLoadLibraryExW(g_sysD3D11, NULL, 0);
        TlsSetValue(g_tlsBusy, (LPVOID)0);
        Log("System d3d11 handle: %p", g_sys);
    }
    return g_sys;
}

static BOOL CallerIsGame(void *ret, char *name, size_t cap)
{
    HMODULE m = NULL;
    ModuleNameFromAddr(ret, name, cap);
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)ret, &m) && m)
        return m == g_game || m == g_enb;
    return TRUE; // unknown memory (e.g. unpacked game code) -> treat as game
}

static HRESULT WINAPI Hook_CreateDevice(void *a, int dt, HMODULE sw, UINT fl, const void *lv, UINT n, UINT sdk,
                                        void **dev, void *outlv, void **ctx)
{
    char who[MAX_PATH];
    if (!CallerIsGame(__builtin_return_address(0), who, sizeof(who))) {
        CreateDevice_t f = (CreateDevice_t)GetProcAddress(SysD3D11(), "D3D11CreateDevice");
        HRESULT hr = f ? f(a, dt, sw, fl, lv, n, sdk, dev, outlv, ctx) : E_FAIL;
        Log("D3D11CreateDevice from %s -> system d3d11, hr=0x%08lx", who, (unsigned long)hr);
        return hr;
    }
    HRESULT hr = g_enbCreateDevice(a, dt, sw, fl, lv, n, sdk, dev, outlv, ctx);
    Log("D3D11CreateDevice from %s -> ENB, hr=0x%08lx", who, (unsigned long)hr);
    return hr;
}

static HRESULT WINAPI Hook_CreateDeviceAndSwapChain(void *a, int dt, HMODULE sw, UINT fl, const void *lv, UINT n, UINT sdk,
                                                    const void *scd, void **sc, void **dev, void *outlv, void **ctx)
{
    char who[MAX_PATH];
    WCHAR cls[128] = {0};
    const DXGI_SWAP_CHAIN_DESC *desc = (const DXGI_SWAP_CHAIN_DESC *)scd;
    if (desc && desc->OutputWindow) GetClassNameW(desc->OutputWindow, cls, 128);
    BOOL game = CallerIsGame(__builtin_return_address(0), who, sizeof(who));
    BOOL overlay = !_wcsicmp(cls,L"RGSCD3D11_TEMPWINDOW");
    if (g_legacy ? !game : overlay) {
        Log("SWAPCHAIN begin caller=%s window=%ls route=system reason=%s",who,cls,
            g_legacy ? "legacy caller routing" : "Social Club temporary window");
        CreateDeviceAndSwapChain_t f = (CreateDeviceAndSwapChain_t)GetProcAddress(SysD3D11(), "D3D11CreateDeviceAndSwapChain");
        HRESULT hr = f ? f(a, dt, sw, fl, lv, n, sdk, scd, sc, dev, outlv, ctx) : E_FAIL;
        Log("D3D11CreateDeviceAndSwapChain from %s -> system d3d11, hr=0x%08lx", who, (unsigned long)hr);
        return hr;
    }
    Log("SWAPCHAIN begin caller=%s window=%ls route=ENB",who,cls);
    HRESULT hr = g_enbCreateDeviceAndSwapChain(a, dt, sw, fl, lv, n, sdk, scd, sc, dev, outlv, ctx);
    Log("D3D11CreateDeviceAndSwapChain from %s -> ENB, hr=0x%08lx", who, (unsigned long)hr);
    return hr;
}

static void HookEnbExports(void)
{
    if (!g_enb) return;
    g_game = GetModuleHandleW(NULL);
    void *p1 = (void *)GetProcAddress(g_enb, "D3D11CreateDevice");
    void *p2 = (void *)GetProcAddress(g_enb, "D3D11CreateDeviceAndSwapChain");
    int ok = 0;
    if (g_legacy && p1 && MH_CreateHook(p1, (LPVOID)Hook_CreateDevice, (LPVOID *)&g_enbCreateDevice) == MH_OK &&
        MH_EnableHook(p1) == MH_OK) ok++;
    if (p2 && MH_CreateHook(p2, (LPVOID)Hook_CreateDeviceAndSwapChain, (LPVOID *)&g_enbCreateDeviceAndSwapChain) == MH_OK &&
        MH_EnableHook(p2) == MH_OK) { ok++; g_windowHookActive = !g_legacy; }
    Log("%s ENB export hooks installed: %d of %d", ok == (g_legacy ? 2 : 1) ? "INFO:" : "WARN:", ok, g_legacy ? 2 : 1);
}

static HMODULE WINAPI Hook_LoadLibraryExW(LPCWSTR name, HANDLE file, DWORD flags)
{
    DWORD incomingError = GetLastError();
    BOOL busy = TlsGetValue(g_tlsBusy) != NULL;
    SetLastError(incomingError);
    if (busy) return g_origLoadLibraryExW(name, file, flags);
    if (!IsSystemD3D11(name)) {
        const WCHAR *ext = name ? wcsrchr(name, L'.') : NULL;
        if (ext && !_wcsicmp(ext,L".asi")) {
            HMODULE mod = g_origLoadLibraryExW(name,file,flags);
            DWORD err = GetLastError();
            if (mod) { ReportExporters(); ObserveExports("after ASI load",FALSE); }
            else Log("ERROR: ASI load failed path=%ls flags=0x%lx Win32=%lu",name,flags,err);
            SetLastError(err);
            return mod;
        }
        return g_origLoadLibraryExW(name, file, flags);
    }

    char caller[MAX_PATH];
    ModuleNameFromAddr(__builtin_return_address(0), caller, sizeof(caller));

    const char *reason = "legacy routing";
    BOOL enb = FALSE;
    if (file || flags & (DONT_RESOLVE_DLL_REFERENCES | LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE))
        reason = "resource or non-executable request";
    else if (CalledFromEnb()) reason = "ENB requested original runtime";
    else enb = g_legacy || RouteToEnb(__builtin_return_address(0), &reason);

    HMODULE ref = NULL;
    if (enb && g_enb && GetModuleHandleExW(0, g_enbPath, &ref)) {
        Log("REDIRECT #%ld caller=%s -> ENB reason=%s flags=0x%lx", InterlockedIncrement(&g_redirects), caller, reason, flags);
        SetLastError(incomingError);
        return ref;
    }
    if (enb) Log("WARN: ENB unavailable for caller=%s; using requested system runtime", caller);
    SetLastError(incomingError);
    HMODULE real = g_origLoadLibraryExW(name, file, flags);
    DWORD error = GetLastError();
    if (!real) Log("ERROR: caller=%s path=%ls flags=0x%lx Win32=%lu", caller, name, flags, error);
    else Log("LOAD caller=%s -> system reason=%s flags=0x%lx", caller, reason, flags);
    ReportExporters();
    SetLastError(error);
    return real;
}


// ---- In-game notification via ScriptHookV (optional, loaded dynamically) ----
typedef void (*scriptRegister_t)(HMODULE, void (*)(void));
typedef void (*scriptWait_t)(DWORD);
typedef void (*nativeInit_t)(UINT64);
typedef void (*nativePush64_t)(UINT64);
typedef PUINT64 (*nativeCall_t)(void);
static scriptWait_t p_scriptWait;
static nativeInit_t p_nativeInit;
static nativePush64_t p_nativePush64;
static nativeCall_t p_nativeCall;

static const char g_notifyText[] = "Patched by ~b~bezsonnica~s~";

static void ShowNotification(const char *text)
{
    p_nativeInit(0x202709F4C58A0424ULL);            // BEGIN_TEXT_COMMAND_THEFEED_POST
    p_nativePush64((UINT64)(ULONG_PTR)"STRING");
    p_nativeCall();
    p_nativeInit(0x6C188BE134E074AAULL);            // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
    p_nativePush64((UINT64)(ULONG_PTR)text);
    p_nativeCall();
    p_nativeInit(0x2ED7843F8F801023ULL);            // END_TEXT_COMMAND_THEFEED_POST_TICKER
    p_nativePush64(0);                              // blink
    p_nativePush64(1);                              // show in brief
    p_nativeCall();
}

static void NotifyScriptMain(void)
{
    p_scriptWait(3000);
    ReportExporters();
    ObserveExports("Story Mode notification",FALSE);
    ShowNotification(g_notifyText);
    Log("Notification shown");
    for (;;) p_scriptWait(1000);
}

static void RegisterNotifyScript(void)
{
    HMODULE shv = LoadLibraryW(L"ScriptHookV.dll");
    if (!shv) { Log("ScriptHookV.dll not found, notification disabled"); return; }
    scriptRegister_t reg = (scriptRegister_t)GetProcAddress(shv, "?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z");
    p_scriptWait   = (scriptWait_t)GetProcAddress(shv, "?scriptWait@@YAXK@Z");
    p_nativeInit   = (nativeInit_t)GetProcAddress(shv, "?nativeInit@@YAX_K@Z");
    p_nativePush64 = (nativePush64_t)GetProcAddress(shv, "?nativePush64@@YAX_K@Z");
    p_nativeCall   = (nativeCall_t)GetProcAddress(shv, "?nativeCall@@YAPEA_KXZ");
    if (!reg || !p_scriptWait || !p_nativeInit || !p_nativePush64 || !p_nativeCall) {
        Log("ScriptHookV exports not found, notification disabled");
        return;
    }
    reg(g_self, NotifyScriptMain);
    Log("Notification script registered");
}

// Diagnostic experiment: route only the first matching game window.
// Publish the one-shot flag before loading/calling ENB, so nested calls go
// straight to the original system routine rather than reentering ENB.
static CreateDeviceAndSwapChain_t g_systemSwapChainOriginal;
static volatile LONG g_gameWindowClaimed;
static volatile LONG g_systemCalls;

static BOOL IsGameWindowClass(const WCHAR *name)
{
    return !_wcsicmp(name, L"grcWindow");
}

static FARPROC ReportEnbExport(HMODULE enb, const char *name, FARPROC trampoline,
                               FARPROC *systemResult, const char **classification)
{
    FARPROC local = GetProcAddress(enb, name);
    DWORD localError = local ? ERROR_SUCCESS : GetLastError();
    FARPROC system = GetProcAddress(g_sys, name);
    HMODULE owner = NULL;
    if (local) GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                  GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                  (LPCWSTR)local, &owner);
    const char *kind = !local ? "missing" :
                       local == trampoline ? "system-trampoline" :
                       local == system ? "same-as-system-export" :
                       owner == enb ? "inside-local-dll" :
                       owner == g_sys ? "inside-system-dll" :
                       owner ? "other-module" : "unknown-owner";
    char ownerName[MAX_PATH] = "?";
    if (owner && owner != enb && owner != g_sys)
        ModuleNameFromAddr((void *)local, ownerName, sizeof(ownerName));
    Log("ENB EXPORT name=%s status=%s owner=%s enb=%p system=%p win32=%lu",
        name, kind, !owner ? "unknown" : owner == enb ? "local" :
        owner == g_sys ? "system" : ownerName, (void *)local, (void *)system,
        (unsigned long)localError);
    if (systemResult) *systemResult = system;
    if (classification) *classification = kind;
    return local;
}

static BOOL ReadEnbImage(DWORD offset, void *out, SIZE_T length)
{
    SIZE_T size = g_enbEnd > g_enbBase ? g_enbEnd - g_enbBase : 0;
    SIZE_T read = 0;
    return offset < size && length <= size - offset &&
           ReadProcessMemory(GetCurrentProcess(), (void *)(g_enbBase + offset), out,
                             length, &read) && read == length;
}

static FARPROC FindLocalSwapChainExport(HMODULE enb, DWORD *entryRva, const char **status)
{
    static const char name[] = "D3D11CreateDeviceAndSwapChain";
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    IMAGE_EXPORT_DIRECTORY table;
    *status = "invalid-image";
    if ((ULONG_PTR)enb != g_enbBase || enb == g_sys ||
        !ReadEnbImage(0, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < (LONG)sizeof(dos) ||
        !ReadEnbImage((DWORD)dos.e_lfanew, &nt, sizeof(nt)) ||
        nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt.OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT)
        return NULL;
    IMAGE_DATA_DIRECTORY d = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    *status = "invalid-export-table";
    if (!d.VirtualAddress || d.Size < sizeof(table) ||
        !ReadEnbImage(d.VirtualAddress, &table, sizeof(table)) ||
        !table.AddressOfNames || !table.AddressOfNameOrdinals || !table.AddressOfFunctions ||
        table.NumberOfNames > 4096 || table.NumberOfFunctions > 4096)
        return NULL;

    SIZE_T size = g_enbEnd - g_enbBase;
    if (table.AddressOfNames >= size ||
        table.NumberOfNames > (size - table.AddressOfNames) / sizeof(DWORD) ||
        table.AddressOfNameOrdinals >= size ||
        table.NumberOfNames > (size - table.AddressOfNameOrdinals) / sizeof(WORD) ||
        table.AddressOfFunctions >= size ||
        table.NumberOfFunctions > (size - table.AddressOfFunctions) / sizeof(DWORD))
        return NULL;

    for (DWORD i = 0; i < table.NumberOfNames; ++i) {
        DWORD nameRva;
        char candidate[sizeof(name)];
        if (!ReadEnbImage(table.AddressOfNames + i * sizeof(DWORD), &nameRva, sizeof(nameRva)))
            return NULL;
        if (!ReadEnbImage(nameRva, candidate, sizeof(candidate)) ||
            memcmp(candidate, name, sizeof(name)))
            continue;
        WORD ordinal;
        DWORD rva;
        if (!ReadEnbImage(table.AddressOfNameOrdinals + i * sizeof(WORD), &ordinal, sizeof(ordinal)) ||
            ordinal >= table.NumberOfFunctions ||
            !ReadEnbImage(table.AddressOfFunctions + ordinal * sizeof(DWORD), &rva, sizeof(rva)) ||
            !rva || rva >= size)
            return NULL;
        *entryRva = rva;
        if (rva >= d.VirtualAddress && rva - d.VirtualAddress < d.Size) {
            *status = "forwarder";
            return NULL;
        }
        FARPROC entry = (FARPROC)(g_enbBase + rva);
        MEMORY_BASIC_INFORMATION m;
        *status = "not-local-executable";
        if (!VirtualQuery((void *)entry, &m, sizeof(m)) || m.AllocationBase != enb ||
            m.Type != MEM_IMAGE || m.State != MEM_COMMIT || (m.Protect & PAGE_GUARD) ||
            !(m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
            return NULL;
        *status = "local-executable";
        return entry;
    }
    *status = "missing";
    return NULL;
}

static HRESULT WINAPI Hook_FirstSystemGameSwapChain(
    void *a, int dt, HMODULE sw, UINT fl, const void *lv, UINT n, UINT sdk,
    const void *scd, void **sc, void **dev, void *outlv, void **ctx)
{
    DWORD incoming = GetLastError();
    const DXGI_SWAP_CHAIN_DESC *desc = (const DXGI_SWAP_CHAIN_DESC *)scd;
    WCHAR cls[128] = {0};
    if (desc && desc->OutputWindow) GetClassNameW(desc->OutputWindow, cls, 128);
    BOOL gameWindow = IsGameWindowClass(cls);
    BOOL selected = gameWindow && InterlockedCompareExchange(&g_gameWindowClaimed, 1, 0) == 0;
    LONG count = InterlockedIncrement(&g_systemCalls);
    CreateDeviceAndSwapChain_t target = g_systemSwapChainOriginal;
    BOOL enbRoute = FALSE;
    if (selected) {
        char caller[MAX_PATH];
        ModuleNameFromAddr(__builtin_return_address(0), caller, sizeof(caller));
        Log("GAME WINDOW matched: caller=%s window=%ls; loading ENB now", caller, cls);
        HMODULE enb = LoadEnb();
        if (enb) {
            const char *status = NULL;
            DWORD rva = 0;
            FARPROC systemEntry = NULL;
            ReportEnbExport(enb, "D3D11CreateDeviceAndSwapChain",
                            (FARPROC)g_systemSwapChainOriginal, &systemEntry, NULL);
            CreateDeviceAndSwapChain_t entry =
                (CreateDeviceAndSwapChain_t)FindLocalSwapChainExport(enb, &rva, &status);
            Log("ENB DIRECT EXPORT status=%s rva=0x%08lx address=%p",
                status, (unsigned long)rva, (void *)entry);
            if (entry && entry != g_systemSwapChainOriginal && (FARPROC)entry != systemEntry) {
                target = entry;
                enbRoute = TRUE;
                Log("GAME WINDOW route=ENB source=local-export-table");
            } else {
                Log("WARN: ENB swap-chain status=%s; route=system", status);
            }
        } else {
            Log("WARN: ENB unavailable; game window route=system");
        }
    } else if (count <= 24) {
        Log("SWAPCHAIN pass-through window=%ls route=system", cls);
    }

    SetLastError(incoming);
    HRESULT hr = target(a, dt, sw, fl, lv, n, sdk, scd, sc, dev, outlv, ctx);
    DWORD outgoing = GetLastError();
    if (selected) Log("GAME WINDOW result route=%s hr=0x%08lx",
                      enbRoute ? "ENB" : "system", (unsigned long)hr);
    SetLastError(outgoing);
    return hr;
}

static void Init(void)
{
    InitializeCriticalSection(&g_logCs);
    g_tlsBusy = TlsAlloc();

    WCHAR dir[MAX_PATH];
    DWORD len = GetModuleFileNameW(NULL, dir, MAX_PATH);
    if (!len || len >= MAX_PATH) return;
    WCHAR *s = wcsrchr(dir, L'\\'); if (s) *s = 0;
    if (swprintf(g_logPath, MAX_PATH, L"%ls\\ENBFix.log", dir) < 0 ||
        swprintf(g_enbPath, MAX_PATH, L"%ls\\d3d11.dll", dir) < 0) return;
    WCHAR previous[MAX_PATH], ini[MAX_PATH];
    if (swprintf(previous, MAX_PATH, L"%ls\\ENBFix.previous.log", dir) > 0)
        MoveFileExW(g_logPath, previous, MOVEFILE_REPLACE_EXISTING);
    if (swprintf(ini, MAX_PATH, L"%ls\\ENBFix.ini", dir) > 0) {
        g_legacy = GetPrivateProfileIntW(L"Compatibility", L"LegacyExportHooks", 0, ini) != 0;
        g_windowRoute = GetPrivateProfileIntW(L"Compatibility", L"RouteSocialClubWindow", 1, ini) != 0;
        DWORD used = GetPrivateProfileSectionW(L"Routes", g_routes, 4096, ini);
        if (used == 4094) { g_routes[0]=0; Log("WARN: [Routes] too large; ignoring overrides"); }
    }

    WCHAR sys[MAX_PATH];
    len = GetSystemDirectoryW(sys, MAX_PATH);
    if (!len || len >= MAX_PATH || swprintf(g_sysD3D11, MAX_PATH, L"%ls\\d3d11.dll", sys) < 0) return;
    len = GetWindowsDirectoryW(sys, MAX_PATH);
    if (len && len < MAX_PATH && swprintf(g_sysNative, MAX_PATH, L"%ls\\Sysnative\\d3d11.dll",sys)<0)
        g_sysNative[0]=0;

    g_game = GetModuleHandleW(NULL);
    Log("ENBFix 1.2-direct-export-test started. PID=%lu game dir=%ls mode=diagnostic game window", GetCurrentProcessId(), dir);
    if (g_tlsBusy == TLS_OUT_OF_INDEXES) { Log("ERROR: TLS allocation failed; routing disabled"); return; }
    Log("System d3d11: %ls", g_sysD3D11);

    if (GetFileAttributesW(g_enbPath) == INVALID_FILE_ATTRIBUTES) {
        Log("ERROR: %ls not found, nothing to do", g_enbPath);
        return;
    }
    HMODULE already = GetModuleHandleW(L"d3d11.dll");
    if (already) {
        char p[MAX_PATH]; GetModuleFileNameA(already, p, MAX_PATH);
        Log("Note: d3d11.dll already loaded before ENBFix: %s", p);
    }

    g_origLoadLibraryExW = LoadLibraryExW;
    g_sys = GetModuleHandleW(g_sysD3D11);
    BOOL wasLoaded = g_sys != NULL;
    if (!g_sys) g_sys = LoadLibraryExW(g_sysD3D11, NULL, 0);
    if (!g_sys) { Log("ERROR: system Direct3D load failed"); return; }
    Log("System Direct3D was already loaded: %s", wasLoaded ? "yes" : "no");
    FARPROC target = GetProcAddress(g_sys, "D3D11CreateDeviceAndSwapChain");
    if (!target) { Log("ERROR: system swap-chain export not found"); return; }
    MH_STATUS st = MH_Initialize();
    if (st == MH_OK) st = MH_CreateHook((LPVOID)target,
        (LPVOID)Hook_FirstSystemGameSwapChain, (LPVOID *)&g_systemSwapChainOriginal);
    if (st == MH_OK) st = MH_EnableHook((LPVOID)target);
    if (st != MH_OK) { Log("ERROR: system swap-chain hook failed: %d", st); return; }
    Log("DIAGNOSTIC: system swap-chain hook enabled; waiting for grcWindow");
}

static DWORD WINAPI InitWorker(void *unused)
{
    (void)unused;
    Init();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        // Do not wait here. Windows starts the worker after process attach.
        HANDLE worker = CreateThread(NULL, 0, InitWorker, NULL, 0, NULL);
        if (!worker) return FALSE;
        CloseHandle(worker);
    }
    return TRUE;
}
