#pragma once
#include <array>
#include <cmath>

namespace showroom {
struct Stand { float x, y, z, yaw; bool large; };
constexpr int standCount = 5;
constexpr std::array<Stand, standCount> stands = {{
    {24.3f, 0.1f, -38.3f, 60, false},
    {4.7f, 0.1f, -40.05f, -120, false},
    {6.15f, 0.1f, -42.56f, -120, false},
    {10.05f, 0.1f, -49.31f, -120, false},
    {41.5f, 0.1f, -38.3f, -71, true},
}};
constexpr std::array<const char*, 12> regular = {"leet_hyper", "leet_tuner", "leet_muscle", "leet_compact", "leet_racer", "leet_apex", "leet_saloon", "leet_vintage", "leet_grand", "leet_coupe", "leet_pipit", "leet_tourer"};
constexpr std::array<const char*, 3> wide = {"leet_castle", "leet_trail", "leet_hauler"};
constexpr float paints[][3] = {{0.80f, 0.20f, 0.04f}, {0.86f, 0.87f, 0.88f}, {0.10f, 0.12f, 0.14f}, {0.62f, 0.05f, 0.06f}, {0.06f, 0.30f, 0.62f}, {0.10f, 0.28f, 0.20f}, {0.78f, 0.62f, 0.18f}, {0.45f, 0.47f, 0.50f}};
constexpr int paintCount = sizeof paints / sizeof *paints;

inline const char* carAt(int stand, int day) {
    day = day < 0 ? 0 : day;
    if (stands[stand].large) return wide[day % wide.size()];
    return regular[(day * 4 + stand) % regular.size()];
}
inline const float* paintAt(int stand, int day) { return paints[((day < 0 ? 0 : day) * 3 + stand * 5) % paintCount]; }
inline int levelAt(float away) { return away < 14 ? 0 : away < 40 ? 1 : 2; }
inline bool visible(int level, int now) { return level < 0 || level == now || (level == 3 && now > 0); }
inline float distance(float x, float z) { return std::hypot(x - 22.8f, z + 38.6f); }
}
