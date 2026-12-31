#pragma once
#include "gunpose_data.hpp"
#include <algorithm>
#include <span>

namespace gunpose {
using feel::Pose;

enum Spot { Rest, Away, Mag, Handle, Port, PortIn, Near, Crane, Pouch };
struct Step { float t; Spot spot; };
struct Beat { float t, value; };
struct Move { Spot from = Rest, to = Rest; float mix = 0; };

inline Move stepAt(std::span<const Step> steps, float t) {
    if (steps.empty()) return {};
    if (t <= steps[0].t) return {steps[0].spot, steps[0].spot, 0};
    for (size_t i = 1; i < steps.size(); i++)
        if (t < steps[i].t) return {steps[i - 1].spot, steps[i].spot, feel::smooth((t - steps[i - 1].t) / (steps[i].t - steps[i - 1].t))};
    return {steps.back().spot, steps.back().spot, 0};
}
inline float beatAt(std::span<const Beat> beats, float t) {
    if (beats.empty()) return 0;
    if (t <= beats[0].t) return beats[0].value;
    for (size_t i = 1; i < beats.size(); i++)
        if (t < beats[i].t) return beats[i - 1].value + (beats[i].value - beats[i - 1].value) * feel::smooth((t - beats[i - 1].t) / (beats[i].t - beats[i - 1].t));
    return beats.back().value;
}

struct Target { float t; Pose pose; };
struct Look {
    float length = 3, speed = 9;
    std::span<const Target> poses = {}, knocks = {};
    std::span<const Step> left = {}, right = {};
    std::span<const Beat> work = {}, magazine = {}, view = {}, hinge = {}, flip = {}, spin = {};
};

inline float springy(float t, float speed) {
    if (t <= 0) return 0;
    constexpr float damping = 0.7f, side = 0.71414f;
    float u = speed * t;
    return 1 - std::exp(-damping * u) * (std::cos(side * u) + damping / side * std::sin(side * u));
}
inline float knock(float t) { return t <= 0 ? 0 : std::exp(-9 * t) * std::sin(24 * t) * 1.7f; }

inline Pose wander(float t) {
    return {{0.0005f * std::sin(1.7f * t), 0.0006f * std::sin(2.3f * t + 0.8f), 0.0003f * std::sin(1.3f * t)},
            {1.4f * std::sin(1.85f * t + 0.4f), 2.4f * std::sin(1.25f * t), 2.1f * std::sin(1.55f * t + 1)}};
}

inline Pose posed(const Look& look, float t) {
    Pose now, last;
    for (auto& k : look.poses) {
        Pose change = k.pose + last * -1;
        now.move = now.move + change.move * springy(t - k.t, look.speed * 1.12f);
        now.turn = now.turn + change.turn * springy(t - k.t, look.speed);
        last = k.pose;
    }
    for (auto& k : look.knocks) now = now + k.pose * knock(t - k.t);
    now = now + wander(t) * feel::smooth(t / 0.5f);
    return now * (1 - feel::smooth((t - look.length + 0.4f) / 0.4f));
}

namespace looks {
inline constexpr Target pistolPose[] = {
    {0, {{-0.016f, 0.016f, -0.010f}, {-14, -46, -20}}}, {1.0f, {{-0.017f, 0.015f, -0.008f}, {-12, -26, 52}}},
    {2.15f, {{-0.015f, 0.020f, -0.004f}, {-26, -26, -18}}}, {3.0f, {{-0.015f, 0.022f, -0.004f}, {-29, -31, -22}}}, {4.05f, {}},
};
inline constexpr Target pistolKnock[] = {{2.0f, {{0, 0, 0.0012f}, {2.6f, 0, -1}}}, {3.78f, {{0, 0.0018f, 0}, {-3.2f, 0, 1}}}};
inline constexpr Step pistolLeft[] = {{0.04f, Rest}, {0.42f, Away}, {0.75f, Away}, {1.25f, Handle}, {2.0f, Handle}, {2.45f, Mag}, {3.85f, Mag}, {4.35f, Rest}};
inline constexpr Beat pistolRack[] = {{1.35f, 0}, {1.55f, 0.42f}, {1.93f, 0.4f}, {2.0f, 0}};
inline constexpr Beat pistolMag[] = {{2.55f, 0}, {2.62f, 0.12f}, {2.9f, 1}, {3.5f, 1}, {3.72f, 0.12f}, {3.78f, 0}};
inline constexpr Beat pistolView[] = {{2.85f, 0}, {3.1f, 1}, {3.3f, 1}, {3.52f, 0}};
inline constexpr Look pistol{.length = 4.95f, .speed = 7.8f, .poses = pistolPose, .knocks = pistolKnock, .left = pistolLeft, .work = pistolRack, .magazine = pistolMag, .view = pistolView};

inline constexpr Step tapLeft[] = {{0.04f, Rest}, {0.42f, Away}, {0.75f, Away}, {1.25f, Handle}, {2.0f, Handle}, {2.45f, Mag}, {2.95f, Mag}, {3.4f, Rest}};
inline constexpr Target tapPose[] = {
    {0, {{-0.016f, 0.016f, -0.010f}, {-14, -46, -20}}}, {1.0f, {{-0.017f, 0.015f, -0.008f}, {-12, -26, 52}}},
    {2.15f, {{-0.015f, 0.018f, -0.006f}, {-22, -24, -18}}}, {3.05f, {}},
};
inline constexpr Target tapKnock[] = {{2.0f, {{0, 0, 0.0012f}, {2.6f, 0, -1}}}, {2.62f, {{0, 0.002f, 0}, {-3.4f, 0, 1}}}};
inline constexpr Look pistolTap{.length = 3.95f, .speed = 7.6f, .poses = tapPose, .knocks = tapKnock, .left = tapLeft, .work = pistolRack};

inline constexpr Target handSides[] = {
    {0, {{-0.016f, 0.016f, -0.010f}, {-10, -28, 60}}}, {1.15f, {{-0.016f, 0.017f, -0.010f}, {-20, -48, -26}}}, {2.2f, {{-0.013f, 0.013f, -0.004f}, {-34, -12, -6}}}, {2.8f, {}},
};
inline constexpr Step handLeft[] = {{0.04f, Rest}, {0.45f, Away}, {2.65f, Away}, {3.2f, Rest}};
inline constexpr Look handgunSides{.length = 3.9f, .speed = 6.4f, .poses = handSides, .left = handLeft};

inline constexpr Target wheelPose[] = {
    {0, {{-0.018f, 0.020f, -0.012f}, {-26, 10, -6}}}, {0.95f, {{-0.019f, 0.022f, -0.014f}, {-34, 12, -10}}}, {2.25f, {{-0.015f, 0.016f, -0.006f}, {-14, -28, -16}}}, {3.05f, {}},
};
inline constexpr Target wheelKnock[] = {{0.72f, {{-0.0008f, 0, 0}, {0, -1.5f, 2.4f}}}, {2.42f, {{0.0014f, 0, 0}, {0, 2.5f, -4}}}};
inline constexpr Step wheelLeft[] = {{0, Rest}, {0.4f, Crane}, {2.55f, Crane}, {3.0f, Rest}};
inline constexpr Beat wheelFlip[] = {{0.5f, 0}, {0.74f, 1}, {2.22f, 1}, {2.42f, 0}};
inline constexpr Beat wheelSpin[] = {{0.95f, 0}, {2.15f, 720}};
inline constexpr Look wheel{.length = 3.95f, .speed = 7.8f, .poses = wheelPose, .knocks = wheelKnock, .left = wheelLeft, .flip = wheelFlip, .spin = wheelSpin};

inline constexpr Target shortPose[] = {
    {0, {{-0.011f, 0.009f, 0.003f}, {-10, -34, -18}}}, {0.95f, {{-0.012f, 0.014f, 0.006f}, {-20, -26, -20}}}, {2.35f, {{-0.014f, 0.013f, 0.002f}, {-10, -20, 48}}}, {3.5f, {}},
};
inline constexpr Target shortKnock[] = {{2.12f, {{0, 0.0018f, 0}, {-3, 0, 1}}}, {3.3f, {{0, 0, 0.0014f}, {2.4f, 0, -1}}}};
inline constexpr Step shortLeft[] = {{0.04f, Rest}, {0.42f, Away}, {0.72f, Away}, {1.2f, Mag}, {2.2f, Mag}, {2.68f, Handle}, {3.3f, Handle}, {3.75f, Rest}};
inline constexpr Beat shortMag[] = {{1.25f, 0}, {1.32f, 0.1f}, {1.58f, 1}, {1.86f, 1}, {2.06f, 0.1f}, {2.12f, 0}};
inline constexpr Beat shortView[] = {{1.5f, 0}, {1.68f, 0.7f}, {1.76f, 0.7f}, {1.9f, 0}};
inline constexpr Beat shortRack[] = {{2.78f, 0}, {2.98f, 0.7f}, {3.22f, 0.7f}, {3.3f, 0}};
inline constexpr Look brief{.length = 4.5f, .speed = 7.2f, .poses = shortPose, .knocks = shortKnock, .left = shortLeft, .work = shortRack, .magazine = shortMag, .view = shortView};

inline constexpr Target rearPose[] = {
    {0, {{-0.011f, 0.009f, 0.003f}, {-10, -34, -18}}}, {0.9f, {{-0.014f, 0.028f, 0.012f}, {10, -30, -28}}}, {2.35f, {{-0.010f, 0.009f, 0.005f}, {-10, -30, -16}}}, {3.5f, {}},
};
inline constexpr Beat rearMag[] = {{1.25f, 0}, {1.32f, 0.06f}, {1.58f, 0.36f}, {1.86f, 0.36f}, {2.06f, 0.06f}, {2.12f, 0}};
inline constexpr Step rearLeft[] = {{0.8f, Rest}, {1.2f, Mag}, {2.2f, Mag}, {2.68f, Handle}, {3.3f, Handle}, {3.75f, Rest}};
inline constexpr Look rear{.length = 4.5f, .speed = 6.8f, .poses = rearPose, .knocks = shortKnock, .left = rearLeft, .work = shortRack, .magazine = rearMag};

inline constexpr Target riflePose[] = {
    {0, {{-0.010f, 0.007f, 0.004f}, {-10, -32, -20}}}, {1.0f, {{-0.011f, 0.011f, 0.006f}, {-16, -26, -24}}}, {2.45f, {{-0.012f, 0.010f, 0.006f}, {-9, -12, 46}}}, {3.65f, {}},
};
inline constexpr Target rifleKnock[] = {{2.24f, {{0, 0.0018f, 0}, {-2.6f, 0, 1}}}, {3.46f, {{0, 0, 0.0014f}, {2, 0, -1.4f}}}};
inline constexpr Step rifleLeft[] = {{0.85f, Rest}, {1.3f, Mag}, {2.3f, Mag}, {2.75f, Rest}};
inline constexpr Step rifleRight[] = {{2.7f, Rest}, {3.0f, Handle}, {3.46f, Handle}, {3.85f, Rest}};
inline constexpr Beat rifleMag[] = {{1.36f, 0}, {1.44f, 0.1f}, {1.72f, 0.75f}, {1.96f, 0.75f}, {2.18f, 0.1f}, {2.24f, 0}};
inline constexpr Beat rifleView[] = {{1.62f, 0}, {1.8f, 0.7f}, {1.88f, 0.7f}, {2.02f, 0}};
inline constexpr Beat rifleBolt[] = {{3.04f, 0}, {3.2f, 0.7f}, {3.38f, 0.7f}, {3.46f, 0}};
inline constexpr Look rifle{.length = 4.75f, .speed = 6.4f, .poses = riflePose, .knocks = rifleKnock, .left = rifleLeft, .right = rifleRight, .work = rifleBolt, .magazine = rifleMag, .view = rifleView};

inline constexpr Beat beltMag[] = {{1.4f, 0}, {1.7f, 0.22f}, {2.0f, 0.22f}, {2.24f, 0}};
inline constexpr Look belt{.length = 5.05f, .speed = 5.4f, .poses = riflePose, .knocks = rifleKnock, .left = rifleLeft, .right = rifleRight, .work = rifleBolt, .magazine = beltMag};

inline constexpr Target scopePose[] = {
    {0, {{-0.012f, 0.010f, 0.005f}, {-8, -10, 42}}}, {2.4f, {{-0.012f, 0.004f, 0.006f}, {-4, -30, -20}}}, {3.4f, {{-0.012f, 0.005f, 0.006f}, {-6, -36, -30}}}, {4.1f, {}},
};
inline constexpr Target scopeKnock[] = {{1.0f, {{0, 0, -0.0012f}, {-1.6f, 0, 1}}}, {1.98f, {{0, 0, 0.0014f}, {1.8f, 0, -1.6f}}}};
inline constexpr Step scopeRight[] = {{0.25f, Rest}, {0.68f, Handle}, {2.02f, Handle}, {2.45f, Rest}};
inline constexpr Beat scopeBolt[] = {{0.74f, 0}, {1.0f, 1}, {1.7f, 1}, {1.98f, 0}};
inline constexpr Look scope{.length = 5.1f, .speed = 6, .poses = scopePose, .knocks = scopeKnock, .right = scopeRight, .work = scopeBolt};

inline constexpr Target pumpPose[] = {
    {0, {{-0.012f, 0.010f, 0.005f}, {-9, -12, 50}}}, {1.7f, {{-0.011f, 0.012f, 0.006f}, {-14, -22, -62}}}, {2.75f, {}},
};
inline constexpr Target pumpKnock[] = {{0.86f, {{0, 0, -0.0014f}, {-1.8f, 0, 1}}}, {1.52f, {{0, 0, 0.0016f}, {2, 0, -1.4f}}}};
inline constexpr Beat pumpWork[] = {{0.6f, 0}, {0.86f, 0.62f}, {1.36f, 0.62f}, {1.52f, 0}};
inline constexpr Look pump{.length = 3.8f, .speed = 7.5f, .poses = pumpPose, .knocks = pumpKnock, .work = pumpWork};

inline constexpr Target breakPose[] = {
    {0, {{-0.011f, 0.010f, 0.005f}, {4, 8, 10}}}, {0.95f, {{-0.012f, 0.012f, 0.005f}, {10, 10, 14}}}, {1.65f, {{-0.010f, 0.008f, 0.005f}, {-6, -24, -24}}}, {2.7f, {}},
};
inline constexpr Target breakKnock[] = {{0.68f, {{0, -0.001f, 0}, {2.4f, 0, 0}}}, {1.78f, {{0, 0.0016f, 0}, {-3.4f, 0, 1}}}};
inline constexpr Beat breakHinge[] = {{0.38f, 0}, {0.7f, 1}, {1.55f, 1}, {1.78f, 0}};
inline constexpr Look breaking{.length = 3.75f, .speed = 7.5f, .poses = breakPose, .knocks = breakKnock, .hinge = breakHinge};

inline constexpr Target leverPose[] = {
    {0, {{-0.012f, 0.010f, 0.005f}, {-9, -12, 48}}}, {1.6f, {{-0.010f, 0.007f, 0.005f}, {-10, -32, -22}}}, {2.65f, {}},
};
inline constexpr Target leverKnock[] = {{0.72f, {{0, 0, -0.0012f}, {-1.6f, 0, 1}}}, {1.5f, {{0, 0, 0.0014f}, {2, 0, -1.4f}}}};
inline constexpr Beat leverWork[] = {{0.42f, 0}, {0.74f, 1}, {1.24f, 1}, {1.5f, 0}};
inline constexpr Look levering{.length = 3.7f, .speed = 7.5f, .poses = leverPose, .knocks = leverKnock, .work = leverWork};

inline constexpr Target longSides[] = {
    {0, {{-0.010f, 0.007f, 0.005f}, {-12, -38, -24}}}, {1.2f, {{-0.013f, 0.012f, 0.005f}, {-10, -20, 58}}}, {2.4f, {}},
};
inline constexpr Look sides{.length = 3.5f, .speed = 6.2f, .poses = longSides};
inline constexpr Look slowSides{.length = 3.9f, .speed = 5.4f, .poses = longSides};
}

inline const Look& lookOf(const Hold& h, int variant) {
    bool heavy = !strcmp(h.id, "leet_lmg");
    if (variant || !h.known) return h.stance == Handgun ? looks::handgunSides : heavy ? looks::slowSides : looks::sides;
    if (h.feed == Cylinder) return looks::wheel;
    if (h.feed == Break) return looks::breaking;
    if (h.work == PumpSlide) return looks::pump;
    if (h.work == LeverRight) return looks::levering;
    if (h.work == BoltRight) return h.cycle > 0 ? looks::scope : heavy ? looks::belt : looks::rifle;
    if (h.stance == Short) return h.magTop.z < h.gripTop.z ? looks::rear : looks::brief;
    return h.sealed ? looks::pistolTap : looks::pistol;
}
}
