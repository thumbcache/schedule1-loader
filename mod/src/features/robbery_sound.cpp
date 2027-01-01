#include "il2cpp.hpp"
#include "robbery.hpp"
#include <cmath>
#include <cstring>
#include <map>
#include <utility>

namespace robbery {
static constexpr int rate = 32000, voices = 4;
enum Tone { Bell, Click, Slip, Rustle, Tones };
static il::Held clips[Tones], speakers[voices];
static bool made;
struct Heard { int pin = 0, misses = 0, taken = 0; };
static std::map<int, Heard>& heard = *new std::map<int, Heard>;
static float ringIn;

static float hiss() {
    static uint32_t seed = 7;
    seed = seed * 1664525 + 1013904223;
    return (seed >> 8) / 8388608.f - 1;
}

static std::vector<float> wave(Tone tone) {
    static constexpr float lengths[Tones] = {1.1f, 0.09f, 0.22f, 0.4f};
    std::vector<float> out((size_t)(lengths[tone] * rate));
    float slow = 0;
    for (size_t i = 0; i < out.size(); i++) {
        float t = (float)i / rate, turn = 6.2831853f * t, left = lengths[tone] - t;
        slow += (hiss() - slow) * 0.35f;
        float hit = std::exp(-std::fmod(t, 0.055f) * 34);
        if (tone == Bell) out[i] = hit * (std::sin(turn * 1870) * 0.3f + std::sin(turn * 2790) * 0.2f + std::sin(turn * 4410) * 0.1f);
        if (tone == Click) out[i] = std::exp(-t * 90) * (std::sin(turn * 2300) * 0.4f + slow * 0.5f);
        if (tone == Slip) out[i] = std::exp(-t * 22) * (std::sin(turn * 310) * 0.4f + slow * 0.4f);
        if (tone == Rustle) out[i] = slow * 0.5f * std::fabs(std::sin(turn * 9)) * std::exp(-t * 5);
        out[i] *= std::min(1.f, left * 60);
    }
    return out;
}

static Object* clipOf(const std::vector<float>& sound) {
    static auto construct = (Object * (*)()) il::engine("UnityEngine.AudioClip::Construct_Internal");
    static auto shape = (void (*)(Object*, Object*, int, int, int, bool))il::engine("UnityEngine.AudioClip::CreateUserSound");
    static auto write = (bool (*)(Object*, Object*, int, int))il::engine("UnityEngine.AudioClip::SetData");
    Object* clip = construct && shape && write ? construct() : nullptr;
    if (!il::alive(clip)) return nullptr;
    int count = (int)sound.size(), keep = 32;
    shape(clip, il::str("leet robbery"), count, 1, rate, false);
    Object* data = il::newArray(il::cls("System", "Single"), sound.size());
    if (!data) return nullptr;
    memcpy((char*)data + 0x20, sound.data(), sound.size() * 4);
    if (!write(clip, data, count, 0)) return nullptr;
    il::call(clip, "set_hideFlags", {&keep});
    return clip;
}

static void warm() {
    if (std::exchange(made, true)) return;
    bool ok = true;
    for (int i = 0; i < Tones; i++) clips[i].set(clipOf(wave((Tone)i))), ok &= il::alive(clips[i].object);
    logf("robbery: sounds %s", ok ? "ok" : "failed");
}

static Object* speaker(int index) {
    il::Held& held = speakers[index];
    if (il::alive(held.object)) return held.object;
    Object* manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"));
    int kind = 2;
    float loud = 1, flat = 1;
    bool space = true;
    Object* fresh = manager ? il::call(manager, "CreateAudioSourceController", {&kind, clips[0].object, &loud, &space}) : nullptr;
    if (!il::alive(fresh)) return nullptr;
    if (Object* source = il::get<Object*>(fresh, "_audioSource", nullptr); il::alive(source)) {
        il::call(source, "set_spatialBlend", {&flat});
        static auto closest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_minDistance");
        static auto widest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_maxDistance");
        if (closest && widest) closest(source, 4), widest(source, 70);
    }
    held.set(fresh);
    return fresh;
}

static void play(Tone tone, Spot at, float loud, float pitch = 1) {
    static int next;
    warm();
    Object* v = il::alive(clips[tone].object) ? speaker(next = (next + 1) % voices) : nullptr;
    if (!v) return;
    Vec3 place{at.x, at.y + 1, at.z};
    il::call(il::call(v, "get_transform"), "set_position", {&place});
    il::call(v, "SetClip", {clips[tone].object});
    il::call(v, "set_VolumeMultiplier", {&loud});
    il::call(v, "set_PitchMultiplier", {&pitch});
    il::call(v, "Play");
}

void noise(Noise kind, Spot at, float loud) {
    static constexpr struct { Tone tone; float pitch; } sounds[] = {{Slip, 0.42f}, {Click, 0.45f}, {Click, 1.7f}, {Click, 0.8f}, {Rustle, 0.9f}};
    play(sounds[(int)kind].tone, at, loud, sounds[(int)kind].pitch);
}

void listen(const Board& b, float dt) {
    ringIn -= dt;
    std::map<int, Heard> now;
    bool rang = false;
    for (auto& s : b.scenes) {
        Spot at = s.kind == Kind::Heist ? pharmacy : shops[s.shop].till;
        Heard h{s.pin, s.misses, s.taken + s.bag};
        if (auto old = heard.find(s.id); old != heard.end()) {
            if (h.misses > old->second.misses) play(Slip, at, 0.8f);
            else if (h.pin > old->second.pin) play(Click, at, 0.9f);
            if (h.taken > old->second.taken) play(Rustle, at, 0.8f);
        }
        now[s.id] = h;
        if (s.called && ringIn <= 0) play(Bell, at, 0.55f), rang = true;
    }
    for (auto& s : b.loot.running) {
        Heard h{0, 0, s.found};
        if (auto old = heard.find(s.id); old == heard.end()) play(Click, s.at, 0.8f);
        else if (h.taken > old->second.taken) play(Rustle, s.at, 0.7f);
        now[s.id] = h;
        if (s.kind == Target::Car && s.loud && s.alarm >= 0 && ringIn <= 0) play(Bell, s.at, 0.4f), rang = true;
    }
    if (rang) ringIn = 1.1f;
    heard = now;
}

void quiet() {
    for (auto& v : speakers) v.set(nullptr);
    heard.clear();
}
}
