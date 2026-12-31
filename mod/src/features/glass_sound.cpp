#include "glass_break.hpp"
#include "glass_sound.hpp"
#include <cstring>

namespace panes {
static il::Held clips[3][2];
static il::Held voicesHeld[8];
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
    for (int i = 0; i < 2; i++) {
        clips[0][i].set(clipOf(crackSound(11 + i), "leet glass crack"));
        clips[1][i].set(clipOf(shatterSound(23 + i), "leet glass shatter"));
        clips[2][i].set(clipOf(tinkleSound(37 + i), "leet glass tinkle"));
    }
    bool ours = true;
    for (auto& kind : clips)
        for (auto& clip : kind) ours &= il::alive(clip.object);
    if (!ours) {
        static const char* spare[] = {"Glass_Bottle_Impact_Hit_And_Bounce_02", "Car_Medium_Light_Smash_Glass_01", "Glass_Bottle_Impact_Hit_And_Bounce_04"};
        for (int i = 0; i < 3; i++) {
            Object* clip = fromGame(spare[i]);
            for (auto& slot : clips[i]) slot.set(clip);
            usable &= il::alive(clip);
        }
    }
    logf("glass: sounds %s", !usable ? "failed, glass breaks silently" : ours ? "ok" : "from the game");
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

void play(Noise noise, Vec3 at, float loud) {
    static int next, turn;
    warm();
    if (!usable) return;
    next = (next + 1) % 8, turn++;
    Object* v = voice(next);
    if (!v) return;
    il::call(transformOf(v), "set_position", {&at});
    float pitch = 0.92f + 0.05f * (turn * 7 % 5);
    il::call(v, "SetClip", {clips[(int)noise][turn % 2].object});
    il::call(v, "set_VolumeMultiplier", {&loud});
    il::call(v, "set_PitchMultiplier", {&pitch});
    il::call(v, "Play");
}

void quiet() {
    for (auto& v : voicesHeld) v.set(nullptr);
}
}
