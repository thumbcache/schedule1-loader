#include "seasons_core.hpp"
#include <algorithm>
#include <cmath>

namespace seasons {
Season seasonOf(int day) {
    static constexpr Season order[] = {Season::Summer, Season::Autumn, Season::Winter, Season::Spring};
    return order[(day < 0 ? 0 : day) / lasts % 4];
}
const char* nameOf(Season s) {
    static constexpr const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
    return s < Season::Count ? names[(int)s] : "";
}
const char* newsOf(Season s) {
    static constexpr const char* lines[] = {"The snow is gone and everything turns green", "Long warm days and hardly any rain", "The leaves are turning and the rain is back", "Snow on the ground in Hyland Point"};
    return s < Season::Count ? lines[(int)s] : "";
}

static bool has(const std::string& all, const char* part) { return all.find(part) != std::string::npos; }
static std::string lower(std::string s) {
    for (char& c : s) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    return s;
}

Kind kindOf(const std::string& material) {
    std::string n = lower(material);
    for (const char* inside : {"innerroof", "internalroof", "roofunder", "tunnel", "sewer", "roofprops", "roof light", "medical practice", "planter", "leet", "glass", "floor"})
        if (has(n, inside)) return Kind::None;
    if (n.rfind("instancedgrass", 0) == 0) return Kind::Blades;
    if (has(n, "leaves")) return has(n, "fir") || has(n, "pine") || has(n, "spruce") ? Kind::Pine : Kind::Leaf;
    if (n.rfind("instancedshrub", 0) == 0 || has(n, "hedge inner")) return Kind::Leaf;
    if (n.rfind("asphalt", 0) == 0 || n.rfind("straight road", 0) == 0) return Kind::Road;
    if (n.rfind("roads_sidewalk", 0) == 0 || n.rfind("modularpath", 0) == 0 || n.rfind("tilepath", 0) == 0) return Kind::Walk;
    if (has(n, "roof")) return Kind::Roof;
    if (n.rfind("cliff_top", 0) == 0 || n == "rock mat" || n.rfind("dirt_material", 0) == 0 || n == "hedge dirt mat") return Kind::Dirt;
    return Kind::None;
}
Kind layerKind(const std::string& layer) {
    std::string n = lower(layer);
    return has(n, "seabed") ? Kind::None : has(n, "grass") ? Kind::Lawn : has(n, "dirt") || has(n, "gravel") ? Kind::Dirt : Kind::None;
}

std::vector<Slots> slotsOf(Kind kind, const std::string& material) {
    if (kind == Kind::None) return {};
    if (lower(material).rfind("roads_", 0) == 0) return {{"_Color", "_Tint"}};
    if (kind == Kind::Road) return {{"_Base_Color", "_Tint"}, {"_BaseMap", "_BaseColor"}};
    return {{"_Albedo", nullptr}, {"_Mat1_BaseTexture", nullptr}, {"_DiffuseTexture", "_Color"}, {"_BaseMap", "_BaseColor"}};
}

bool changes(Kind k, Season s) {
    if (k == Kind::None || s == Season::Summer) return false;
    if (s == Season::Winter) return true;
    if (s == Season::Autumn) return k == Kind::Lawn || k == Kind::Blades || k == Kind::Leaf;
    return k == Kind::Lawn || k == Kind::Blades || k == Kind::Leaf;
}

std::vector<Dye> dyesOf(Kind k, Season s) {
    if (k == Kind::Blades && s == Season::Winter) return {{"_RootTint", {0.62f, 0.66f, 0.7f, 1}}, {"_TipTint", {0.88f, 0.91f, 0.95f, 1}}};
    if (k == Kind::Blades && s == Season::Autumn) return {{"_RootTint", {0.4f, 0.34f, 0.16f, 1}}, {"_TipTint", {0.62f, 0.5f, 0.23f, 1}}};
    if (k == Kind::Blades && s == Season::Spring) return {{"_RootTint", {0.27f, 0.42f, 0.19f, 1}}, {"_TipTint", {0.36f, 0.56f, 0.23f, 1}}};
    if (k == Kind::Pine && s == Season::Winter) return {{"_HSL", {0, 0.1f, -0.45f, 0}}};
    return {};
}

float coverOf(Kind k) {
    switch (k) {
        case Kind::Lawn: return 0.95f;
        case Kind::Blades: return 0.72f;
        case Kind::Leaf: return 0.62f;
        case Kind::Pine: return 0.5f;
        case Kind::Road: return 0.34f;
        case Kind::Walk: return 0.66f;
        case Kind::Roof: return 0.94f;
        case Kind::Dirt: return 0.8f;
        default: return 0;
    }
}

Tint tintFor(Kind k, Season s, Tint was) {
    if (s == Season::Autumn && k == Kind::Leaf) return {std::max(was.r, 0.72f), std::max(was.g, 0.72f), std::max(was.b, 0.72f), was.a};
    if (s != Season::Winter || !changes(k, s)) return was;
    float much = k == Kind::Road ? 0.55f : 1;
    auto lift = [&](float v) { return std::max(v, v + (0.96f - v) * much); };
    return {lift(was.r), lift(was.g), lift(was.b), was.a};
}

static uint32_t mix(uint32_t v) { return v ^= v >> 16, v *= 0x45d9f3bu, v ^= v >> 16, v *= 0x45d9f3bu, v ^ v >> 16; }
static float grain(int x, int y, int period) {
    x = (x % period + period) % period, y = (y % period + period) % period;
    return (float)(mix((uint32_t)(x * 7919 + y * 104729 + period * 31)) & 0xffff) / 65535;
}
static float noise(float u, float v, int period) {
    float x = u * (float)period, y = v * (float)period, fx = x - std::floor(x), fy = y - std::floor(y);
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    float a = grain(ix, iy, period), b = grain(ix + 1, iy, period), c = grain(ix, iy + 1, period), d = grain(ix + 1, iy + 1, period);
    return a + (b - a) * fx + (c - a + (a - b - c + d) * fx) * fy;
}
static float clouds(float u, float v, bool close) {
    return close ? (noise(u, v, 11) * 3 + noise(u, v, 29) * 4 + noise(u, v, 61) * 3 + noise(u, v, 127) * 2) / 12 : (noise(u, v, 4) * 8 + noise(u, v, 9) * 4 + noise(u, v, 21) * 2 + noise(u, v, 47)) / 15;
}
static Tint leafTint(float pick) {
    static constexpr Tint steps[] = {{1.35f, 0.36f, 0.12f, 1}, {1.6f, 0.62f, 0.13f, 1}, {1.65f, 1.02f, 0.2f, 1}, {1.2f, 1.02f, 0.28f, 1}};
    float at = std::clamp((pick - 0.2f) / 0.6f, 0.f, 0.999f) * 3, t = at - std::floor(at);
    const Tint &a = steps[(int)at], &b = steps[(int)at + 1];
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1};
}
static float smooth(float a, float b, float v) { return v = std::clamp((v - a) / (b - a), 0.f, 1.f), v * v * (3 - 2 * v); }

void repaint(std::vector<uint8_t>& rgba, int wide, int high, Kind k, Season s, Tint was) {
    if (!changes(k, s) || wide <= 0 || high <= 0 || rgba.size() < (size_t)wide * (size_t)high * 4) return;
    Tint now = tintFor(k, s, was);
    float fr = was.r / std::max(now.r, 0.01f), fg = was.g / std::max(now.g, 0.01f), fb = was.b / std::max(now.b, 0.01f), cover = coverOf(k);
    bool close = k == Kind::Road || k == Kind::Walk || k == Kind::Leaf || k == Kind::Pine || k == Kind::Dirt;
    double sum = 0;
    size_t solid = 0;
    for (size_t i = 0; i < (size_t)wide * (size_t)high; i++)
        if (rgba[i * 4 + 3] > 20) sum += rgba[i * 4] * 0.3 + rgba[i * 4 + 1] * 0.59 + rgba[i * 4 + 2] * 0.11, solid++;
    float usual = solid ? std::max((float)(sum / (double)solid) / 255, 0.05f) : 0.5f;
    for (int y = 0; y < high; y++)
        for (int x = 0; x < wide; x++) {
            uint8_t* p = &rgba[((size_t)y * (size_t)wide + (size_t)x) * 4];
            float r = (float)p[0] / 255, g = (float)p[1] / 255, b = (float)p[2] / 255, u = (float)x / (float)wide, v = (float)y / (float)high;
            float light = r * 0.3f + g * 0.59f + b * 0.11f, relief = std::clamp(light / usual, 0.3f, 1.8f), c = clouds(u, v, close);
            if (s == Season::Winter) {
                float edge = 1 - cover, lies = cover >= 0.9f ? 1 - (1 - cover) * 2.5f * smooth(0.5f, 0.75f, c) : smooth(edge - 0.1f, edge + 0.1f, c + (relief - 1) * 0.1f);
                float fine = 0.94f + 0.06f * grain(x, y, 4096), shade = std::clamp(0.84f + 0.1f * (relief - 1) + 0.1f * c, 0.6f, 0.97f) * fine;
                if (k == Kind::Road) shade *= 0.86f, lies = (0.18f + 0.52f * smooth(0.45f, 0.72f, c)) * (1.15f - 0.25f * relief);
                if (k == Kind::Leaf) r = light * 0.62f, g = light * 0.5f, b = light * 0.4f;
                r *= fr, g *= fg, b *= fb;
                r += (shade * 0.955f - r) * lies, g += (shade * 0.98f - g) * lies, b += (shade * 1.02f - b) * lies;
            } else if (s == Season::Autumn) {
                float green = std::clamp((g - std::max(r, b) * 0.9f) * 6, 0.f, 1.f), pick = noise(u, v, 5) * 0.75f + noise(u, v, 17) * 0.25f;
                if (k == Kind::Leaf) {
                    Tint to = leafTint(pick);
                    float much = std::max(green, 0.55f), up = was.g > 0 && now.g > was.g ? 0.95f : 1.25f;
                    light *= up;
                    r += (light * to.r - r) * much, g += (light * to.g - g) * much, b += (light * to.b - b) * much;
                } else {
                    float much = (0.5f + 0.35f * smooth(0.4f, 0.65f, c)) * std::max(green, 0.45f);
                    r += (light * 1.62f - r) * much, g += (light * 1.22f - g) * much, b += (light * 0.5f - b) * much;
                }
            } else {
                r = light + (r - light) * 1.12f, g = (light + (g - light) * 1.18f) * 1.05f, b = light + (b - light) * 1.1f;
                if (k == Kind::Leaf) r *= 1.06f, g *= 1.06f;
            }
            p[0] = (uint8_t)std::lround(std::clamp(r, 0.f, 1.f) * 255), p[1] = (uint8_t)std::lround(std::clamp(g, 0.f, 1.f) * 255), p[2] = (uint8_t)std::lround(std::clamp(b, 0.f, 1.f) * 255);
        }
}

float rainWeight(Season s, float rain, float storm) {
    float wet = rain + storm;
    if (s == Season::Winter) return wet > 0 ? 0 : 1;
    if (s == Season::Autumn) return 1 + wet * 0.8f;
    if (s == Season::Summer) return 1 - wet * 0.45f;
    return 1;
}

float snowfall(int day, float hour, float cloudy, float foggy, float rainy) {
    float sky = std::clamp(cloudy + foggy * 0.5f, 0.f, 1.f);
    float turn = (std::clamp(hour, 0.f, 24.f) + (float)(std::max(day, 0) % 97) * 24) / 5, from = std::floor(turn), t = turn - from;
    auto at = [](float i) { return (float)(mix((uint32_t)i * 2654435u + 7) & 0xffff) / 65535; };
    t = t * t * (3 - 2 * t);
    float wave = at(from) + (at(from + 1) - at(from)) * t;
    return std::clamp((wave - 0.25f) * 1.7f, 0.f, 1.f) * smooth(0.2f, 0.7f, sky) * (1 - smooth(0.1f, 0.4f, rainy));
}

Roofs::Roofs() {
    for (float& h : high) h = 1e6f;
    for (auto& w : where) w[0] = w[1] = 1 << 28;
}
bool Roofs::stale(int i, V3 eye, int& gx, int& gz) const {
    int cx = i % cells, cz = i / cells, ex = (int)std::floor(eye.x / cell), ez = (int)std::floor(eye.z / cell);
    auto wrap = [](int c, int e) { int low = e - cells / 2, d = (c - low) % cells; return low + (d < 0 ? d + cells : d); };
    gx = wrap(cx, ex), gz = wrap(cz, ez);
    return where[i][0] != gx || where[i][1] != gz;
}
void Roofs::set(int i, int gx, int gz, float y) { where[i][0] = gx, where[i][1] = gz, high[i] = y; }
bool Roofs::under(V3 p) const {
    int gx = (int)std::floor(p.x / cell), gz = (int)std::floor(p.z / cell);
    int i = ((gz % cells + cells) % cells) * cells + (gx % cells + cells) % cells;
    return where[i][0] != gx || where[i][1] != gz || p.y < high[i] + 0.03f;
}

static float round_(float v, float middle, float size) {
    float low = middle - size / 2, d = std::fmod(v - low, size);
    return low + (d < 0 ? d + size : d);
}

void fall(std::vector<V3>& points, const Roofs& roofs, V3 eye, V3 right, V3 up, float time, float amount, bool leaf) {
    int most = leaf ? leaves : flakes, count = (int)((float)most * std::clamp(amount, 0.f, 1.f));
    points.assign((size_t)most * 4, eye);
    for (int i = 0; i < count; i++) {
        uint32_t h = mix((uint32_t)i * 2u + (leaf ? 900001u : 1u)), h2 = mix(h + 77), h3 = mix(h2 + 77);
        float a = (float)(h & 0xffff) / 65535, b = (float)(h2 & 0xffff) / 65535, c = (float)(h3 & 0xffff) / 65535, d = (float)(h >> 16) / 65535, own = d * 6.28f;
        float speed = leaf ? 0.7f + 0.5f * d : 0.9f + 0.8f * d, drift = leaf ? 0.9f : 0.45f;
        V3 p{a * span + time * 0.5f + std::sin(time * (0.7f + d) + own) * drift, c * tall - time * speed, b * span + time * 0.25f + std::cos(time * (0.6f + d) + own) * drift};
        p = {round_(p.x, eye.x, span), round_(p.y, eye.y, tall), round_(p.z, eye.z, span)};
        float dx = p.x - eye.x, dy = p.y - eye.y, dz = p.z - eye.z, away = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (away < 0.35f || away > span / 2 || roofs.under(p)) continue;
        float size = leaf ? 0.035f + 0.02f * c : 0.007f + 0.008f * c + away * 0.0009f, spin = leaf ? time * (1.5f + 2 * d) + own : own, tilt = leaf ? std::cos(time * (2 + d) + own) : 1;
        float cs = std::cos(spin) * size, sn = std::sin(spin) * size;
        V3 x{right.x * cs + up.x * sn, right.y * cs + up.y * sn, right.z * cs + up.z * sn}, y{(up.x * cs - right.x * sn) * tilt, (up.y * cs - right.y * sn) * tilt, (up.z * cs - right.z * sn) * tilt};
        V3* q = &points[(size_t)i * 4];
        q[0] = {p.x - x.x - y.x, p.y - x.y - y.y, p.z - x.z - y.z}, q[1] = {p.x + x.x - y.x, p.y + x.y - y.y, p.z + x.z - y.z};
        q[2] = {p.x + x.x + y.x, p.y + x.y + y.y, p.z + x.z + y.z}, q[3] = {p.x - x.x + y.x, p.y - x.y + y.y, p.z - x.z + y.z};
    }
}
}
