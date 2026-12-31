#include "hook.hpp"
#include "game.hpp"
#include "ui.hpp"
#include <d3d11.h>
#include <dxgi1_2.h>

namespace hook {
static HWND window;
static WNDPROC originalProc;
static UINT armMessage;
static constexpr UINT_PTR timerId = 0x5C1;

using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
static PresentFn originalPresent;
static Present1Fn originalPresent1;
static thread_local int depth;

HWND handle() { return window; }
bool focused() { return GetForegroundWindow() == window; }

static HRESULT STDMETHODCALLTYPE onPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    if (!depth && !(flags & DXGI_PRESENT_TEST)) ui::render(sc, window);
    depth++;
    HRESULT r = originalPresent(sc, sync, flags);
    depth--;
    return r;
}

static HRESULT STDMETHODCALLTYPE onPresent1(IDXGISwapChain1* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p) {
    if (!depth && !(flags & DXGI_PRESENT_TEST)) ui::render(sc, window);
    depth++;
    HRESULT r = originalPresent1(sc, sync, flags, p);
    depth--;
    return r;
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == armMessage) {
        SetTimer(h, timerId, 15, nullptr);
        return 0;
    }
    if (msg == WM_TIMER && w == timerId) {
        ui::pollToggle();
        game::tick();
        return 0;
    }
    if (ui::message(h, msg, w, l)) return msg == WM_INPUT ? DefWindowProcW(h, msg, w, l) : 0;
    return CallWindowProcW(originalProc, h, msg, w, l);
}

static BOOL CALLBACK findWindow(HWND h, LPARAM out) {
    DWORD pid;
    wchar_t name[64];
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    if (!GetClassNameW(h, name, 64) || wcscmp(name, L"UnityWndClass")) return TRUE;
    *(HWND*)out = h;
    return FALSE;
}

static void* swapSlot(void** slot, void* replacement) {
    DWORD old;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return nullptr;
    void* original = *slot;
    *slot = replacement;
    VirtualProtect(slot, sizeof(void*), old, &old);
    return original;
}

static bool hookPresent() {
    auto create = (PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN)(void*)GetProcAddress(LoadLibraryW(L"d3d11.dll"), "D3D11CreateDeviceAndSwapChain");
    if (!create) return false;
    HWND dummy = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    DXGI_SWAP_CHAIN_DESC d{};
    d.BufferCount = 1;
    d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.OutputWindow = dummy;
    d.SampleDesc.Count = 1;
    d.Windowed = TRUE;
    IDXGISwapChain* sc = nullptr;
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    HRESULT hr = create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, &sc, &dev, nullptr, &ctx);
    if (FAILED(hr)) {
        logf("dummy swapchain failed: %08lx", (unsigned long)hr);
        DestroyWindow(dummy);
        return false;
    }
    void** vt = *(void***)sc;
    originalPresent = (PresentFn)vt[8];
    IDXGISwapChain1* sc1 = nullptr;
    if (SUCCEEDED(sc->QueryInterface(IID_PPV_ARGS(&sc1)))) {
        void** vt1 = *(void***)sc1;
        originalPresent1 = (Present1Fn)vt1[22];
        swapSlot(&vt1[22], (void*)onPresent1);
        sc1->Release();
    }
    bool ok = swapSlot(&vt[8], (void*)onPresent) != nullptr;
    sc->Release();
    ctx->Release();
    dev->Release();
    DestroyWindow(dummy);
    return ok;
}

DWORD WINAPI start(void*) {
    for (int i = 0; i < 1200 && !window; i++) {
        EnumWindows(findWindow, (LPARAM)&window);
        Sleep(100);
    }
    if (!window) return 0;
    logf("window found");
    Sleep(2000);
    ui::load();
    if (!hookPresent()) {
        logf("could not hook the renderer");
        return 0;
    }
    armMessage = RegisterWindowMessageW(L"LeetMenuArm");
    originalProc = (WNDPROC)SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR)proc);
    PostMessageW(window, armMessage, 0, 0);
    logf("ready");
    return 0;
}
}
