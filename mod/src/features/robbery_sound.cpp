#include "il2cpp.hpp"
#include "robbery.hpp"
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <utility>

namespace robbery {
static constexpr int rate = 32000, voices = 6;
enum Tone { Bell, Click, Slip, Rustle, Drawer_, Paper, Coin, Tones };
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
    static constexpr float lengths[Tones] = {1.1f, 0.09f, 0.22f, 0.4f, 1.3f, 0.34f, 0.5f};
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
        if (tone == Drawer_) {
            float chime = std::exp(-t * 4.5f) * (std::sin(turn * 2093) * 0.3f + std::sin(turn * 4186) * 0.14f + std::sin(turn * 5650) * 0.07f * std::exp(-t * 8));
            float slide = t > 0.05f && t < 0.2f ? slow * 0.55f * std::sin((t - 0.05f) / 0.15f * 3.1416f) : 0, stop = t > 0.2f ? std::exp(-(t - 0.2f) * 60) * (std::sin(turn * 140) * 0.8f + slow * 0.6f) : 0;
            out[i] = chime * 0.8f + slide + stop;
        }
        if (tone == Paper) {
            float fold = std::fabs(std::sin(turn * 11 + 1.2f * std::sin(turn * 5))), crisp = hiss() - slow;
            out[i] = (crisp * 0.16f + slow * 0.28f) * fold * fold * std::min(1.f, t * 30) * std::exp(-t * 5);
        }
        if (tone == Coin) {
            static constexpr float at[] = {0, 0.031f, 0.055f, 0.092f, 0.118f, 0.163f, 0.21f, 0.28f}, note[] = {5210, 6430, 4720, 7150, 5630, 6890, 4980, 6120};
            out[i] = 0;
            for (int k = 0; k < 8; k++)
                if (float u = t - at[k]; u > 0) out[i] += std::exp(-u * 42) * (std::sin(6.2831853f * u * note[k]) * 0.13f + std::sin(6.2831853f * u * note[k] * 1.47f) * 0.07f);
        }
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

static void sound(Object* clip, Spot at, float loud, float pitch) {
    static int next;
    warm();
    Object* v = il::alive(clip) ? speaker(next = (next + 1) % voices) : nullptr;
    if (!v) return;
    Vec3 place{at.x, at.y + 1, at.z};
    il::call(il::call(v, "get_transform"), "set_position", {&place});
    il::call(v, "SetClip", {clip});
    il::call(v, "set_VolumeMultiplier", {&loud});
    il::call(v, "set_PitchMultiplier", {&pitch});
    il::call(v, "Play");
}
static void play(Tone tone, Spot at, float loud, float pitch = 1) {
    warm();
    sound(clips[tone].object, at, loud, pitch);
}

static std::vector<float> baked(const wchar_t* name) {
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"locks" / name, std::ios::binary);
    char mark[4] = {};
    uint32_t own = 0, count = 0;
    in.read(mark, 4), in.read((char*)&own, 4), in.read((char*)&count, 4);
    if (!in || memcmp(mark, "LSND", 4) || own != (uint32_t)rate || count < 1000 || count > 400000) return {};
    std::vector<int16_t> data(count);
    in.read((char*)data.data(), (std::streamsize)count * 2);
    std::vector<float> out(count);
    for (uint32_t i = 0; i < count; i++) out[i] = data[i] / 32768.f;
    return in ? out : std::vector<float>{};
}

struct Motor { il::Held clip, voice; bool on = false; };
static Motor motors[2];
static float turns, bite;

static Object* motorVoice(Motor& m) {
    if (il::alive(m.voice.object)) return m.voice.object;
    Object* manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"));
    int kind = 2;
    float loud = 0.01f, flat = 1;
    bool space = true, loops = true;
    Object* fresh = manager ? il::call(manager, "CreateAudioSourceController", {&kind, m.clip.object, &loud, &space}) : nullptr;
    if (!il::alive(fresh)) return nullptr;
    if (Object* source = il::get<Object*>(fresh, "_audioSource", nullptr); il::alive(source)) {
        il::call(source, "set_spatialBlend", {&flat}), il::call(source, "set_loop", {&loops});
        static auto closest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_minDistance");
        static auto widest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_maxDistance");
        if (closest && widest) closest(source, 5), widest(source, 90);
    }
    m.voice.set(fresh);
    return fresh;
}

void grinder(float spin, float contact, Spot at, float dt) {
    static bool tried, ok;
    static Spot last;
    if (spin <= 0 && turns <= 0.01f) {
        for (auto& m : motors)
            if (std::exchange(m.on, false) && il::alive(m.voice.object)) il::call(m.voice.object, "Stop");
        return;
    }
    if (!std::exchange(tried, true)) {
        motors[0].clip.set(clipOf(baked(L"grind_idle.snd"))), motors[1].clip.set(clipOf(baked(L"grind_cut.snd")));
        ok = il::alive(motors[0].clip.object) && il::alive(motors[1].clip.object);
        logf("robbery: grinder motor %s", ok ? "ok" : "missing");
    }
    if (!ok) return;
    if (spin > 0) last = at;
    turns += std::clamp(spin - turns, -dt * 1.1f, dt * 3.f), turns = std::max(turns, 0.f);
    bite += (contact * (spin > 0.15f) - bite) * (1 - std::exp(-dt * 14));
    for (int i = 0; i < 2; i++) {
        Object* v = motorVoice(motors[i]);
        if (!v) return;
        float pitch = (0.2f + 0.8f * turns) * (i ? 1.12f : 1.f), loud = i ? bite * std::min(1.f, turns * 1.5f) : std::min(1.f, turns * 1.6f) * (1 - 0.55f * bite);
        Vec3 place{last.x, last.y, last.z};
        il::call(il::call(v, "get_transform"), "set_position", {&place});
        il::call(v, "set_VolumeMultiplier", {&loud}), il::call(v, "set_PitchMultiplier", {&pitch});
        if (!motors[i].on) il::call(v, "SetClip", {motors[i].clip.object}), il::call(v, "Play"), motors[i].on = true;
    }
}

struct Take { const wchar_t* name; int count, last; il::Held clip[4]; };
static Take takes[] = {{L"scoop", 4, 0, {}}, {L"dig", 3, 0, {}}, {L"drop", 4, 0, {}}, {L"pour", 2, 0, {}}, {L"single", 3, 0, {}}, {L"lid", 3, 0, {}}, {L"set", 2, 0, {}}, {L"latch", 2, 0, {}}, {L"slide", 1, 0, {}}, {L"shake", 2, 0, {}}};

static void record() {
    static bool tried;
    if (std::exchange(tried, true)) return;
    int ready = 0, wanted = 0;
    for (auto& t : takes)
        for (int i = 0; i < t.count; i++) {
            std::vector<float> sound = baked((L"coin_" + std::wstring(t.name) + std::to_wstring(i) + L".snd").c_str());
            if (!sound.empty()) t.clip[i].set(clipOf(sound));
            wanted++, ready += il::alive(t.clip[i].object);
        }
    logf("robbery: %d of %d coin recordings ready", ready, wanted);
}

static bool recorded(Noise kind, Spot at, float loud) {
    int which = (int)kind - (int)Noise::Coins;
    if (which < 0) return false;
    record();
    Take& t = takes[which];
    t.last = (t.last + 1 + (t.count > 2 ? rand() % (t.count - 1) : 0)) % t.count;
    Object* clip = t.clip[t.last].object;
    if (!il::alive(clip)) return false;
    sound(clip, at, loud, 0.95f + 0.1f * (float)(rand() % 100) / 100);
    return true;
}

void noise(Noise kind, Spot at, float loud) {
    if (recorded(kind, at, loud)) return;
    static constexpr struct { Tone tone; float pitch; } sounds[] = {{Slip, 0.42f}, {Click, 0.45f}, {Click, 1.7f}, {Click, 0.8f}, {Rustle, 0.9f}, {Drawer_, 1}, {Paper, 1}, {Coin, 1}, {Coin, 0.9f}, {Coin, 0.95f}, {Coin, 0.85f}, {Coin, 1.2f}, {Click, 1.3f}, {Click, 0.5f}, {Click, 0.9f}, {Drawer_, 1}, {Coin, 1.1f}};
    static_assert(std::size(sounds) == (size_t)Noise::Shake + 1 && std::size(takes) == (size_t)Noise::Shake - (size_t)Noise::Coins + 1);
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
