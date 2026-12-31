#pragma once
#include "use_clips.hpp"

namespace use {
struct SwigBeat {
    bool swallowed = false, ended = false;
    int soundCount = 0;
    Sound sounds[4] = {};
    void add(Sound s) { if (soundCount < 4) sounds[soundCount++] = s; }
};

class Swigger {
public:
    void start(const Look& look, int left, int full, float abv, bool sealed);
    SwigBeat step(float dt, bool held);
    void leftNow(int left);
    void cancel();
    void stop() { stage = Idle; }
    void aim(V mouth) { shown.mouth = mouth; }
    bool active() const { return stage != Idle; }
    bool lowering() const { return stage == Away; }
    int gulps() const { return state.gulps; }
    const Look& look() const { return shown; }
    Scene scene() const;

private:
    enum Stage { Idle, Take, Raise, Drink, Lower, React, Put, Away };
    void to(Stage next) { stage = next, clock = 0; }
    void drinkOn(float dt, bool held, SwigBeat& beat);
    void react(float before, bool held, SwigBeat& beat);
    float share() const { return full > 0 ? float(left) / full : 0; }
    Stage stage = Idle;
    Look shown;
    Swig state;
    float clock = 0, taken = 0, sinceGulp = 0, down = 0;
    int left = 0, full = 1;
    bool counted = false, armed = false;
};

float burnOf(float abv, int gulps);
float reactionLength(const Swig& s);
}
