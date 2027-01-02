#include "glass_break.hpp"
#include "glass_sound.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>

namespace panes {
static constexpr int kinds = (int)Noise::Count, takes = 5, sources = 16;
static il::Held clips[kinds][takes];
static il::Held voicesHeld[sources];
static il::Held real, bottles[3];
static bool made, usable;

static Object* clipOf(const std::vector<float>& wave, const char* name) {
    static auto construct = (Object * (*)()) il::engine("UnityEngine.AudioClip::Construct_Internal");
    static auto shape = (void (*)(Object*, Object*, int, int, int, bool))il::engine("UnityEngine.AudioClip::CreateUserSound");
    static auto write = (bool (*)(Object*, Object*, int, int))il::engine("UnityEngine.AudioClip::SetData");
    Object* clip = construct && shape && write ? construct() : nullptr;
    if (!il::alive(clip)) return nullptr;
    int count = (int)wave.size(), keep = 32;
    shape(clip, il::str(name), count, 1, soundRate, false);
    Object* data = il::newArray(il::cls("System", "Single"), wave.size());
    if (!data) return nullptr;
    memcpy((char*)data + 0x20, wave.data(), wave.size() * 4);
    if (!write(clip, data, count, 0)) return nullptr;
    il::call(clip, "set_hideFlags", {&keep});
    return clip;
}

static std::vector<float> recorded(const char* name, int take) {
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"glass" / (std::string(name) + "_" + std::to_string(take) + ".snd"), std::ios::binary);
    char mark[4] = {};
    uint32_t rate = 0, count = 0;
    in.read(mark, 4), in.read((char*)&rate, 4), in.read((char*)&count, 4);
    if (!in || memcmp(mark, "LSND", 4) || rate != soundRate || count < 1000 || count > 400000) return {};
    std::vector<int16_t> data(count);
    in.read((char*)data.data(), (std::streamsize)count * 2);
    if (!in) return {};
    std::vector<float> out(count);
    for (uint32_t i = 0; i < count; i++) out[i] = data[i] / 32768.f;
    return out;
}

static Object* fromGame(const char* name) {
    Object* found = il::callStatic(engineClass("Resources"), "FindObjectsOfTypeAll", {il::typeOf(engineClass("AudioClip"))}, "Type");
    for (Object* clip : il::array(found))
        if (il::alive(clip) && il::text(il::call(clip, "get_name")) == name) return clip;
    return nullptr;
}

void warm() {
    if (made) return;
    made = true;
    usable = true;
    using Maker = std::vector<float> (*)(uint32_t);
    static constexpr Maker makers[kinds] = {holeSound, crackSound, smallSound, bigSound, fallSound, crunchSound, knockSound, splinterSound, thumpSound, ripSound};
    static const char* files[] = {"hole", "crack", "small", "big", "fall", "crunch"};
    int found = 0;
    for (int k = 0; k < kinds; k++)
        for (int i = 0; i < takes; i++) {
            auto wave = k < (int)std::size(files) ? recorded(files[k], i) : std::vector<float>{};
            found += !wave.empty();
            clips[k][i].set(clipOf(wave.empty() ? makers[k](11 + 13 * k + i) : wave, "leet glass"));
        }
    real.set(fromGame("Car_Medium_Light_Smash_Glass_01"));
    for (int i = 0; i < 3; i++) bottles[i].set(fromGame(("Glass_Bottle_Impact_Hit_And_Bounce_0" + std::to_string(i + 2)).c_str()));
    bool ours = true;
    for (auto& kind : clips)
        for (auto& clip : kind) ours &= il::alive(clip.object);
    if (!ours) {
        static const char* spare[] = {"Glass_Bottle_Impact_Hit_And_Bounce_02", "Glass_Bottle_Impact_Hit_And_Bounce_02", "Car_Medium_Light_Smash_Glass_01", "Car_Medium_Light_Smash_Glass_01", "Glass_Bottle_Impact_Hit_And_Bounce_04", "Glass_Bottle_Impact_Hit_And_Bounce_04"};
        for (int i = 0; i < (int)Noise::Knock; i++) {
            Object* clip = fromGame(spare[i]);
            for (auto& slot : clips[i]) slot.set(clip);
            usable &= il::alive(clip);
        }
    }
    logf("glass: sounds %s, %d recordings, car glass %s", !usable ? "failed, glass breaks silently" : ours ? "ok" : "from the game", found, il::alive(real.object) ? "ok" : "not loaded");
}

static Object* voice(int index) {
    il::Held& held = voicesHeld[index];
    if (il::alive(held.object)) return held.object;
    Object* manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"));
    int kind = 2;
    float loud = 1;
    bool space = true;
    Object* made = manager ? il::call(manager, "CreateAudioSourceController", {&kind, clips[0][0].object, &loud, &space}) : nullptr;
    if (!il::alive(made)) return nullptr;
    Object* source = il::get<Object*>(made, "_audioSource", nullptr);
    if (il::alive(source)) {
        float nearness = 3, farness = 60, flat = 1;
        il::call(source, "set_spatialBlend", {&flat});
        static auto setNear = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_minDistance");
        static auto setFar = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_maxDistance");
        if (setNear && setFar) setNear(source, nearness), setFar(source, farness);
    }
    held.set(made);
    return made;
}

static void sound(Object* clip, Vec3 at, float loud, float pitch) {
    if (!il::alive(clip)) return;
    static int next;
    next = (next + 1) % sources;
    Object* v = voice(next);
    if (!v) return;
    il::call(transformOf(v), "set_position", {&at});
    il::call(v, "SetClip", {clip});
    il::call(v, "set_VolumeMultiplier", {&loud});
    il::call(v, "set_PitchMultiplier", {&pitch});
    il::call(v, "Play");
}

void play(Noise noise, Vec3 at, float loud, float size) {
    static int turn;
    static DWORD last[kinds];
    int kind = (int)noise;
    if (GetTickCount() - last[kind] < 45) return;
    last[kind] = GetTickCount();
    warm();
    if (!usable) return;
    turn++;
    bool bottle = noise == Noise::Small && size < 0.4f;
    float pitch = (0.96f + 0.02f * (turn * 7 % 5)) * std::clamp(1.06f - 0.06f * size, 0.94f, 1.06f);
    Object* clip = bottle && il::alive(bottles[turn % 3].object) ? bottles[turn % 3].object : clips[kind][turn % takes].object;
    sound(clip, at, loud, pitch);
}

void quiet() {
    for (auto& v : voicesHeld) v.set(nullptr);
}
}
