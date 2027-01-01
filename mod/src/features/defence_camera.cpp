#include "defence_gear.hpp"
#include "defence_view.hpp"
#include <algorithm>
#include <cmath>
#include <d3d11.h>
#include <mutex>

namespace defence {
static il::Held eye, target;
static std::mutex guard;
static ID3D11Texture2D* offered;
static std::string wantedCode, shownCode;
static int wantedDoor, shownDoor;
static bool broken;


void lookAt(const std::string& code, int door) {
    std::lock_guard g(guard);
    wantedCode = code, wantedDoor = door;
}

static void offer(ID3D11Texture2D* next) {
    std::lock_guard g(guard);
    if (offered == next) return;
    if (offered) offered->Release();
    if (next) next->AddRef();
    offered = next;
}

static bool makeTarget() {
    int w = viewWide, h = viewHigh, bits = 24, argb = 0;
    bool ok = false;
    Object* made = il::create(unity("RenderTexture"));
    il::call(made, ".ctor", {&w, &h, &bits, &argb}, "Int32,Int32,Int32,RenderTextureFormat", &ok);
    if (!ok) return false;
    target.set(made);
    return il::value(il::call(made, "Create"), false);
}

static bool makeEye() {
    Object* holder = il::create(unity("GameObject"));
    bool ok = false, no = false;
    il::call(holder, ".ctor", {il::str("leet security camera")}, "String", &ok);
    if (!ok) return false;
    eye.set(holder);
    Object* c = il::call(holder, "AddComponent", {il::typeOf(unity("Camera"))}, "Type");
    if (!il::alive(c)) return false;
    float front = 0.08f, back = 70, field = 82, order = -61;
    il::call(c, "set_enabled", {&no});
    il::call(c, "set_nearClipPlane", {&front});
    il::call(c, "set_farClipPlane", {&back});
    il::call(c, "set_fieldOfView", {&field});
    il::call(c, "set_depth", {&order});
    il::call(c, "set_allowHDR", {&no});
    il::call(c, "set_targetTexture", {target.object});
    return true;
}

static bool open() {
    if (il::alive(eye.object)) return true;
    if (broken) return false;
    broken = true;
    bool ok = makeTarget() && makeEye();
    logf("defence: camera view %s", ok ? "ok" : "failed");
    if (!ok) destroy(eye), destroy(target);
    broken = !ok;
    return ok;
}

static void aim(const std::string& code, int index, const Door& door) {
    Vec3 at = eyeOf(code, index, door) + door.out * 0.26f + Vec3{0, -0.05f, 0};
    float yaw = std::atan2(door.out.x, door.out.z) / 2, pitch = 28 * 0.00872665f;
    Quat turn{std::cos(yaw) * std::sin(pitch), std::sin(yaw) * std::cos(pitch), -std::sin(yaw) * std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    Object* t = transformOf(eye.object);
    il::call(t, "set_position", {&at});
    il::call(t, "set_rotation", {&turn});
}

static void expose(bool on) {
    Object* c = il::alive(eye.object) ? il::call(eye.object, "GetComponent", {il::typeOf(unity("Camera"))}, "Type") : nullptr;
    if (il::alive(c)) il::call(c, "set_enabled", {&on});
}

void cameraLeave() {
    offer(nullptr);
    destroy(eye), destroy(target);
    shownCode.clear(), broken = false;
}

void cameraTick(float dt) {
    static float wait;
    static bool lit;
    if (lit) expose(false), lit = false;
    std::string code;
    int door;
    {
        std::lock_guard g(guard);
        code = wantedCode, door = wantedDoor;
    }
    if (code.empty()) return il::alive(eye.object) ? cameraLeave() : void();
    if ((wait += dt) < 0.15f) return;
    wait = 0;
    auto& all = doorsOf(code);
    if (all.empty() || !open()) return;
    if (code != shownCode || door != shownDoor) aim(code, door % (int)all.size(), all[(size_t)door % all.size()]), shownCode = code, shownDoor = door;
    expose(true), lit = true;
    static auto pointer = (void* (*)(Object*))il::engine("UnityEngine.Texture::GetNativeTexturePtr");
    ID3D11Texture2D* texture = nullptr;
    if (auto* raw = pointer && il::alive(target.object) ? (IUnknown*)pointer(target.object) : nullptr) raw->QueryInterface(IID_PPV_ARGS(&texture));
    if (texture) offer(texture), texture->Release();
}

ImTextureID cameraPicture() {
    static ID3D11Texture2D* seen;
    static ID3D11ShaderResourceView *view, *old;
    ID3D11Texture2D* now;
    {
        std::lock_guard g(guard);
        now = offered;
        if (now) now->AddRef();
    }
    if (now == seen && now) return now->Release(), (ImTextureID)(uintptr_t)view;
    if (old) old->Release();
    old = view, view = nullptr;
    if (seen) seen->Release();
    seen = now;
    if (!now) return {};
    ID3D11Device* device = nullptr;
    now->GetDevice(&device);
    D3D11_TEXTURE2D_DESC d{};
    now->GetDesc(&d);
    D3D11_SHADER_RESOURCE_VIEW_DESC v{};
    v.Format = d.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS ? DXGI_FORMAT_R8G8B8A8_UNORM : d.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS ? DXGI_FORMAT_B8G8R8A8_UNORM : d.Format;
    v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    v.Texture2D.MipLevels = 1;
    bool ok = SUCCEEDED(device->CreateShaderResourceView(now, &v, &view));
    device->Release();
    static bool told;
    if (!told) told = true, logf("defence: camera picture format %d, %s", (int)d.Format, ok ? "ok" : "failed");
    return (ImTextureID)(uintptr_t)view;
}
}
