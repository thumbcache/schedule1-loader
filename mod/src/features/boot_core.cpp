#include "boot_core.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace boot {
const std::vector<Lid> lids = {
    {"shitbox", Hang::Up, {-0.78f, 0.26f, -1.957f}, {0.78f, 0.37f, -1.258f}, {0, 0.368f, -1.258f}, 0.78f, 62, "TrunkLid", nullptr, {0, -0.045f, -1.65f}, {0.62f, 0.28f, 0.2f}},
    {"veeper", Hang::Twin, {-0.762f, 0.122f, -2.5f}, {0.762f, 1.346f, -2.35f}, {-0.762f, 0.617f, -2.431f}, 0.762f, 100, "Door", "Door.001", {0, 0.128f, -2.16f}, {0.62f, 0.7f, 0.2f}},
    {"bruiser", Hang::Down, {-0.75f, -0.008f, -2.42f}, {0.75f, 0.412f, -2.27f}, {0, -0.008f, -2.326f}, 0.75f, 84, "Tailgate", nullptr, {0, -0.011f, -1.98f}, {0.62f, 0.55f, 0.29f}},
    {"dinkler", Hang::Down, {-0.847f, 0.063f, -2.87f}, {0.847f, 0.665f, -2.74f}, {0, 0.063f, -2.792f}, 0.847f, 88, "Trunk", nullptr, {0, 0.09f, -2.38f}, {0.68f, 0.55f, 0.34f}},
    {"hounddog", Hang::Up, {-0.537f, 0.033f, -2.372f}, {0.537f, 0.47f, -1.929f}, {0, 0.458f, -1.929f}, 0.537f, 62, "Trunk", nullptr, {0, 0.045f, -2.1f}, {0.44f, 0.3f, 0.2f}},
    {"cheetah", Hang::Up, {-0.625f, 0.066f, -2.37f}, {0.625f, 0.39f, -1.925f}, {0, 0.377f, -1.925f}, 0.625f, 66, "Trunk", nullptr, {0, 0.088f, -2.06f}, {0.5f, 0.24f, 0.19f}},
    {"hotbox", Hang::Right, {-0.607f, 0.025f, -2.541f}, {0.607f, 1.298f, -2.022f}, {0.6f, 0.484f, -2.212f}, 0.607f, 98, "Trunk", nullptr, {0, 0.008f, -1.88f}, {0.5f, 0.7f, 0.3f}},
    {"leet_apex", Hang::Up, {-0.55f, -0.12f, -3}, {0.55f, 0.6f, -1.0f}, {}, 0.5f, 58, nullptr, nullptr, {0, -0.3f, 0}, {}},
    {"leet_castle", Hang::Up, {-0.72f, -0.15f, -3}, {0.72f, 1.2f, -1.7f}, {}, 0.5f, 72, nullptr, nullptr, {0, -0.2f, 0}, {}},
    {"leet_compact", Hang::Up, {-0.62f, -0.02f, -3}, {0.62f, 1.0f, -1.0f}, {}, 0.45f, 72, nullptr, nullptr, {0, -0.1f, 0}, {}},
    {"leet_coupe", Hang::Up, {-0.6f, 0.05f, -3}, {0.6f, 0.8f, -0.95f}, {}, 0.55f, 58, nullptr, nullptr, {0, -0.2f, 0}, {}},
    {"leet_grand", Hang::Up, {-0.62f, 0.12f, -3}, {0.62f, 0.9f, -0.95f}, {}, 0.5f, 58, nullptr, nullptr, {0, -0.13f, 0}, {}},
    {"leet_hauler", Hang::Down, {-0.82f, -0.08f, -3}, {0.82f, 0.52f, -2.48f}, {}, 0.82f, 88, nullptr, nullptr, {0, 0.05f, 0}, {}},
    {"leet_hyper", Hang::Up, {-0.58f, 0.02f, -3}, {0.58f, 0.8f, -1.05f}, {}, 0.52f, 58, nullptr, nullptr, {0, -0.23f, 0}, {}},
    {"leet_muscle", Hang::Up, {-0.6f, 0.08f, -3}, {0.6f, 0.7f, -1.65f}, {}, 0.58f, 62, nullptr, nullptr, {0, -0.17f, 0}, {}},
    {"leet_pipit", Hang::Up, {-0.6f, -0.15f, -3}, {0.6f, 1.1f, -1.28f}, {}, 0.42f, 72, nullptr, nullptr, {0, -0.2f, 0}, {}},
    {"leet_racer", Hang::Up, {-0.6f, 0.05f, -3}, {0.6f, 0.9f, -1.0f}, {}, 0.5f, 58, nullptr, nullptr, {0, -0.2f, 0}, {}},
    {"leet_saloon", Hang::Up, {-0.6f, 0.1f, -3}, {0.6f, 0.7f, -1.5f}, {}, 0.56f, 62, nullptr, nullptr, {0, -0.15f, 0}, {}},
    {"leet_tourer", Hang::Up, {-0.5f, 0.08f, -3}, {0.5f, 0.7f, -1.83f}, {}, 0.46f, 62, nullptr, nullptr, {0, -0.17f, 0}, {}},
    {"leet_trail", Hang::Right, {-0.62f, -0.2f, -3}, {0.62f, 1.05f, -1.85f}, {}, 0.56f, 95, nullptr, nullptr, {0, -0.2f, 0}, {}},
    {"leet_tuner", Hang::Up, {-0.6f, 0.12f, -3}, {0.6f, 0.9f, -1.5f}, {}, 0.56f, 62, nullptr, nullptr, {0, -0.13f, 0}, {}},
    {"leet_vintage", Hang::Up, {-0.42f, -0.1f, -3}, {0.42f, 0.42f, -1.3f}, {}, 0.38f, 80, nullptr, nullptr, {0, -0.15f, 0}, {}},
};

const Lid* lidOf(const std::string& code) {
    for (auto& l : lids)
        if (code.rfind(l.code, 0) == 0) return &l;
    return nullptr;
}

use::Q turned(const Lid& l, float open, bool twin) {
    float a = l.wide * open;
    switch (l.hang) {
    case Hang::Up: return use::around({1, 0, 0}, a);
    case Hang::Down: return use::around({1, 0, 0}, -a);
    case Hang::Right: return use::around({0, 1, 0}, -a);
    case Hang::Left: return use::around({0, 1, 0}, a);
    case Hang::Twin: return use::around({0, 1, 0}, twin ? -a : a);
    }
    return {};
}

V edgeOf(const Lid& l, V pivot) {
    switch (l.hang) {
    case Hang::Up: return {0.12f, l.low.y + 0.02f, l.low.z};
    case Hang::Down: return {0.12f, l.high.y, l.low.z + 0.05f};
    case Hang::Right: return {l.low.x + 0.06f, std::clamp(pivot.y, l.low.y + 0.3f, l.high.y - 0.3f), pivot.z + 0.01f};
    default: return {-0.05f, std::min(pivot.y + 0.1f, l.high.y - 0.2f), l.low.z + 0.03f};
    }
}

V gripAt(const Lid& l, V pivot, float open) { return pivot + use::turn(turned(l, open), edgeOf(l, pivot) - pivot); }

Lid fitted(const Lid& lid, const Carved& made) {
    Lid now = lid;
    now.pivot = made.pivot, now.floor = made.floor, now.room = made.room, now.low.z = made.rear;
    return now;
}

static uint32_t stir(int seed, int n) {
    uint32_t h = 2166136261u;
    for (uint32_t v : {(uint32_t)seed, (uint32_t)n})
        for (int i = 0; i < 4; i++) h = (h ^ (v >> i * 8 & 255)) * 16777619u;
    h ^= h >> 15, h *= 2246822519u;
    return h ^ h >> 13;
}
bool bare(int seed) { return stir(seed, 90) % 4 == 0; }

struct Thing { const char* model; float wide, deep, high; };
static const Thing junk[] = {{"boot_spare", 0.276f, 0.276f, 0.152f}, {"boot_tools", 0.205f, 0.105f, 0.24f}, {"boot_blanket", 0.2f, 0.15f, 0.08f}, {"boot_leads", 0.16f, 0.11f, 0.082f}, {"boot_carton", 0.172f, 0.136f, 0.245f}, {"boot_oil", 0.055f, 0.036f, 0.23f}};

std::vector<Laid> trunk(int seed, const Lid& l, Load load) {
    std::vector<Laid> out;
    if (load == Load::Junk && bare(seed)) return out;
    float wide = l.room.x, tall = l.room.y - 0.02f, deep = l.room.z;
    bool spare = wide > 0.42f && deep > 0.17f && tall > 0.16f;
    float left = -wide;
    V mid = l.floor;
    auto place = [&](const Thing& t, float turn, bool prize) {
        float half = t.wide;
        if (left + half * 2 > wide + 0.01f) return false;
        out.push_back({t.model, {left + half, mid.y, mid.z}, turn, t.high, prize}), left += half * 2 + 0.03f;
        return true;
    };
    std::vector<Thing> order;
    for (int i = 0; i < 6; i++) order.push_back(junk[i]);
    for (int i = 5; i > 0; i--) std::swap(order[(size_t)i], order[stir(seed, i) % (uint32_t)(i + 1)]);
    std::erase_if(order, [&](const Thing& t) { return t.high > tall || t.deep > deep + 0.01f || (!spare && t.wide > 0.25f); });
    Thing prize = load == Load::Cash ? Thing{"prize_cash", 0.11f, 0.08f, 0.06f} : Thing{"prize_case", 0.14f, 0.1f, 0.09f};
    int slot = load == Load::Junk ? -1 : 1, n = 0;
    for (auto& t : order) {
        if (n++ == slot) place(prize, 8, true);
        float need = t.wide * 2 + (slot >= n ? prize.wide * 2 + 0.06f : 0);
        if (left + need > wide + 0.01f) continue;
        place(t, (float)(int)(stir(seed, 20 + n) % 17) - 8, false);
    }
    if (load != Load::Junk && std::none_of(out.begin(), out.end(), [](auto& o) { return o.prize; })) place(prize, 8, true);
    float shift = (wide - (left - 0.03f)) / 2;
    for (auto& o : out) {
        o.at.x += shift;
        if (l.hang == Hang::Down && o.high < 0.14f) o.at.z = mid.z - deep + 0.13f;
    }
    for (auto& o : out) o.at.z += ((float)(stir(seed, 40 + (int)(o.at.x * 50)) % 100) / 100 - 0.5f) * 0.04f;
    return out;
}

std::vector<Laid> glovebox(int seed, Load load) {
    std::vector<Laid> out;
    if (load == Load::Junk && bare(seed)) return out;
    bool map = stir(seed, 1) % 2, shades = stir(seed, 2) % 2;
    out.push_back({map ? "dash_map" : "dash_papers", {-0.075f, 0.012f, 0.078f}, 0, 0.02f});
    if (load != Load::Junk) out.push_back({load == Load::Cash ? "prize_cash" : "prize_watch", {0.075f, 0.012f, 0.07f}, 6, 0.05f, true});
    else if (shades) out.push_back({"dash_shades", {0.085f, 0.012f, 0.05f}, 0, 0.045f});
    else out.push_back({"dash_torch", {0.085f, 0.012f, 0.06f}, 8, 0.034f});
    out.push_back({"dash_pen", {-0.02f, map ? 0.025f : 0.032f, 0.05f}, 70, 0.01f});
    return out;
}
}
