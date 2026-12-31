#include "frame.hpp"
#include "game.hpp"
#include "glass.hpp"
#include "look.hpp"
#include "trips.hpp"
#include "ui.hpp"
#include <algorithm>
#include <cmath>

namespace frame {
using LoopFn = void (*)(Object*, void*, Object*, Method*);
using CameraFn = void (*)(void*, char*, Method*);
using IssueFn = void (*)(void*, int);
static LoopFn originalLoop;
static CameraFn originalCamera;

static constexpr int viewAt = 0x0, projectionAt = 0x40, cameraAt = 0xC0, renderTypeAt = 0xC8, targetAt = 0xD0, clearDepthAt = 0x164, cameraTypeAt = 0x168, needsDepthAt = 0x16F;

struct LampRef {
    Object* light = nullptr;
    void* handle = nullptr;
    Vec3 at, facing;
    float color[3] = {}, range = 0, cosine = -2, weight = 0;
    int still = 0;
    bool lit = false;
};
struct Texture {
    il::Held object;
    int w = 0, h = 0;
    DWORD at = 0;
    IUnknown* native = nullptr;
};

static std::vector<LampRef> lamps;
static Vec3 sunDirection;
static float sunStrength, delta = 0.016f;
static glass::View view;
static bool sceneSeen;

static Class* cLight() { return il::cls("UnityEngine", "Light"); }
static float number(Object* o, const char* getter, float fallback) { return il::value(il::call(o, getter), fallback); }
static float length(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

std::vector<Object*> findAll(Class* type) {
    Object* of = il::typeOf(type);
    int sort = 0;
    return of ? il::array(il::callStatic(il::cls("UnityEngine", "Object"), "FindObjectsByType", {of, &sort}, "Type")) : std::vector<Object*>{};
}

static IssueFn issue() {
    static auto fn = (IssueFn)il::engine("UnityEngine.GL::GLIssuePluginEvent");
    return fn;
}
static void send(Event kind, int slot) { issue()((void*)ui::sceneReady, kind << 8 | slot); }

static void readLamp(LampRef& l) {
    l.lit = il::alive(l.light) && il::value(il::call(l.light, "get_isActiveAndEnabled"), false);
    if (!l.lit) return;
    int type = il::value(il::call(l.light, "get_type"), 1);
    float strength = number(l.light, "get_intensity", 0);
    l.range = number(l.light, "get_range", 0);
    Object* t = type == 0 || type == 2 ? il::call(l.light, "get_transform") : nullptr;
    if (!il::alive(t) || strength < 0.05f || l.range < 1.5f || l.range > 80) {
        l.lit = false;
        return;
    }
    Vec3 at = il::value(il::call(t, "get_position"), Vec3{});
    l.still = length(at - l.at) < 0.05f ? l.still + 1 : 0;
    l.at = at;
    l.facing = il::value(il::call(t, "get_forward"), Vec3{0, -1, 0});
    l.cosine = type == 0 ? std::cos(number(l.light, "get_spotAngle", 60) / 2 / 57.29578f) : -2;
    struct { float r, g, b, a; } c = il::value(il::call(l.light, "get_color"), decltype(c){1, 1, 1, 1});
    float amount = 0.05f * std::min(1.f, std::sqrt(strength / 3));
    l.color[0] = std::pow(std::max(c.r, 0.f), 2.2f) * amount, l.color[1] = std::pow(std::max(c.g, 0.f), 2.2f) * amount, l.color[2] = std::pow(std::max(c.b, 0.f), 2.2f) * amount;
}

static void findLamps() {
    std::erase_if(lamps, [](LampRef& l) {
        if (il::alive(l.light)) return false;
        il::unpin(l.handle);
        return true;
    });
    for (Object* o : findAll(cLight())) {
        if (!il::alive(o) || lamps.size() >= 2000) continue;
        if (std::any_of(lamps.begin(), lamps.end(), [&](LampRef& l) { return l.light == o; })) continue;
        LampRef l;
        l.light = o, l.handle = il::pin(o);
        lamps.push_back(l);
    }
    static size_t told;
    if (!told && !lamps.empty()) logf("lamps: %d lights found", (int)(told = lamps.size()));
}

static void updateLamps(bool on) {
    static DWORD searched;
    static size_t next;
    if (!on) {
        for (LampRef& l : lamps) il::unpin(l.handle);
        lamps.clear();
        searched = 0;
        return;
    }
    if (!searched || GetTickCount() - searched > 5000) searched = GetTickCount(), findLamps();
    for (size_t i = 0; i < 24 && i < lamps.size(); i++) readLamp(lamps[next++ % lamps.size()]);
    for (LampRef& l : lamps) l.weight = std::clamp(l.weight + (l.lit && l.still > 0 ? delta : -delta) * 2, 0.f, 1.f);
}

static void updateSun() {
    static DWORD last;
    if (GetTickCount() - last < 100) return;
    last = GetTickCount();
    sunStrength = 0;
    Object* sun = il::callStatic(il::cls("UnityEngine", "RenderSettings"), "get_sun");
    if (!il::alive(sun) || !il::value(il::call(sun, "get_isActiveAndEnabled"), false)) return;
    sunStrength = std::clamp(number(sun, "get_intensity", 0) * 2, 0.f, 1.f);
    if (Object* t = il::call(sun, "get_transform")) sunDirection = il::value(il::call(t, "get_forward"), Vec3{0, -1, 0}) * -1;
}

static Vec3 turn(const float* m, Vec3 v) { return {m[0] * v.x + m[4] * v.y + m[8] * v.z, m[1] * v.x + m[5] * v.y + m[9] * v.z, -(m[2] * v.x + m[6] * v.y + m[10] * v.z)}; }

static void placeLamps(const float* m) {
    struct Near { float score; const LampRef* lamp; Vec3 at; };
    static std::vector<Near> found;
    found.clear();
    for (const LampRef& l : lamps) {
        if (l.weight <= 0) continue;
        Vec3 p = turn(m, l.at) + Vec3{m[12], m[13], -m[14]};
        float away = length(p);
        if (p.z > -10 && away < 60) found.push_back({away, &l, p});
    }
    size_t count = std::min(found.size(), (size_t)glass::lampLimit);
    std::partial_sort(found.begin(), found.begin() + count, found.end(), [](const Near& a, const Near& b) { return a.score < b.score; });
    view.lamps = (int)count;
    for (size_t i = 0; i < count; i++) {
        const LampRef& l = *found[i].lamp;
        glass::Lamp& to = view.lamp[i];
        Vec3 f = turn(m, l.facing);
        float fade = l.weight * std::clamp((60 - found[i].score) / 20, 0.f, 1.f);
        to = {{found[i].at.x, found[i].at.y, found[i].at.z, l.range}, {l.color[0] * fade, l.color[1] * fade, l.color[2] * fade, l.cosine > -2 ? 1.f : 0.f}, {f.x, f.y, f.z, l.cosine}};
    }
}

static IUnknown* nativeDepth(Texture& known) {
    static int id;
    static auto pointer = (void* (*)(Object*))il::engine("UnityEngine.Texture::GetNativeTexturePtr");
    Class* shader = il::cls("UnityEngine", "Shader");
    if (!id) id = il::value(il::callStatic(shader, "PropertyToID", {il::str("_CameraDepthTexture")}), 0);
    Object* texture = il::callStatic(shader, "GetGlobalTexture", {&id}, "Int32");
    int w = il::alive(texture) ? il::value(il::call(texture, "get_width"), 0) : 0, h = w ? il::value(il::call(texture, "get_height"), 0) : 0;
    if (w < 64 || h < 64 || !pointer) return nullptr;
    if (texture == known.object.object && w == known.w && h == known.h && GetTickCount() - known.at < 3000) return known.native;
    known.object.set(texture);
    known.w = w, known.h = h, known.at = GetTickCount();
    auto* fresh = (IUnknown*)pointer(texture);
    if (fresh) fresh->AddRef();
    if (known.native) known.native->Release();
    return known.native = fresh;
}

static void readLens(Object* camera, float& nearPlane, float& farPlane) {
    nearPlane = std::max(number(camera, "get_nearClipPlane", nearPlane), 0.001f);
    farPlane = std::max(number(camera, "get_farClipPlane", farPlane), nearPlane + 1);
}

static void sceneCamera(char* data) {
    static Texture known;
    IUnknown* depth = nativeDepth(known);
    static bool told;
    if (!told) logf("scene depth: %dx%d, %s", known.w, known.h, depth ? "ok" : "missing");
    told = true;
    if (!depth) return;
    const float *m = (float*)(data + viewAt), *p = (float*)(data + projectionAt);
    view.deep = std::fabs(p[5]) > 0.01f;
    view.front = false;
    view.tangent = view.deep ? 1 / std::fabs(p[5]) : 0.577f;
    readLens(*(Object**)(data + cameraAt), view.nearPlane, view.farPlane);
    Vec3 up = turn(m, {0, 1, 0}), sun = turn(m, sunDirection);
    view.up[0] = up.x, view.up[1] = up.y, view.up[2] = up.z;
    view.sun[0] = sun.x, view.sun[1] = sun.y, view.sun[2] = sun.z, view.sun[3] = sunStrength;
    placeLamps(m);
    send(EventDepth, glass::share(depth, view));
    sceneSeen = true;
}

static void handsCamera(char* data) {
    static Texture known;
    if (!sceneSeen || !data[clearDepthAt] || !data[needsDepthAt]) return;
    IUnknown* depth = nativeDepth(known);
    if (!depth) return;
    readLens(*(Object**)(data + cameraAt), view.handsNear, view.handsFar);
    view.front = true;
    send(EventHands, glass::share(depth, view));
}

static void onCamera(void* context, char* data, Method* m) {
    originalCamera(context, data, m);
    if (!data || !issue() || (!look::deep(cfg) && !trips::showing())) return;
    if (*(int*)(data + cameraTypeAt) != 1 || *(Object**)(data + targetAt) || !il::alive(*(Object**)(data + cameraAt))) return;
    if (*(int*)(data + renderTypeAt) == 0) sceneCamera(data);
    else handsCamera(data);
}

static float elapsed() {
    static LARGE_INTEGER frequency, last;
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float dt = std::clamp(float(now.QuadPart - last.QuadPart) / frequency.QuadPart, 0.001f, 0.1f);
    last = now;
    return dt;
}

static void onLoop(Object* pipeline, void* loop, Object* request, Method* m) {
    if (request) return originalLoop(pipeline, loop, request, m);
    sceneSeen = view.deep = view.front = false;
    bool any = (look::any(cfg, true) || trips::showing()) && issue();
    if (any) {
        view.seconds = delta = elapsed();
        updateSun();
    }
    if (any || !lamps.empty()) updateLamps(any && cfg.t[LampGlow].on);
    originalLoop(pipeline, loop, request, m);
    if (!any) return;
    static auto screen = (void (*)())il::engine("UnityEngine.Graphics::Internal_SetNullRT");
    if (screen) screen();
    send(EventScene, glass::share(nullptr, view));
}

void install() {
    originalLoop = (LoopFn)il::swapMethod(il::method(il::cls("UnityEngine.Rendering", "RenderPipelineManager"), "DoRenderLoop_Internal", 3), (void*)onLoop);
    logf("render hook: %s", originalLoop ? "ok" : "failed");
    Method* camera = il::method(il::cls("UnityEngine.Rendering.Universal", "UniversalRenderPipeline"), "RenderSingleCamera", 2, "ScriptableRenderContext,CameraData");
    bool ok = camera && il::detour(il::code(camera), (void*)onCamera, (void**)&originalCamera);
    logf("camera hook: %s", ok ? "ok" : "failed");
}
}
