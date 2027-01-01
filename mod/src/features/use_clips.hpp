#pragma once
#include "substances.hpp"
#include "use_pose.hpp"

namespace use {
enum Model { Joint, Ember, Lighter, Flame, Mirror, Powder, Straw, Blotter, Pill, Mushroom, Gummy, Brownie, Bottle, BottleCap, Can, CanTab, Tumbler, WineGlass, ShotGlass, Liquor, Pen, Vaporiser, GlassPipe, Fog, Led, Roll, Wrap, Strip, Slats, Straps, PillBottle, KitBox, Heap, Bag, Grains, Card, SecondLine, Bong, Stem, Column, Bubbles, Froth, Injector, InjectorCap, Heap1, Heap2, Heap3, Heap4, Dust, Crumbs, ModelCount };
enum Sound { SoundLighter, SoundBurn, SoundCut, SoundSnort, SoundEat, SoundOpen, SoundSlurp, SoundCough, SoundSigh, SoundBubble, SoundCount };
constexpr float viewSize = 0.25f, usualTangent = 0.8391f;
V mouthFor(float tangent);

struct Prop {
    Model model = Joint;
    Place place;
    V stretch{1, 1, 1};
};
struct Liquid {
    bool shown = false;
    Model vessel = Tumbler;
    Place place;
    float level = 0;
    V up{0, 1, 0};
};
struct Scene {
    bool shown[2] = {false, false};
    Grip grip[2];
    V elbow[2];
    static constexpr int most = 10;
    Prop props[most];
    int count = 0;
    Liquid liquid;
    V view;
    V tip, mouth, end;
    float wisp = 0, exhale = 0, flame = 0, glow = 0, raise = 0;
    void add(Model model, Place place, V stretch = {1, 1, 1}) { if (count < most) props[count++] = {model, place, stretch}; }
};
struct Cue { float at; Sound sound; };
struct Clip {
    float length = 0, hit = 0;
    Cue cues[8] = {};
    int cueCount = 0;
    float ready = 0;
    bool steady = false;
};
struct Look {
    substances::Way way = substances::Way::Joint;
    Model model = Joint;
    float full = 1, left = 0;
    V tint{0.75f, 0.42f, 0.08f};
    V mouth = mouthFor(usualTangent);
    std::string tray = "scrap";
    int style = 0;
};
constexpr int looks = 3;

enum class Taste { Beer, Wine, Spirit };
struct Swig {
    Taste taste = Taste::Beer;
    bool sealed = false;
    int gulps = 0;
    float abv = 0, burn = 0, level = 1;
    float taken = 0, raise = 0, gulp = 0, after = -1, leave = 0;
};

Look lookFor(const substances::Dose& dose);
bool supported(substances::Way way);
Clip clipFor(const Look& look);
Scene sceneAt(const Look& look, float t);
Scene swigAt(const Look& look, const Swig& swig);
int coughsOf(float burn);
inline float coughAt(int index) { return 0.55f + 0.5f * index; }
void lower(Scene& scene, float amount);

constexpr int liquidColumns = 28, liquidRows = 10;
constexpr int liquidVertices = liquidColumns * (liquidRows + 1) + 1;
void liquidShape(const Liquid& liquid, V* vertices);
void liquidTriangles(int* indices);
constexpr int liquidIndices = liquidColumns * liquidRows * 6 + liquidColumns * 3;
}
