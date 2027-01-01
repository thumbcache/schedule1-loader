#include "use_voice.hpp"
#include "il2cpp.hpp"
#include "toll_sounds.hpp"
#include "use_math.hpp"
#include <cstring>

namespace use::voice {
static il::Held coughs[3], breath, hiccups[3], retches[2], slow, speaker;
static bool made, usable;

static Object* clipOf(const std::vector<float>& wave, const char* name) {
    static auto construct = (Object * (*)()) il::engine("UnityEngine.AudioClip::Construct_Internal");
    static auto shape = (void (*)(Object*, Object*, int, int, int, bool))il::engine("UnityEngine.AudioClip::CreateUserSound");
    static auto write = (bool (*)(Object*, Object*, int, int))il::engine("UnityEngine.AudioClip::SetData");
    Object* clip = construct && shape && write ? construct() : nullptr;
    if (!il::alive(clip)) return nullptr;
    int count = (int)wave.size(), keep = 32;
    shape(clip, il::str(name), count, 1, throat::rate, false);
    Object* data = il::newArray(il::cls("System", "Single"), wave.size());
    if (!data) return nullptr;
    memcpy((char*)data + 0x20, wave.data(), wave.size() * 4);
    if (!write(clip, data, count, 0)) return nullptr;
    il::call(clip, "set_hideFlags", {&keep});
    return clip;
}

void warm() {
    if (made) return;
    made = usable = true;
    for (int i = 0; i < 3; i++) coughs[i].set(clipOf(throat::cough(5 + i * 3), "leet cough")), usable &= il::alive(coughs[i].object);
    breath.set(clipOf(throat::sigh(4), "leet breath"));
    for (int i = 0; i < 3; i++) hiccups[i].set(clipOf(throat::hiccup(3 + i * 4), "leet hiccup"));
    for (int i = 0; i < 2; i++) retches[i].set(clipOf(throat::retch(2 + i * 5), "leet retch"));
    slow.set(clipOf(throat::slowBreath(6), "leet slow breath"));
    usable &= il::alive(breath.object) && il::alive(slow.object);
    logf("use: throat sounds %s", usable ? "ok" : "failed, coughing is silent");
}

static Object* source() {
    if (il::alive(speaker.object)) return speaker.object;
    Object* manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"));
    int kind = 2;
    float loud = 1;
    bool space = true;
    Object* fresh = manager ? il::call(manager, "CreateAudioSourceController", {&kind, coughs[0].object, &loud, &space}) : nullptr;
    speaker.set(il::alive(fresh) ? fresh : nullptr);
    return speaker.object;
}

static void play(Object* clip, Object* listener, float loud, float pitch) {
    warm();
    Object* s = usable ? source() : nullptr;
    Object *t = s ? il::call(s, "get_transform") : nullptr, *head = il::alive(listener) ? il::call(listener, "get_transform") : nullptr;
    if (!t || !head) return;
    V at = il::value(il::call(head, "get_position"), V{});
    il::call(t, "set_position", {&at});
    il::call(s, "SetClip", {clip});
    il::call(s, "set_VolumeMultiplier", {&loud});
    il::call(s, "set_PitchMultiplier", {&pitch});
    il::call(s, "Play");
}

void cough(Object* listener) {
    static int turn;
    turn++;
    play(coughs[turn % 3].object, listener, 0.8f, 0.94f + 0.04f * (turn * 5 % 4));
}
void sigh(Object* listener) { play(breath.object, listener, 0.6f, 1); }
void hiccup(Object* listener) {
    static int turn;
    turn++;
    play(hiccups[turn % 3].object, listener, 0.7f, 0.92f + 0.05f * (turn * 5 % 4));
}
void retch(Object* listener) {
    static int turn;
    turn++;
    play(retches[turn % 2].object, listener, 0.75f, 0.95f + 0.04f * (turn % 3));
}
void slowBreath(Object* listener, float loud) { play(slow.object, listener, loud, 1); }
void leave() { speaker.set(nullptr); }
}
