// ENBFix.asi - forces GTA V (Legacy) to use ENBSeries d3d11.dll from the game folder
// when the game loads C:\Windows\System32\d3d11.dll by its full path.
// Loaded by the ASI loader (dinput8.dll). Writes ENBFix.log next to GTA5.exe.
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include <stdarg.h>
#include "MinHook.h"

typedef HMODULE (WINAPI *LoadLibraryExW_t)(LPCWSTR, HANDLE, DWORD);
static LoadLibraryExW_t g_origLoadLibraryExW = NULL;

static HMODULE g_self = NULL;
static HMODULE g_enb = NULL;
static ULONG_PTR g_enbBase = 0, g_enbEnd = 0;
static WCHAR g_sysD3D11[MAX_PATH];
static WCHAR g_enbPath[MAX_PATH];
static WCHAR g_logPath[MAX_PATH];
static CRITICAL_SECTION g_logCs;
static DWORD g_tlsBusy = TLS_OUT_OF_INDEXES;
static int g_redirects = 0;

static void Log(const char *fmt, ...)
{
    char buf[1024];
    SYSTEMTIME st; GetLocalTime(&st);
    int n = _snprintf(buf, sizeof(buf), "%02d:%02d:%02d.%03d [%5lu] ",
                      st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, GetCurrentThreadId());
    va_list ap; va_start(ap, fmt);
    n += _vsnprintf(buf + n, sizeof(buf) - n - 3, fmt, ap);
    va_end(ap);
    if (n < 0 || n > (int)sizeof(buf) - 3) n = (int)sizeof(buf) - 3;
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
        if (GetModuleFileNameA(m, p, MAX_PATH)) {
            const char *s = strrchr(p, '\\');
            _snprintf(out, cap, "%s", s ? s + 1 : p);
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
    if (_wcsicmp(name, g_sysD3D11) == 0) return TRUE;
    // also accept forms like "\\?\C:\Windows\System32\d3d11.dll" or with SysNative
    size_t ln = wcslen(name);
    if (ln >= 10 && _wcsicmp(name + ln - 10, L"\\d3d11.dll") == 0) {
        WCHAR full[MAX_PATH];
        DWORD r = GetFullPathNameW(name, MAX_PATH, full, NULL);
        if (r && r < MAX_PATH) {
            if (_wcsicmp(full, g_sysD3D11) == 0) return TRUE;
            if (wcsstr(full, L"\\System32\\") || wcsstr(full, L"\\system32\\") ||
                wcsstr(full, L"\\SYSTEM32\\") || wcsstr(full, L"\\Sysnative\\"))
                return TRUE;
        }
    }
    return FALSE;
}

static HMODULE LoadEnb(void)
{
    if (g_enb) return g_enb;
    TlsSetValue(g_tlsBusy, (LPVOID)1);
    HMODULE m = g_origLoadLibraryExW(g_enbPath, NULL, 0);
    TlsSetValue(g_tlsBusy, (LPVOID)0);
    if (m) {
        // extra reference so nobody can unload ENB with a single FreeLibrary
        HMODULE extra = NULL;
        GetModuleHandleExW(0, g_enbPath, &extra);
        SetEnbRange(m);
        g_enb = m;
        Log("ENB loaded: %ls at %p", g_enbPath, m);
    } else {
        Log("ERROR: failed to load ENB %ls, error %lu", g_enbPath, GetLastError());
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
    if (!CallerIsGame(__builtin_return_address(0), who, sizeof(who))) {
        CreateDeviceAndSwapChain_t f = (CreateDeviceAndSwapChain_t)GetProcAddress(SysD3D11(), "D3D11CreateDeviceAndSwapChain");
        HRESULT hr = f ? f(a, dt, sw, fl, lv, n, sdk, scd, sc, dev, outlv, ctx) : E_FAIL;
        Log("D3D11CreateDeviceAndSwapChain from %s -> system d3d11, hr=0x%08lx", who, (unsigned long)hr);
        return hr;
    }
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
    if (p1 && MH_CreateHook(p1, (LPVOID)Hook_CreateDevice, (LPVOID *)&g_enbCreateDevice) == MH_OK &&
        MH_EnableHook(p1) == MH_OK) ok++;
    if (p2 && MH_CreateHook(p2, (LPVOID)Hook_CreateDeviceAndSwapChain, (LPVOID *)&g_enbCreateDeviceAndSwapChain) == MH_OK &&
        MH_EnableHook(p2) == MH_OK) ok++;
    Log("ENB export hooks installed: %d of 2", ok);
}

static HMODULE WINAPI Hook_LoadLibraryExW(LPCWSTR name, HANDLE file, DWORD flags)
{
    if (TlsGetValue(g_tlsBusy) || !IsSystemD3D11(name))
        return g_origLoadLibraryExW(name, file, flags);

    char caller[MAX_PATH];
    ModuleNameFromAddr(__builtin_return_address(0), caller, sizeof(caller));

    if (CalledFromEnb()) {
        Log("pass-through (ENB itself): %ls", name);
        return g_origLoadLibraryExW(name, file, flags);
    }
    if (flags & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)) {
        Log("pass-through (datafile flags 0x%lx): %ls", flags, name);
        return g_origLoadLibraryExW(name, file, flags);
    }

    HMODULE enb = LoadEnb();
    if (!enb) return g_origLoadLibraryExW(name, file, flags);

    // keep refcount balanced for the caller's FreeLibrary
    HMODULE ref = NULL;
    GetModuleHandleExW(0, g_enbPath, &ref);
    g_redirects++;
    Log("REDIRECT #%d: %ls (flags 0x%lx, caller %s) -> ENB d3d11.dll", g_redirects, name, flags, caller);
    return enb;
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

static void Init(void)
{
    InitializeCriticalSection(&g_logCs);
    g_tlsBusy = TlsAlloc();

    WCHAR dir[MAX_PATH];
    GetModuleFileNameW(NULL, dir, MAX_PATH);
    WCHAR *s = wcsrchr(dir, L'\\'); if (s) *s = 0;
    _snwprintf(g_logPath, MAX_PATH, L"%ls\\ENBFix.log", dir);
    _snwprintf(g_enbPath, MAX_PATH, L"%ls\\d3d11.dll", dir);
    DeleteFileW(g_logPath);

    WCHAR sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    _snwprintf(g_sysD3D11, MAX_PATH, L"%ls\\d3d11.dll", sys);

    Log("ENBFix 1.3 started. Game dir: %ls", dir);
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

    if (MH_Initialize() != MH_OK) { Log("ERROR: MH_Initialize failed"); return; }
    MH_STATUS st = MH_CreateHookApi(L"kernelbase.dll", "LoadLibraryExW",
                                    (LPVOID)Hook_LoadLibraryExW, (LPVOID *)&g_origLoadLibraryExW);
    if (st != MH_OK) { Log("ERROR: MH_CreateHookApi failed: %d", st); return; }
    st = MH_EnableHook(MH_ALL_HOOKS);
    Log(st == MH_OK ? "Hook installed on kernelbase!LoadLibraryExW" : "ERROR: MH_EnableHook failed: %d", st);

    // Load ENB right now, early in game startup (like the old static import of d3d11.dll),
    // instead of later from inside the game's LoadLibrary call, where ENB's init can deadlock.
    Log("Loading ENB early...");
    LoadEnb();
    HookEnbExports();
    RegisterNotifyScript();
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        Init();
    }
    return TRUE;
}
