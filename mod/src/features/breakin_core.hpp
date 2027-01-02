#pragma once
#include "glass_cut.hpp"
#include "hands_core.hpp"
#include "moves_body.hpp"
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
    V lean, focus;
};
struct Pose { V shoulder, elbow, wrist, along; };
Reach plan(const Hole& hole, const Goal& goal, const Arm& arm = {});
struct Beat { float s = 0, x = 0, y = 0, turned = 0; };
Pose armAt(const Reach& r, const Beat& beat, const Arm& arm = {});
bool clear(const Hole& hole, const Pose& pose, const Arm& arm = {});
float foldOf(const Reach& r, const Pose& pose);
V standOf(const Reach& r);
struct Sight { float middle = 180, close = 9, bend = 0, low = 0; V at; };
Sight sightOf(V eye, V ahead, V shoulder, V elbow, V wrist, V thing);
float chestAway(const moves::Body& body, V eye, V ahead);
float seenThrough(const Hole& hole, V eye, V wrist, V tip);
float settle(const Hole& hole, Reach& r);
float pacing(Reach& r, const Arm& arm = {});
float gripDepth(const Hole& hole, float leaf);

Beat beatAt(float share);

enum class Kind { None, Reach, Lock, Ram, Kick, Pull, Pry, Grab, Rummage, Smash, Grind, Snip, Crack, Open, Scoop, Till, Unlatch, Drag, Climb, Sow, Water, Harvest, Bench, Tug, Lift, Fetch, Coins, Count };
struct Job {
    Kind kind = Kind::None;
    int style = 0;
    V at;
    float yaw = 0, seconds = 3, floor = -1;
    Reach reach;
    bool own = false;
    float handX = 0, handY = 0, tilt = 0, press = 0, spin = 0, kick = 0, dial = 0;
};
int stylesOf(Kind kind);
int nextStyle(Kind kind, int before, uint32_t roll);
struct Blow { float at = 1; bool last = false; };
std::vector<Blow> blows(const Job& job);
Figure figureOf(const Job& job, float share, float time, const Beat& beat);
Figure standing();
Figure arriving(const Figure& from, const Job& job, const Figure& to, float time);
float arrival(const Job& job, float from = 1);
inline float stepping(float time) { return use::ramp(time, 0, 0.4f); }
use::Place rootOf(const Job& job);
V eyeOf(const Figure& f);
V standingEye();
float gapOf(Kind kind, int style = 0);
bool armIn(Kind kind);
bool deepIn(Kind kind);
bool placedIn(Kind kind);
struct Tools { bool shown = false; int kind[2] = {-1, -1}; };
Tools toolsOf(Kind kind);
use::Place toolIn(int kind);
V tipOf(int kind);
enum Tool { Pick, Tension, Bar, Grinder, CutRight, CutLeft, Can, ToolCount };
float cutting(const Job& job, float share);
V cutAt(const Job& job, float share, float time);
enum Grasp { Loose, PinchRight, PinchLeft, CrowRight, CrowLeft, GrinderRight, GrinderLeft, CutterRight, CutterLeft, OnDial, OnHandle, OnCash, OnGold, OnCase, OnWatch, OnBag, OnNotes, OnCoins, OnRim, OnCloth, OnWheel, OnCan, OnStem, OnJar, GraspCount };
hands::Fingers fingersFor(const hands::Skin& skin, int grasp);
enum Prize { Cash, Gold, Case, Watch, PrizeCount };
struct Shelf { Prize kind; V at; float turn; };
constexpr int shelfCount = 6;
extern const Shelf shelf[shelfCount];
constexpr float shelfHigh = 0.5f, shelfFront = 0.25f, scoopEach = 1.4f, scoopLead = 0.35f, scoopTime = scoopLead + shelfCount * scoopEach + 0.25f;
struct Item { use::Place place; bool held = false, gone = false; };
Item itemAt(const Job& job, float share, int n);
V bagAt(const Job& job);
struct Slot { bool coins; V at; };
constexpr int tillCount = 7;
extern const Slot slots[tillCount];
constexpr float tillHigh = 0.05f, tillFront = 0.2f, drawerFront = 0.205f, drawerLong = 0.27f, tillEach = 0.86f, tillLead = 0.85f, tillTime = tillLead + tillCount * tillEach + 0.2f;
float drawerAt(float seconds);
Item tillItemAt(const Job& job, float share, int n);
struct Swung { float handle = 0, door = 0; };
Swung swungAt(float seconds);
constexpr float openTime = 1.7f, doorWide = 105;
constexpr float unlatchTime = 0.95f, unlatchPull = 0.32f, doorRate = 1.5f, doorAngle = 64, dragTime = 1.9f, dragPull = 0.82f, climbTime = 1.9f;
constexpr float sowTime = 2.7f, sowDone = 1.9f, waterTime = 3.2f, waterFrom = 0.7f, waterTo = 2.6f, harvestTime = 2.9f, harvestDone = 2.1f, benchTime = 3.2f, benchDone = 2.5f;
constexpr float liftTime = 1.5f, fetchTime = 1.7f, fetchGrab = 0.56f, fetchGone = 1.42f, lowBelow = 0.66f;
V lipAt(const Job& job, float open, float side = 1);
Item fetchAt(const Job& job, float seconds);
enum CoinStyle { Jar, Box, CoinDrawer, CoinStyles };
constexpr int scoops = 3;
constexpr float jarTime = 5.4f, boxTime = 5.0f, drawerTime = 5.0f, pourFrom = 2.95f, pourTo = 4.15f, scoopFrom = 0.95f, scoopLong = 1.12f, pullFrom = 0.3f, pullTo = 0.72f, pullLong = 0.17f;
float coinTime(int style);
struct Coins { use::Place body, lid, pouch, handful; float turn = 0, out = 0, left = 1, pour = 0; bool pouched = false, full = false; };
Coins coinsAt(const Job& job, float seconds);
int scoopAt(float seconds);
V handleAt(const Job& job, float seconds);
V gripAt(const Job& job, float seconds);
V seatAt(const Job& job);
float pouring(float seconds);
V roseAt(const Figure& f);
float gazeOf(Kind kind);
V focusOf(const Job& job);
float shakeOf(const Job& job, float share);
float lateShare(const Job& job, float seconds);
std::string pack(const Job& job);
bool unpack(const std::string& text, Job& job);

struct Run {
    static constexpr float back = 0.4f, approach = 0.12f;
    Job job;
    float share = 0, time = 0;
    Beat beat;
    Figure from, last;
    float idle = 9;
    bool on = false, retreat = false, done = false, rested = false;
    void begin(const Job& next);
    void step(float held, bool holding, bool danger, float dt);
    void stop();
    void rest(float dt) { idle += dt, rested = true; }
    use::Place root(V feet) const;
    Figure figure() const { return arriving(from, job, figureOf(job, share, time, beat), time); }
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
