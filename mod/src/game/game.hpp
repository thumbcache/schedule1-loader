#pragma once
#include "il2cpp.hpp"
#include "common.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
};
struct Quat { float x = 0, y = 0, z = 0, w = 1; };
struct Vec2 { float x = 0, y = 0; };

enum ToggleId {
    Bloom, Sharpen, Grade, Vignette, HighDetail,
    Occlusion, LightShafts, Reflections, SoftShadows, Haze, Bounce, FarBlur,
    Contact, LampGlow, AutoExposure, TimeGrade, Grain, Aberration, SmoothEdges,
    ToggleCount
};
enum Detail {
    DetailScale, DetailShadows, DetailBias,
    DetailShadowMap, DetailCascades, DetailShadowSoft, DetailLampMap, DetailLampTier, DetailLampShadowRange,
    DetailAniso, DetailMipLimit, DetailStream, DetailColorBits,
    DetailPixelLights, DetailLightCount, DetailLampRange, DetailReflection,
    DetailObjects, DetailFar, DetailFog, DetailGrassRange, DetailGrassDensity, DetailTrees, DetailTerrain,
    DetailSkin, DetailFade, DetailEdges, DetailMsaa,
    DetailCount
};
enum Preset { PresetOff, PresetLow, PresetMedium, PresetHigh, PresetUltra, PresetExtreme, PresetCustom, PresetCount };
struct Toggle {
    const char* id;
    std::atomic<bool> on{false};
};

struct Settings {
    Toggle t[ToggleCount];
    std::atomic<float> bloom{0.45f}, sharpen{0.5f}, contrast{1.08f}, saturation{1.15f}, warmth{0.05f}, exposure{1.05f}, vignette{0.35f};
    std::atomic<float> level[DetailCount];
    std::atomic<int> preset{PresetOff}, shaderQuality{2};
    std::atomic<float> occlusion{1.5f}, shafts{2}, night{0.25f}, filmic{0.4f}, haze{0.4f}, bounce{0.8f}, farBlur{0.5f};
    std::atomic<float> contact{0.6f}, lampGlow{0.5f}, grain{0.25f}, aberration{0.3f};
    std::atomic<int> pack{0};
    Settings();
    void load();
    void save();
};
extern Settings cfg;

struct Vehicle { std::string code, name; };

struct Status {
    bool inWorld = false, host = false, lobby = false, paused = false;
    float cash = 0, bank = 0, health = 0;
    int wanted = 0, time = 0, xp = 0;
    Vec3 position;
    float verticalFov = 60;
};

namespace game {
bool focusing(Object* camera);
void load();
void tick();
void setVideoOpen(bool open);
bool videoOpen();
bool plain();
bool steer(Vec3* ways, size_t count);
void usePack(int index);
extern const std::vector<const char*> packNames;
Status status();
void addCash(float amount);
void addXp(int amount);
void teleport(Vec3 position);
}
