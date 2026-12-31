#pragma once
#include "substances.hpp"
#include "use_pose.hpp"

namespace use {
enum Model { Joint, Ember, Lighter, Flame, Mirror, Powder, Straw, Blotter, Pill, Mushroom, Gummy, Brownie, Bottle, BottleCap, Can, CanTab, Tumbler, WineGlass, ShotGlass, Liquor, Pen, Vaporiser, GlassPipe, Fog, Led, ModelCount };
enum Sound { SoundLighter, SoundBurn, SoundCut, SoundSnort, SoundEat, SoundOpen, SoundSlurp, SoundCount };
constexpr float viewSize = 0.25f;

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
    Prop props[8];
    int count = 0;
    Liquid liquid;
    V view;
    V tip, mouth;
    float wisp = 0, exhale = 0, flame = 0, glow = 0;
    void add(Model model, Place place, V stretch = {1, 1, 1}) { if (count < 8) props[count++] = {model, place, stretch}; }
};
struct Cue { float at; Sound sound; };
struct Clip {
    float length = 0, hit = 0;
    Cue cues[4] = {};
    int cueCount = 0;
};
struct Look {
    substances::Way way = substances::Way::Joint;
    Model model = Joint;
    float full = 1, left = 0;
    V tint{0.75f, 0.42f, 0.08f};
};

Look lookFor(const substances::Dose& dose);
bool supported(substances::Way way);
Clip clipFor(const Look& look);
Scene sceneAt(const Look& look, float t);
void lower(Scene& scene, float amount);

constexpr int liquidColumns = 28, liquidRows = 10;
constexpr int liquidVertices = liquidColumns * (liquidRows + 1) + 1;
void liquidShape(const Liquid& liquid, V* vertices);
void liquidTriangles(int* indices);
constexpr int liquidIndices = liquidColumns * liquidRows * 6 + liquidColumns * 3;
}
