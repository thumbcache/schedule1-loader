#include "ui.hpp"
#include "game.hpp"
#include "glass.hpp"
#include "look.hpp"
#include "trips.hpp"
#include "servers.hpp"
#include "hook.hpp"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_internal.h"
#include "menus.hpp"
#include "module.hpp"
#include "style.hpp"
#include "fonts/roboto.inc"
#include "fonts/opensans.inc"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <d3d11_1.h>
#include <windowsx.h>

namespace ui {
struct Event { UINT msg; WPARAM w; LPARAM l; };
static std::mutex lock;
static std::vector<Event> events;
static std::atomic<bool> typing{false};
static std::atomic<std::atomic<int>*> capture{nullptr};
static ID3D11Device* device;
static ID3D11DeviceContext* context;
static ImFont *body, *title;
static LARGE_INTEGER frequency, previous;
static float videoShown, serversShown;
static void* lastBuffer;
static bool enhanced;
static std::atomic<int> entry[4];
static bool covering() { return game::videoOpen() || servers::open() || modules::covers(); }
static bool entryUsable() { return !covering() && (game::status().paused ? !menus::ready() : servers::atMenu() && !servers::hasButton()); }
static bool overEntry() {
    POINT p;
    if (!entryUsable() || !hook::focused() || !GetCursorPos(&p) || !ScreenToClient(GetForegroundWindow(), &p)) return false;
    return p.x >= entry[0] && p.y >= entry[1] && p.x < entry[2] && p.y < entry[3];
}
static bool hosted() { return menus::showing() && !covering(); }
static bool overHosted() {
    POINT p;
    return hook::focused() && GetCursorPos(&p) && ScreenToClient(GetForegroundWindow(), &p) && menus::over(p.x, p.y);
}
static ID3D11DeviceContext1* context1;
static ID3DDeviceContextState* ownState;

void load() { game::load(); }

static bool hostedInput(UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_INPUT) {
        RAWINPUT raw;
        UINT size = sizeof raw;
        if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1) return false;
        if (raw.header.dwType == RIM_TYPEKEYBOARD) return (typing || (menus::popup() && raw.data.keyboard.VKey == VK_ESCAPE)) && !(raw.data.keyboard.Flags & RI_KEY_BREAK);
        USHORT taken = RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN | RI_MOUSE_WHEEL;
        return raw.header.dwType == RIM_TYPEMOUSE && (raw.data.mouse.usButtonFlags & taken) && overHosted();
    }
    bool press = msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK || msg == WM_RBUTTONDOWN || msg == WM_RBUTTONDBLCLK;
    bool loose = msg == WM_MOUSEMOVE || msg == WM_LBUTTONUP || msg == WM_RBUTTONUP || msg == WM_KEYUP;
    bool keys = (msg == WM_KEYDOWN || msg == WM_CHAR) && (typing || (menus::popup() && w == VK_ESCAPE));
    bool wheel = msg == WM_MOUSEWHEEL && overHosted();
    if (!press && !loose && !keys && !wheel) return false;
    {
        std::lock_guard g(lock);
        events.push_back({msg, w, l});
    }
    return keys || wheel || (press && menus::over(GET_X_LPARAM(l), GET_Y_LPARAM(l)));
}

void pollToggle() {}

bool message(HWND, UINT msg, WPARAM w, LPARAM l) {
    static bool escape;
    if (escape) {
        if (msg == WM_KEYUP && w == VK_ESCAPE) escape = false;
        if (msg == WM_KEYDOWN && w == VK_ESCAPE) return true;
        if (msg == WM_INPUT) {
            RAWINPUT raw;
            UINT size = sizeof raw;
            if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 && raw.header.dwType == RIM_TYPEKEYBOARD && raw.data.keyboard.VKey == VK_ESCAPE) {
                if (!(raw.data.keyboard.Flags & RI_KEY_BREAK)) return true;
                escape = false;
            }
        }
    }
    if (hosted() && hostedInput(msg, w, l)) return true;
    if (!covering()) {
        bool press = msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK;
        if (msg == WM_INPUT) {
            RAWINPUT raw;
            UINT size = sizeof raw;
            return GetRawInputData((HRAWINPUT)l, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 && raw.header.dwType == RIM_TYPEMOUSE &&
                   (raw.data.mouse.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN) && overEntry();
        }
        if (msg == WM_KEYDOWN && !(l & (1 << 30)) && game::status().inWorld && !game::status().paused && modules::key((int)w)) return true;
        if (!press || !entryUsable()) return false;
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        if (x < entry[0] || y < entry[1] || x >= entry[2] || y >= entry[3]) return false;
        if (game::status().paused) game::setVideoOpen(true);
        else servers::setOpen(true);
        return true;
    }
    if ((game::videoOpen() || servers::open()) && msg == WM_KEYDOWN && w == VK_ESCAPE) {
        escape = true;
        if (servers::open()) stepBack = true;
        game::setVideoOpen(false);
        cfg.save();
        return true;
    }

    if (modules::covers() && msg == WM_KEYDOWN && w == VK_ESCAPE) {
        escape = true;
        modules::closeTop();
        return true;
    }

    if (auto* slot = capture.load()) {
        int key = 0;
        if (msg == WM_KEYDOWN && w != VK_SHIFT) key = (int)w;
        if (msg == WM_XBUTTONDOWN) key = GET_XBUTTON_WPARAM(w) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
        if (msg == WM_MBUTTONDOWN) key = VK_MBUTTON;
        if (msg == WM_RBUTTONDOWN) key = VK_RBUTTON;
        if (key) {
            *slot = key == VK_ESCAPE ? 0 : key;
            capture = nullptr;
            return true;
        }
    }
    switch (msg) {
        case WM_MOUSEMOVE: case WM_MOUSEWHEEL:
        case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_XBUTTONDOWN: case WM_XBUTTONUP:
        case WM_KEYDOWN: case WM_CHAR: {
            std::lock_guard g(lock);
            events.push_back({msg, w, l});
            return true;
        }
        case WM_KEYUP: {
            std::lock_guard g(lock);
            events.push_back({msg, w, l});
            return false;
        }
        case WM_INPUT: {
            RAWINPUT raw;
            UINT size = sizeof raw;
            if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1) return true;
            if (raw.header.dwType == RIM_TYPEKEYBOARD) return !(raw.data.keyboard.Flags & RI_KEY_BREAK);
            if (raw.header.dwType == RIM_TYPEMOUSE) {
                USHORT f = raw.data.mouse.usButtonFlags;
                USHORT up = RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP | RI_MOUSE_MIDDLE_BUTTON_UP | RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP;
                return !(f & up);
            }
            return false;
        }
    }
    return false;
}

static ImGuiKey mapKey(WPARAM vk) {
    if (vk >= 'A' && vk <= 'Z') return (ImGuiKey)(ImGuiKey_A + (vk - 'A'));
    switch (vk) {
        case VK_BACK: return ImGuiKey_Backspace;
        case VK_DELETE: return ImGuiKey_Delete;
        case VK_LEFT: return ImGuiKey_LeftArrow;
        case VK_RIGHT: return ImGuiKey_RightArrow;
        case VK_UP: return ImGuiKey_UpArrow;
        case VK_DOWN: return ImGuiKey_DownArrow;
        case VK_HOME: return ImGuiKey_Home;
        case VK_END: return ImGuiKey_End;
        case VK_RETURN: return ImGuiKey_Enter;
        case VK_TAB: return ImGuiKey_Tab;
        case VK_ESCAPE: return ImGuiKey_Escape;
    }
    return ImGuiKey_None;
}

static void feed(ImGuiIO& io, HWND window) {
    std::vector<Event> pending;
    {
        std::lock_guard g(lock);
        pending.swap(events);
    }
    RECT r{};
    GetClientRect(window, &r);
    float sx = r.right > 0 ? io.DisplaySize.x / r.right : 1, sy = r.bottom > 0 ? io.DisplaySize.y / r.bottom : 1;
    for (auto& e : pending) {
        switch (e.msg) {
            case WM_MOUSEMOVE: io.AddMousePosEvent(GET_X_LPARAM(e.l) * sx, GET_Y_LPARAM(e.l) * sy); break;
            case WM_MOUSEWHEEL: io.AddMouseWheelEvent(0, (float)GET_WHEEL_DELTA_WPARAM(e.w) / WHEEL_DELTA); break;
            case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
                io.AddMousePosEvent(GET_X_LPARAM(e.l) * sx, GET_Y_LPARAM(e.l) * sy);
                io.AddMouseButtonEvent(0, true);
                break;
            case WM_LBUTTONUP: io.AddMouseButtonEvent(0, false); break;
            case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: io.AddMouseButtonEvent(1, true); break;
            case WM_RBUTTONUP: io.AddMouseButtonEvent(1, false); break;
            case WM_CHAR: if (e.w >= 32) io.AddInputCharacterUTF16((ImWchar16)e.w); break;
            case WM_KEYDOWN: case WM_KEYUP: {
                bool down = e.msg == WM_KEYDOWN;
                if (e.w == VK_CONTROL) io.AddKeyEvent(ImGuiMod_Ctrl, down);
                if (e.w == VK_SHIFT) io.AddKeyEvent(ImGuiMod_Shift, down);
                if (ImGuiKey k = mapKey(e.w); k != ImGuiKey_None) io.AddKeyEvent(k, down);
                break;
            }
        }
    }
    if (!covering() && !menus::showing()) {
        io.AddMouseButtonEvent(0, false);
        io.ClearInputKeys();
    }
}


static void style() {
    ImGuiStyle s;
    s.WindowBorderSize = s.ChildBorderSize = s.FrameBorderSize = s.PopupBorderSize = 0;
    s.WindowPadding = {12, 12};
    s.FramePadding = {9, 5};
    s.ItemSpacing = {7, 5};
    s.FrameRounding = 7;
    s.GrabRounding = 7;
    s.PopupRounding = 10;
    s.ScrollbarSize = 5;
    s.ScrollbarRounding = 3;
    s.GrabMinSize = 6;
    s.WindowMinSize = {20, 20};
    s.DisabledAlpha = 0.45f;
    s.ScaleAllSizes(S);
    s.FontScaleMain = S;
    auto c = [&](int i, float a) { s.Colors[i] = {1, 1, 1, a}; };
    c(ImGuiCol_WindowBg, 0), c(ImGuiCol_ChildBg, 0), c(ImGuiCol_Border, 0), c(ImGuiCol_ScrollbarBg, 0);
    c(ImGuiCol_Text, 0.96f), c(ImGuiCol_TextDisabled, 0.56f);
    c(ImGuiCol_FrameBg, 0.09f), c(ImGuiCol_FrameBgHovered, 0.13f), c(ImGuiCol_FrameBgActive, 0.16f);
    c(ImGuiCol_Button, 0.10f), c(ImGuiCol_ButtonHovered, 0.18f), c(ImGuiCol_ButtonActive, 0.26f);
    c(ImGuiCol_Header, 0.12f), c(ImGuiCol_HeaderHovered, 0.12f), c(ImGuiCol_HeaderActive, 0.2f);
    c(ImGuiCol_SliderGrab, 0.9f), c(ImGuiCol_SliderGrabActive, 1), c(ImGuiCol_CheckMark, 1);
    c(ImGuiCol_ScrollbarGrab, 0.2f), c(ImGuiCol_ScrollbarGrabHovered, 0.3f), c(ImGuiCol_ScrollbarGrabActive, 0.4f);
    c(ImGuiCol_Separator, 0.12f), c(ImGuiCol_TextSelectedBg, 0.25f), c(ImGuiCol_InputTextCursor, 1);
    s.Colors[ImGuiCol_PopupBg] = {0.10f, 0.11f, 0.14f, 0.96f};
    ImGui::GetStyle() = s;
}






static void entryButton(const char* label) {
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    G = servers::uiScale(screen.y);
    ImVec2 size{170 * G, 38 * G}, at{std::floor(screen.x - size.x - 30 * G), std::floor(110 * G)};
    RECT r{};
    GetClientRect(hook::handle(), &r);
    float kx = r.right > 0 ? r.right / screen.x : 1, ky = r.bottom > 0 ? r.bottom / screen.y : 1;
    entry[0] = int(at.x * kx), entry[1] = int(at.y * ky), entry[2] = int((at.x + size.x) * kx), entry[3] = int((at.y + size.y) * ky);
    static float hover;
    hover += ((overEntry() ? 1.f : 0.f) - hover) * std::min(1.f, ImGui::GetIO().DeltaTime * 16);
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    ImU32 edge = IM_COL32(255, 255, 255, 0), full = IM_COL32(255, 255, 255, int(50 * hover));
    d->AddRectFilledMultiColor(at, {at.x + size.x, at.y + size.y}, full, edge, edge, full);
    d->AddText(semi, em(18), {at.x + (12 + 15 * hover) * G, at.y + (size.y - em(18)) / 2}, IM_COL32_WHITE, label);
}

static bool setup(IDXGISwapChain* sc) {
    ID3D11Device* d = nullptr;
    if (FAILED(sc->GetDevice(IID_PPV_ARGS(&d)))) return false;
    if (d == device) {
        d->Release();
        return true;
    }
    if (device) {
        ImGui_ImplDX11_Shutdown();
        glass::reset();
        if (ownState) ownState->Release();
        if (context1) context1->Release();
        ownState = nullptr;
        context1 = nullptr;
        context->Release();
        device->Release();
    } else {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.ConfigErrorRecoveryEnableAssert = false;
        io.ConfigErrorRecoveryEnableTooltip = false;
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        ImFontConfig font;
        body = io.Fonts->AddFontFromMemoryCompressedTTF(roboto_compressed_data, roboto_compressed_size, 15, &font);
        title = body;
        semi = io.Fonts->AddFontFromMemoryCompressedTTF(opensans_semibold_compressed_data, opensans_semibold_compressed_size, 18, &font);
        semiItalic = io.Fonts->AddFontFromMemoryCompressedTTF(opensans_semibolditalic_compressed_data, opensans_semibolditalic_compressed_size, 18, &font);
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&previous);
    }
    device = d;
    device->GetImmediateContext(&context);
    ID3D11Device1* device1 = nullptr;
    if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&device1)))) {
        D3D_FEATURE_LEVEL level = device->GetFeatureLevel();
        if (SUCCEEDED(device1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device1), nullptr, &ownState))) context->QueryInterface(IID_PPV_ARGS(&context1));
        device1->Release();
    }
    logf("renderer ready");
    return ImGui_ImplDX11_Init(device, context);
}

static glass::Look looks(bool deep) {
    Status s = game::status();
    return look::build(cfg, s.inWorld ? s.time / 100 + s.time % 100 / 60.f : 12, deep);
}

static ID3D11RenderTargetView* targetOf(ID3D11Texture2D* buffer, const D3D11_TEXTURE2D_DESC& td) {
    ID3D11RenderTargetView* view = nullptr;
    D3D11_RENDER_TARGET_VIEW_DESC vd{};
    vd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    vd.Format = td.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ? DXGI_FORMAT_R8G8B8A8_UNORM : td.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? DXGI_FORMAT_B8G8R8A8_UNORM : td.Format;
    if (FAILED(device->CreateRenderTargetView(buffer, &vd, &view))) device->CreateRenderTargetView(buffer, nullptr, &view);
    return view;
}

enum Path { PathNone, PathScreen, PathBind, PathPresent };
static const char* const pathNames[] = {"", "screen bound after the cameras", "screen bound later, before the interface", "only at the end of the frame, without depth shaders"};
static int path;
static bool armed, asked;
static glass::View sceneView;

static void note(Path next) {
    static int told;
    if (path == next) return;
    path = next;
    if (told++ < 12) logf("scene pass: %s, depth %s", pathNames[next], sceneView.deep ? "ok" : "missing");
}

static ID3D11Texture2D* textureOf(ID3D11RenderTargetView* view) {
    ID3D11Resource* resource = nullptr;
    ID3D11Texture2D* texture = nullptr;
    if (view) view->GetResource(&resource);
    if (resource) {
        resource->QueryInterface(IID_PPV_ARGS(&texture));
        resource->Release();
    }
    return texture;
}

static void drawScene(ID3D11Texture2D* buffer, Path way) {
    D3D11_TEXTURE2D_DESC td;
    buffer->GetDesc(&td);
    ID3D11RenderTargetView* view = targetOf(buffer, td);
    if (!view) return;
    ID3DDeviceContextState* gameState = nullptr;
    ID3D11RenderTargetView* none = nullptr;
    armed = false;
    context1->SwapDeviceContextState(ownState, &gameState);
    bool done = look::any(cfg, true) && glass::enhance(device, context, buffer, view, looks(true), sceneView);
    done |= trips::draw(device, context, buffer, view, sceneView);
    context->OMSetRenderTargets(1, &none, nullptr);
    context1->SwapDeviceContextState(gameState, nullptr);
    if (gameState) gameState->Release();
    view->Release();
    if (done) enhanced = true, note(way);
}

using BindFn = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*, ID3D11DepthStencilView*);
static BindFn originalBind;
static void STDMETHODCALLTYPE onBind(ID3D11DeviceContext* c, UINT count, ID3D11RenderTargetView* const* views, ID3D11DepthStencilView* depth) {
    if (armed && c == context && count && views && views[0]) {
        ID3D11Texture2D* texture = textureOf(views[0]);
        if (texture && texture == lastBuffer) drawScene(texture, PathBind);
        if (texture) texture->Release();
    }
    originalBind(c, count, views, depth);
}

static void watchBinds() {
    static bool tried;
    if (tried) return;
    tried = true;
    void** slot = *(void***)context + 33;
    DWORD old;
    if (VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) {
        originalBind = (BindFn)*slot;
        *slot = (void*)onBind;
        VirtualProtect(slot, sizeof(void*), old, &old);
    }
    logf("target watch: %s", originalBind ? "ok" : "failed");
}

static void describe(ID3D11Texture2D* texture) {
    static int told;
    if (told++ >= 3) return;
    D3D11_TEXTURE2D_DESC td{};
    if (texture) texture->GetDesc(&td);
    logf("bound target: %ux%u format %d samples %u, %s", td.Width, td.Height, (int)td.Format, td.SampleDesc.Count, !texture ? "none" : texture == lastBuffer ? "screen" : "not the screen");
}

void WINAPI sceneReady(int id) {
    int kind = id >> 8, slot = id & 0xFF;
    if (!lastBuffer || !context1) return;
    if (kind) return glass::keepDepth(device, context, slot, kind == 2);
    sceneView = glass::shared(slot);
    if (enhanced || !(look::any(cfg, true) || trips::showing())) return;
    asked = true;
    ID3D11RenderTargetView* bound = nullptr;
    context->OMGetRenderTargets(1, &bound, nullptr);
    ID3D11Texture2D* buffer = textureOf(bound);
    if (bound) bound->Release();
    describe(buffer);
    if (buffer && buffer == lastBuffer) {
        drawScene(buffer, PathScreen);
    } else {
        watchBinds();
        armed = originalBind != nullptr;
    }
    if (buffer) buffer->Release();
}

void render(IDXGISwapChain* sc, HWND target) {
    DXGI_SWAP_CHAIN_DESC desc;
    if (FAILED(sc->GetDesc(&desc)) || desc.OutputWindow != target || !setup(sc)) return;
    ID3D11Texture2D* buffer = nullptr;
    if (FAILED(sc->GetBuffer(0, IID_PPV_ARGS(&buffer)))) return;
    D3D11_TEXTURE2D_DESC td;
    buffer->GetDesc(&td);
    ID3D11RenderTargetView* view = targetOf(buffer, td);
    lastBuffer = buffer;
    if (!view) {
        buffer->Release();
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = {(float)td.Width, (float)td.Height};
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    io.DeltaTime = std::clamp(float(now.QuadPart - previous.QuadPart) / frequency.QuadPart, 0.0001f, 0.1f);
    previous = now;
    feed(io, target);
    float wantScale = std::clamp(std::min(io.DisplaySize.y / 1080.f, io.DisplaySize.x / 1180.f), 0.62f, 2.5f);
    if (wantScale != S || !ImGui::GetStyle().FramePadding.x || ImGui::GetStyle().FrameRounding == 0) {
        S = wantScale;
        style();
    }
    bool settings = game::videoOpen();
    videoShown += ((settings ? 1.f : 0.f) - videoShown) * std::min(1.f, io.DeltaTime * 13);
    if (!settings && videoShown < 0.01f) videoShown = 0;
    bool listing = servers::open();
    serversShown += ((listing ? 1.f : 0.f) - serversShown) * std::min(1.f, io.DeltaTime * 13);
    if (!listing && serversShown < 0.01f) serversShown = 0;
    if (context1) glass::fit(device, buffer);
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();
    Status s = game::status();
    bool entryShown = entryUsable();
    if (entryShown) entryButton(s.paused ? "Video settings" : "Servers");
    if (videoShown > 0) videoScreen(videoShown);
    if (serversShown > 0) serversScreen(serversShown);
    for (auto* m : modules::all())
        if (m->draw) m->draw();
    typing = (covering() || menus::showing()) && io.WantTextInput;
    ImGui::Render();

    ID3DDeviceContextState* gameState = nullptr;
    ID3D11RenderTargetView* oldView = nullptr;
    ID3D11DepthStencilView* oldDepth = nullptr;
    if (context1) context1->SwapDeviceContextState(ownState, &gameState);
    else context->OMGetRenderTargets(1, &oldView, &oldDepth);
    armed = false;
    if (context1 && !enhanced && look::any(cfg, glass::late)) {
        glass::enhance(device, context, buffer, view, looks(glass::late), glass::late ? glass::demoView() : sceneView);
        if (asked) note(PathPresent);
    }
    if (context1 && glass::late) trips::draw(device, context, buffer, view, glass::demoView());
    enhanced = asked = false;
    buffer->Release();
    context->OMSetRenderTargets(1, &view, nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    if (context1) {
        ID3D11RenderTargetView* none = nullptr;
        context->OMSetRenderTargets(1, &none, nullptr);
        context1->SwapDeviceContextState(gameState, nullptr);
        if (gameState) gameState->Release();
    } else {
        context->OMSetRenderTargets(1, &oldView, oldDepth);
    }
    if (oldView) oldView->Release();
    if (oldDepth) oldDepth->Release();
    view->Release();
}
}
