#pragma once
#include "glass_cut.hpp"
#include "moves_math.hpp"
#include <string>
#include <vector>

namespace breakin {
using moves::Figure;
using use::Q;
using use::V;

struct Arm { float upper = 0.2516f, fore = 0.2596f, hand = 0.1f, thick = 0.045f, wrist = 0.036f; };

struct Hole {
    cut::Shape rim;
    std::vector<cut::Shape> left;
    float front = 0, back = 0.045f;
};
struct Clearing {
    static constexpr int cells = 72;
    cut::P low, high;
    std::vector<float> room;
    float most = -1;
    cut::P best;
    explicit Clearing(const Hole& hole);
    float at(cut::P p) const;
};
float roomAt(const Hole& hole, cut::P p);
bool freeOf(const Hole& hole, V p, float thick);

struct Goal {
    V grip;
    float floor = -1;
    bool knob = true;
};
enum class Why { Fine, Small, Distant };
struct Reach {
    Why why = Why::Small;
    int side = 1;
    V shoulder, entry, from{0, 0, -1}, grip, along, brace;
    float swivelIn = 0, swivelAt = 0, floor = -1, deep = 0.12f, turn = 0;
    bool braced = false, knob = true;
    std::vector<float> pace;
};
struct Pose { V shoulder, elbow, wrist, along; };
Reach plan(const Hole& hole, const Goal& goal, const Arm& arm = {});
struct Beat { float s = 0, x = 0, y = 0, turned = 0; };
Pose armAt(const Reach& r, const Beat& beat, const Arm& arm = {});
bool clear(const Hole& hole, const Pose& pose, const Arm& arm = {});
V standOf(const Reach& r);
float pacing(Reach& r, const Arm& arm = {});
float gripDepth(const Hole& hole, float leaf);

Beat beatAt(float share);

enum class Kind { None, Reach, Lock, Ram, Kick, Pull, Pry, Grab, Rummage, Smash, Count };
struct Job {
    Kind kind = Kind::None;
    int style = 0;
    V at;
    float yaw = 0, seconds = 3, floor = -1;
    Reach reach;
};
int stylesOf(Kind kind);
int nextStyle(Kind kind, int before, uint32_t roll);
struct Blow { float at = 1; bool last = false; };
std::vector<Blow> blows(const Job& job);
Figure figureOf(const Job& job, float share, float time, const Beat& beat);
use::Place rootOf(const Job& job);
V eyeOf(const Figure& f);
V standingEye();
float gapOf(Kind kind, int style = 0);
bool armIn(Kind kind);
struct Tools { bool shown = false; int kind[2] = {-1, -1}; };
Tools toolsOf(Kind kind);
use::Place toolIn(int kind);
V tipOf(int kind);
enum Tool { Pick, Tension, Bar, ToolCount };
float shakeOf(const Job& job, float share);
std::string pack(const Job& job);
bool unpack(const std::string& text, Job& job);

struct Run {
    static constexpr float back = 0.4f, approach = 0.12f;
    Job job;
    float share = 0, time = 0;
    Beat beat;
    bool on = false, retreat = false, done = false;
    void begin(const Job& next);
    void step(float held, bool holding, bool danger, float dt);
    void stop() { *this = {}; }
    use::Place root(V feet) const;
    Figure figure() const { return figureOf(job, share, time, beat); }
};

struct Glass { int group, pane; cut::P low, high; };
cut::Shape openPart(const Glass& glass, const cut::Shape& rim);
struct Front {
    const char* name;
    int shop, home;
    V lock, out;
    float back;
    std::vector<Glass> glass;
};
extern const std::vector<Front> fronts;
const Front* frontOf(int shop, int home);
struct Doorway {
    V origin, right, out;
    V in(V p) const { return {use::dot(p - origin, right), p.y - origin.y, -use::dot(p - origin, out)}; }
    V to(V p) const { return origin + right * p.x - out * p.z + V{0, p.y, 0}; }
    float yaw() const;
};
Doorway facing(V lock, V out);

enum class Way { None, Reach, Climb };
Way choose(bool canReach, bool canClimb, V eye, V look, V lock, V window, Way before);
}
