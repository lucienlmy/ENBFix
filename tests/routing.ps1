# Windows x64 smoke test. Build ENBFix.asi first and put MinGW-w64 gcc in PATH.
$ErrorActionPreference = 'Stop'
$dir = Join-Path ([IO.Path]::GetTempPath()) ('enb-routing-' + [guid]::NewGuid())
New-Item -ItemType Directory $dir | Out-Null
Copy-Item (Join-Path $PSScriptRoot '../ENBFix.asi') $dir
Push-Location $dir
try {
    @'
#include <windows.h>
#include <d3d11.h>
__declspec(dllexport) HRESULT WINAPI D3D11CreateDeviceAndSwapChain(IDXGIAdapter *a,D3D_DRIVER_TYPE type,HMODULE sw,UINT fl,const D3D_FEATURE_LEVEL *lv,UINT n,UINT sdk,const DXGI_SWAP_CHAIN_DESC *desc,IDXGISwapChain **sc,ID3D11Device **dev,D3D_FEATURE_LEVEL *out,ID3D11DeviceContext **ctx) {
    SetLastError(0);
    return S_FALSE;
}
__declspec(dllexport) HMODULE request(const WCHAR *name) {
    HMODULE h = LoadLibraryExW(name, NULL, 0);
    SetLastError(0);
    return h;
}
'@ | Set-Content mod.c -Encoding ascii
    @'
#include <windows.h>
#include <d3d11.h>
typedef HMODULE (*request_t)(const WCHAR *);
int main(int argc, char **argv) {
    WCHAR path[MAX_PATH];
    GetSystemDirectoryW(path, MAX_PATH);
    lstrcatW(path, L"\\d3d11.dll");
    if (!LoadLibraryW(L".\\ENBFix.asi")) return 1;
    HMODULE local = LoadLibraryExW(path, NULL, 0);
    if (!local || !GetProcAddress(local, "request")) return 2;
    PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN make=(PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN)GetProcAddress(local,"D3D11CreateDeviceAndSwapChain");
    DXGI_SWAP_CHAIN_DESC desc={0};
    WNDCLASSW cls={0};
    cls.lpfnWndProc=DefWindowProcW;
    cls.hInstance=GetModuleHandleW(NULL);
    cls.lpszClassName=L"RGSCD3D11_TEMPWINDOW";
    if (!make || !RegisterClassW(&cls)) return 8;
    desc.OutputWindow=CreateWindowW(cls.lpszClassName,L"",WS_POPUP,0,0,120,61,NULL,NULL,cls.hInstance,NULL);
    if (!desc.OutputWindow) return 9;
    // Invalid SDK version: the real runtime should fail. The fake ENB always returns S_FALSE.
    HRESULT hr=make(NULL,D3D_DRIVER_TYPE_NULL,NULL,0,NULL,0,0,&desc,NULL,NULL,NULL,NULL);
    DestroyWindow(desc.OutputWindow);
    if (!FAILED(hr)) return 10;
    desc.OutputWindow=NULL;
    if (make(NULL,D3D_DRIVER_TYPE_NULL,NULL,0,NULL,0,0,&desc,NULL,NULL,NULL,NULL)!=S_FALSE) return 11;
    HMODULE mod = LoadLibraryExW(L".\\EVEM.asi", NULL, 0);
    if (!mod) return 3;
    request_t request = (request_t)GetProcAddress(mod, "request");
    HMODULE actual = request(path);
    if (!actual || ((actual == local) != (argc > 1))) return 4;
    if (!LoadLibraryExW(L".\\EVER.asi", NULL, 0)) return 5;
    if (LoadLibraryExW(L".\\missing.asi", NULL, 0) || GetLastError() != ERROR_MOD_NOT_FOUND) return 6;
    return 0;
}
'@ | Set-Content game.c -Encoding ascii
    & gcc -shared mod.c -o EVEM.asi
    if ($LASTEXITCODE) { throw 'Fixture DLL build failed' }
    Copy-Item EVEM.asi d3d11.dll
    Copy-Item EVEM.asi EVER.asi
    & gcc game.c -o GTA5.exe
    if ($LASTEXITCODE) { throw 'Fixture EXE build failed' }
    & .\GTA5.exe
    if ($LASTEXITCODE) { throw "Default routing failed: $LASTEXITCODE" }
    foreach ($line in 'caller=EVEM.asi -> system','caller=GTA5.exe -> ENB','CONFLICT: EVEM.asi and EVER.asi','Win32=126','does not export D3D11CreateDevice','window=RGSCD3D11_TEMPWINDOW route=system','window= route=ENB') {
        if (!(Select-String -LiteralPath ENBFix.log -Pattern $line -SimpleMatch -Quiet)) { throw "Missing log: $line" }
    }
    @('[Routes]', 'EVEM.asi=enb') | Set-Content ENBFix.ini -Encoding ascii
    & .\GTA5.exe override
    if ($LASTEXITCODE -or !(Test-Path ENBFix.previous.log) -or !(Select-String -LiteralPath ENBFix.log -Pattern 'caller=EVEM.asi -> ENB reason=INI override' -SimpleMatch -Quiet)) {
        throw 'Override or previous log failed'
    }
    Write-Output "PASS: routing, override, error preservation, conflict reporting and log rotation. Logs: $dir"
} finally {
    Pop-Location
}
