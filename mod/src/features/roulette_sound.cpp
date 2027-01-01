#include "places_build.hpp"
#include "roulette.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace roulette {
static constexpr int rate = 32000, takes = 3, voices = 6;
enum Clip { Chip, Tick = Chip + takes, Drop = Tick + takes, Roll, Clips };
static il::Held clips[Clips], speakers[voices], rollers[2];
static bool warmed, usable, turning[2];

static std::vector<float> knock(int seed, float length, std::initializer_list<std::pair<float, float>> tones, float fall, float hiss) {
    std::vector<float> out((size_t)(length * rate));
    uint32_t dice = (uint32_t)seed * 7919u + 17;
    float slow = 0;
    for (size_t i = 0; i < out.size(); i++) {
        float t = (float)i / rate;
        dice = dice * 1664525u + 1013904223u;
        float noise = (float)(dice >> 8) / 8388608.f - 1;
        slow += (noise - slow) * 0.55f;
        float v = hiss * slow * std::exp(-t * fall * 2.6f);
        for (auto [pitch, loud] : tones) v += loud * std::sin(6.2831853f * pitch * (1 + 0.013f * (float)seed) * t) * std::exp(-t * fall * (0.7f + pitch / 5000));
        out[i] = v * std::min(1.f, t * 4000) * std::min(1.f, (length - t) * 80);
    }
    return out;
}

static std::vector<float> roll() {
    size_t length = rate * 2, over = rate / 4;
    std::vector<float> raw(length + over), out(length);
    uint32_t dice = 91;
    float low = 0, lower = 0;
    for (size_t i = 0; i < raw.size(); i++) {
        dice = dice * 1664525u + 1013904223u;
        float noise = (float)(dice >> 8) / 8388608.f - 1, t = (float)i / rate;
        low += (noise - low) * 0.26f, lower += (low - lower) * 0.045f;
        raw[i] = (low - lower) * (0.52f + 0.1f * std::sin(6.2831853f * 1.5f * t)) + lower * 0.9f;
    }
    for (size_t i = 0; i < length; i++) {
        float part = i < over ? (float)i / (float)over : 1;
        out[i] = raw[i] * std::sqrt(part) + (i < over ? raw[length + i] * std::sqrt(1 - part) : 0);
    }
    return out;
}

static Object* clipOf(const std::vector<float>& wave) {
    static auto construct = (Object * (*)()) il::engine("UnityEngine.AudioClip::Construct_Internal");
    static auto shape = (void (*)(Object*, Object*, int, int, int, bool))il::engine("UnityEngine.AudioClip::CreateUserSound");
    static auto write = (bool (*)(Object*, Object*, int, int))il::engine("UnityEngine.AudioClip::SetData");
    Object* clip = construct && shape && write ? construct() : nullptr;
    if (!il::alive(clip)) return nullptr;
    int count = (int)wave.size(), keep = 32;
    shape(clip, il::str("leet roulette"), count, 1, rate, false);
    Object* data = il::newArray(il::cls("System", "Single"), wave.size());
    if (!data) return nullptr;
    memcpy((char*)data + 0x20, wave.data(), wave.size() * 4);
    if (!write(clip, data, count, 0)) return nullptr;
    il::call(clip, "set_hideFlags", {&keep});
    return clip;
}

static bool warm() {
    if (std::exchange(warmed, true)) return usable;
    for (int i = 0; i < takes; i++) {
        clips[Chip + i].set(clipOf(knock(i, 0.13f, {{2350, 0.34f}, {3710, 0.24f}, {5840, 0.12f}}, 62, 0.4f)));
        clips[Tick + i].set(clipOf(knock(i + 5, 0.08f, {{3150, 0.3f}, {5230, 0.2f}}, 105, 0.35f)));
    }
    clips[Drop].set(clipOf(knock(3, 0.2f, {{860, 0.3f}, {1790, 0.24f}, {3300, 0.12f}}, 34, 0.35f)));
    clips[Roll].set(clipOf(roll()));
    usable = true;
    for (auto& c : clips) usable &= il::alive(c.object);
    logf("roulette: sounds %s", usable ? "ok" : "failed");
    return usable;
}

static Object* speaker(il::Held& held, bool loop) {
    if (il::alive(held.object)) return held.object;
    Object* manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"));
    int kind = 2;
    float loud = 1, flat = 1;
    bool space = true;
    Object* fresh = manager ? il::call(manager, "CreateAudioSourceController", {&kind, clips[loop ? Roll : Chip].object, &loud, &space}) : nullptr;
    if (!il::alive(fresh)) return nullptr;
    if (Object* source = il::get<Object*>(fresh, "_audioSource", nullptr); il::alive(source)) {
        il::call(source, "set_spatialBlend", {&flat});
        static auto closest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_minDistance");
        static auto widest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_maxDistance");
        if (closest && widest) closest(source, 1.2f), widest(source, 14);
    }
    if (loop) il::call(fresh, "SetLoop", {&space});
    held.set(fresh);
    return fresh;
}

static void start(Object* v, Object* clip, Vec3 at, float loud, float pitch) {
    il::call(places::transformOf(v), "set_position", {&at});
    if (clip) il::call(v, "SetClip", {clip});
    il::call(v, "set_VolumeMultiplier", {&loud});
    il::call(v, "set_PitchMultiplier", {&pitch});
}

void sound(Noise noise, Vec3 at, float loud, float pitch) {
    static int next, take;
    if (!warm()) return;
    take = (take + 1) % takes;
    Object* v = speaker(speakers[next = (next + 1) % voices], false);
    if (!v) return;
    int clip = noise == Noise::Chip ? Chip + take : noise == Noise::Tick ? Tick + take : Drop;
    start(v, clips[clip].object, at, loud, pitch);
    il::call(v, "Play");
}

void rolling(int desk, bool on, Vec3 at, float speed) {
    if (!on && !turning[desk]) return;
    Object* v = warm() ? speaker(rollers[desk], true) : nullptr;
    if (!v) return;
    if (on) start(v, nullptr, at, std::clamp(speed * 0.13f, 0.f, 0.75f), std::clamp(0.72f + speed * 0.06f, 0.7f, 1.3f));
    if (on != turning[desk]) il::call(v, on ? "Play" : "Stop");
    turning[desk] = on;
}

void silence() {
    for (int i = 0; i < 2; i++) {
        if (turning[i] && il::alive(rollers[i].object)) il::call(rollers[i].object, "Stop");
        rollers[i].set(nullptr), turning[i] = false;
    }
    for (auto& v : speakers) v.set(nullptr);
}
}
