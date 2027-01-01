#pragma once
#include "use_clips.hpp"

namespace use {
struct Beat {
    bool hit = false, ended = false;
    int soundCount = 0;
    Sound sounds[8] = {};
};

class Play {
public:
    bool start(const Look& look);
    Beat step(float dt);
    void cancel();
    bool rush();
    bool preparing() const { return stage == Playing && !rushing && clock < clip.ready; }
    bool steady() const { return clip.steady; }
    float untilHit() const;
    void stop();
    void aim(V mouth) { shown.mouth = mouth; }
    bool active() const { return stage != Idle; }
    bool lowering() const { return stage == Lowering; }
    bool landed() const { return stage != Idle && done; }
    float at() const { return clock; }
    const Look& look() const { return shown; }
    Scene scene() const;

private:
    enum Stage { Idle, Playing, Lowering };
    Stage stage = Idle;
    Look shown;
    Clip clip;
    float clock = 0, down = 0;
    bool done = false, rushing = false;
};

class Tracker {
public:
    struct Seen {
        const void* product = nullptr;
        float held = 0;
        bool busy = false;
        int left = 0;
    };
    enum Event { None, Begin, Cancel, Done };
    Event see(const Seen& now, float delay, float dt);
    bool active() const { return following; }
    float waited() const { return busyFor; }
    void forget() { *this = {}; }

private:
    Event finish(bool consumed);
    const void* product = nullptr;
    bool following = false, wasBusy = false;
    float busyFor = 0;
    int had = 0;
};

class Tilt {
public:
    V angles(V seen, V want);
    void forget() { given = 0; }

private:
    float given = 0;
};

substances::Dose usual(int drugType, const std::string& item);

enum Smoke { SmokeJoint, SmokeBong, SmokeMixed };
substances::Way smokeWay(const substances::Dose& dose, int choice, float roll);
}
