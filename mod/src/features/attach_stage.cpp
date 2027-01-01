#include "attach_stage.hpp"
#include "attach_items.hpp"
#include "game.hpp"
#include "gunplay_math.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <d3d11.h>
#include <mutex>

namespace attach::stage {
using feel::Q;
using feel::V;
static constexpr float field = 22, depth = -900;

struct Set {
    il::Held root, pivot, gun, camera, target, shelf;
    std::string shown;
    float size = 0.3f, distance = 1;
    int layer = 31;
    bool failed = false;
};
static Set set;

static std::mutex lock;
static ID3D11Texture2D* offered;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static void place(Object* t, const char* setter, V v) { il::call(t, setter, {&v}); }
static void face(Object* t, const char* setter, Q q) { il::call(t, setter, {&q}); }
static V where(Object* t) { return il::value(il::call(t, "get_position"), V{}); }
static Q facing(Object* t) { return il::value(il::call(t, "get_rotation"), Q{}); }

static void destroy(il::Held& held) {
    if (il::alive(held.object)) il::callStatic(unity("Object"), "Destroy", {held.object}, "Object");
    held.set(nullptr);
}

static void offer(ID3D11Texture2D* next) {
    std::lock_guard g(lock);
    if (offered == next) return;
    if (offered) offered->Release();
    if (next) next->AddRef();
    offered = next;
}

static Object* thing(const char* name, Object* parent) {
    Object* made = il::create(unity("GameObject"));
    bool ok = false, world = false;
    il::call(made, ".ctor", {il::str(name)}, "String", &ok);
    if (!ok) return nullptr;
    if (parent) il::call(transformOf(made), "SetParent", {parent, &world}, "Transform,Boolean");
    return made;
}

static void light(V at, float power, float r, float g, float b) {
    Object* o = thing("leet bench light", transformOf(set.root.object));
    Object* l = o ? il::call(o, "AddComponent", {il::typeOf(unity("Light"))}, "Type") : nullptr;
    if (!il::alive(l)) return;
    static auto kind = (void (*)(Object*, int))il::engine("UnityEngine.Light::set_type");
    int shadows = 0;
    float reach = 6, color[4] = {r, g, b, 1};
    place(transformOf(o), "set_localPosition", at);
    if (kind) kind(l, 2);
    il::call(l, "set_range", {&reach});
    il::call(l, "set_intensity", {&power});
    il::call(l, "set_color", {color});
    il::call(l, "set_shadows", {&shadows});
}

static int freeLayer() {
    for (int i = 31; i > 7; i--)
        if (il::text(il::callStatic(unity("LayerMask"), "LayerToName", {&i})).empty()) return i;
    return 31;
}

static bool target() {
    int w = wide, h = high, bits = 24, argb = 0, taps = 4;
    bool ok = false;
    Object* made = il::create(unity("RenderTexture"));
    il::call(made, ".ctor", {&w, &h, &bits, &argb}, "Int32,Int32,Int32,RenderTextureFormat", &ok);
    if (!ok) return false;
    set.target.set(made);
    il::call(made, "set_antiAliasing", {&taps});
    return il::value(il::call(made, "Create"), false);
}

static bool camera() {
    Object* o = thing("leet bench camera", transformOf(set.root.object));
    Object* c = o ? il::call(o, "AddComponent", {il::typeOf(unity("Camera"))}, "Type") : nullptr;
    if (!il::alive(c)) return false;
    int solid = 2, mask = 1 << set.layer;
    float dark[4] = {0.012f, 0.012f, 0.013f, 1}, front = 0.05f, back = 12, view = field, order = -60;
    bool no = false;
    il::call(c, "set_clearFlags", {&solid});
    il::call(c, "set_backgroundColor", {dark});
    il::call(c, "set_cullingMask", {&mask});
    il::call(c, "set_nearClipPlane", {&front});
    il::call(c, "set_farClipPlane", {&back});
    il::call(c, "set_fieldOfView", {&view});
    il::call(c, "set_depth", {&order});
    il::call(c, "set_allowHDR", {&no});
    il::call(c, "set_useOcclusionCulling", {&no});
    il::call(c, "set_targetTexture", {set.target.object});
    set.camera.set(o);
    return true;
}

static bool open() {
    if (il::alive(set.root.object)) return true;
    if (set.failed) return false;
    set.failed = true;
    set.root.set(thing("leet bench", nullptr));
    set.shelf.set(thing("leet bench shelf", nullptr));
    if (!set.root.object || !set.shelf.object) return false;
    bool no = false;
    il::call(set.shelf.object, "SetActive", {&no});
    set.layer = freeLayer();
    place(transformOf(set.root.object), "set_position", {0, depth, 0});
    set.pivot.set(thing("leet bench pivot", transformOf(set.root.object)));
    if (!set.pivot.object || !target() || !camera()) return logf("attach: bench view failed"), false;
    light({-1.1f, 1.3f, -1.3f}, 5.5f, 1, 0.96f, 0.9f);
    light({1.5f, 0.5f, -1.0f}, 2.6f, 0.85f, 0.92f, 1);
    light({0.2f, 0.9f, 1.4f}, 4.5f, 1, 1, 1);
    logf("attach: bench view ok, layer %d", set.layer);
    set.failed = false;
    return true;
}

static std::vector<Object*> partsOf(Object* object, Class* type) {
    bool yes = true, no = false;
    return type ? il::array(il::call(object, "GetComponentsInternal", {il::typeOf(type), &yes, &yes, &yes, &no, nullptr})) : std::vector<Object*>{};
}

static void strip(Object* copy) {
    bool no = false;
    Object* stored = il::call(copy, "GetComponent", {il::typeOf(il::cls("ScheduleOne.Storage", "StoredItem"))}, "Type");
    if (il::alive(stored)) il::callStatic(unity("Object"), "Destroy", {stored}, "Object");
    for (Object* tile : partsOf(copy, il::cls("ScheduleOne.Tiles", "FootprintTile"))) il::call(il::call(tile, "get_gameObject"), "SetActive", {&no});
    for (Object* c : partsOf(copy, unity("Collider"))) il::call(c, "set_enabled", {&no});
    for (Object* t : partsOf(copy, unity("Transform"))) il::call(il::call(t, "get_gameObject"), "set_layer", {&set.layer});
}

static void upright(Object* copy) {
    Object* t = transformOf(copy);
    for (const char* name : {"1911", "Revolver", "shotty"}) {
        Object* node = weapons::nodeOf(t, name);
        const Joint* j = il::alive(node) ? jointOf(name) : nullptr;
        if (!j) continue;
        Q gun = feel::unit(facing(node) * feel::inverse(Q{j->turn[0], j->turn[1], j->turn[2], j->turn[3]}));
        return face(t, "set_rotation", feel::unit(feel::inverse(gun) * facing(t)));
    }
}

static bool bounds(Object* copy, V& low, V& high) {
    struct Box { V center, extents; };
    bool any = false;
    for (Object* r : partsOf(copy, unity("MeshRenderer"))) {
        Object* o = il::call(r, "get_gameObject");
        if (!il::value(il::call(r, "get_enabled"), false) || !il::value(il::call(o, "get_activeInHierarchy"), false)) continue;
        Box b = il::value(il::call(r, "get_bounds"), Box{});
        if (b.extents.x + b.extents.y + b.extents.z < 1e-5f) continue;
        V a = b.center - b.extents, z = b.center + b.extents;
        low = any ? V{std::min(low.x, a.x), std::min(low.y, a.y), std::min(low.z, a.z)} : a;
        high = any ? V{std::max(high.x, z.x), std::max(high.y, z.y), std::max(high.z, z.z)} : z;
        any = true;
    }
    return any;
}

static bool shownOn(Object* renderer, Object* root) {
    if (!il::value(il::call(renderer, "get_enabled"), false)) return false;
    for (Object* t = transformOf(renderer); il::alive(t) && il::nativePtr(t) != il::nativePtr(root); t = il::call(t, "get_parent"))
        if (!il::value(il::call(il::call(t, "get_gameObject"), "get_activeSelf"), false)) return false;
    std::string name = il::text(il::call(renderer, "get_name"));
    return name.find("LOD1") == std::string::npos && name.find("LOD2") == std::string::npos && name.find("LOD3") == std::string::npos;
}

static bool putCar(const std::string& code) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager"));
    Object* prefab = manager ? il::call(manager, "GetVehiclePrefab", {il::str(code)}) : nullptr;
    Object *root = transformOf(prefab), *pivot = transformOf(set.pivot.object);
    if (!root || !pivot) return false;
    set.gun.set(thing("leet bench car", set.pivot.object));
    face(pivot, "set_localRotation", {});
    V base = where(root), low, high;
    Q turned = feel::inverse(facing(root));
    int count = 0;
    for (Object* r : partsOf(il::call(prefab, "get_gameObject"), unity("MeshRenderer"))) {
        Object* filter = shownOn(r, root) ? il::call(r, "GetComponent", {il::typeOf(unity("MeshFilter"))}, "Type") : nullptr;
        Object* mesh = il::alive(filter) ? il::call(filter, "get_sharedMesh") : nullptr;
        Object* made = il::alive(mesh) ? models::attach(transformOf(set.gun.object), "part", mesh, il::array(il::call(r, "get_sharedMaterials")), set.layer) : nullptr;
        if (!made) continue;
        Object *from = transformOf(r), *to = transformOf(made);
        place(to, "set_localPosition", feel::turn(turned, where(from) - base));
        face(to, "set_localRotation", feel::unit(turned * facing(from)));
        place(to, "set_localScale", il::value(il::call(from, "get_lossyScale"), V{1, 1, 1}));
        count++;
    }
    if (!count || !bounds(set.gun.object, low, high)) return false;
    V size = high - low, middle = (low + high) * 0.5f - where(pivot);
    float scale = 1 / std::max({size.x, size.y, size.z, 0.1f});
    place(transformOf(set.gun.object), "set_localScale", {scale, scale, scale});
    place(transformOf(set.gun.object), "set_localPosition", middle * -scale);
    set.size = 1.08f;
    logf("attach: %s shown with %d parts", code.c_str(), count);
    return true;
}

static bool put(const std::string& id) {
    destroy(set.gun);
    if (id.rfind("car_", 0) == 0) return putCar(id.substr(4));
    Object* def = weapons::findDefinition(id);
    Object* stored = def ? il::get<Object*>(def, "StoredItem", nullptr) : nullptr;
    Object *source = il::alive(stored) ? il::call(stored, "get_gameObject") : nullptr, *shelf = transformOf(set.shelf.object), *pivot = transformOf(set.pivot.object);
    Object* copy = source && shelf ? il::callStatic(unity("Object"), "Instantiate", {source, shelf}, "Object,Transform") : nullptr;
    if (!il::alive(copy)) return false;
    set.gun.set(copy);
    strip(copy);
    bool world = false, yes = true;
    V low, high, zero;
    face(pivot, "set_localRotation", {});
    il::call(transformOf(copy), "SetParent", {pivot, &world}, "Transform,Boolean");
    place(transformOf(copy), "set_localPosition", zero);
    il::call(copy, "SetActive", {&yes});
    upright(copy);
    if (!bounds(copy, low, high)) return false;
    V middle = (low + high) * 0.5f, at = where(pivot), size = high - low;
    place(transformOf(copy), "set_position", where(transformOf(copy)) + at - middle);
    set.size = std::max({size.z, size.y * 1.6f, 0.12f});
    return true;
}

void show(const std::string& id, const Pose& pose, float dt) {
    if (!open()) return;
    bool fresh = set.shown.empty();
    if (id != set.shown) {
        set.shown = id;
        if (!put(id)) logf("attach: %s could not be shown", id.c_str());
    }
    float spread = std::tan(field * 0.00872665f) * wide / high, want = set.size * 0.5f / spread * 1.22f / std::clamp(pose.zoom, 0.7f, 3.f);
    set.distance = fresh ? want : set.distance + (want - set.distance) * std::min(1.f, dt * 8);
    face(transformOf(set.pivot.object), "set_localRotation", feel::euler({pose.tilt, 0, 0}) * feel::euler({0, 90 + pose.turn, 0}));
    place(transformOf(set.camera.object), "set_localPosition", {0, 0, -set.distance});
    static auto pointer = (void* (*)(Object*))il::engine("UnityEngine.Texture::GetNativeTexturePtr");
    ID3D11Texture2D* texture = nullptr;
    if (auto* raw = pointer && il::alive(set.target.object) ? (IUnknown*)pointer(set.target.object) : nullptr) raw->QueryInterface(IID_PPV_ARGS(&texture));
    if (texture) offer(texture), texture->Release();
}

void* texture() {
    std::lock_guard g(lock);
    return offered;
}

void close() {
    offer(nullptr);
    for (il::Held* h : {&set.gun, &set.root, &set.shelf, &set.target}) destroy(*h);
    set.pivot.set(nullptr), set.camera.set(nullptr);
    set = {};
}

ImTextureID picture() {
    static ID3D11Texture2D* seen;
    static ID3D11ShaderResourceView *view, *old;
    static bool told;
    ID3D11Texture2D* now;
    {
        std::lock_guard g(lock);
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
    if (!told) told = true, logf("attach: bench picture format %d, taps %u, %s", (int)d.Format, d.SampleDesc.Count, ok ? "ok" : "failed");
    return (ImTextureID)(uintptr_t)view;
}
}
