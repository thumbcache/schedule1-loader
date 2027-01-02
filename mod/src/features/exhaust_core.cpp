#include "exhaust_core.hpp"
#include <numeric>

namespace exhaust {
float Plume::dice() {
    seed = seed * 1664525u + 1013904223u;
    return (float)(seed >> 8) / 16777216.f;
}

void Plume::add(const Puff& p) {
    if ((int)puffs.size() >= mostPuffs) puffs.erase(puffs.begin(), puffs.begin() + 24);
    puffs.push_back(p);
}

void Plume::soot(V pipe, V way, V car, float much, float dt, float& owed) {
    owed += much * (95 + 5.5f * std::min(use::length(car), 25.f)) * dt;
    while (owed >= 1) {
        owed -= 1;
        float back = dice() * dt, push = range(1.6f, 3.4f) * (0.5f + 0.8f * much);
        Puff p;
        p.at = pipe - car * back + V{range(-0.03f, 0.03f), range(-0.03f, 0.03f), range(-0.03f, 0.03f)};
        p.speed = car * 0.35f + way * push + V{range(-0.5f, 0.5f), range(0, 1.6f) * much, range(-0.5f, 0.5f)};
        p.life = range(2.8f, 5.4f) * (0.55f + 0.45f * much), p.size = range(0.22f, 0.36f) * (0.5f + 0.5f * much), p.grow = range(2.6f, 5.2f) * (0.3f + 0.7f * much);
        p.turn = range(0, 360), p.spin = range(-50, 50), p.dark = darkest * (0.25f + 0.75f * much) * range(0.8f, 1), p.tile = (int)(dice() * 3.99f);
        add(p);
    }
}

void Plume::haze(V pipe, V way, V car, float much, float dt, float& owed) {
    owed += much * 70 * dt;
    while (owed >= 1) {
        owed -= 1;
        Puff p;
        p.pale = true, p.at = pipe - car * (dice() * dt) + V{range(-0.02f, 0.02f), range(-0.02f, 0.02f), range(-0.02f, 0.02f)};
        p.speed = car * 0.3f + way * (range(1.2f, 2.8f) * (0.5f + 0.7f * much)) + V{range(-0.35f, 0.35f), range(0, 0.5f), range(-0.35f, 0.35f)};
        p.life = range(1.1f, 2.4f) * (0.6f + 0.5f * much), p.size = range(0.08f, 0.14f), p.grow = range(0.7f, 1.5f) * (0.5f + 0.6f * much);
        p.turn = range(0, 360), p.spin = range(-60, 60), p.dark = palest * (0.25f + 0.6f * much) * range(0.6f, 1), p.tile = (int)(dice() * 3.99f);
        add(p);
    }
}

void Plume::dust(V at, V way, float much) {
    int count = 3 + (int)(much * 11);
    for (int i = 0; i < count; i++) {
        Puff p;
        float quick = dice();
        p.pale = true, p.at = at + way * 0.02f;
        p.speed = way * (range(0.5f, 1.2f) + quick * quick * 3.2f * much) + V{range(-0.5f, 0.5f), range(-0.1f, 0.5f), range(-0.5f, 0.5f)};
        p.life = range(0.5f, 1.3f) * (0.7f + 0.6f * much), p.size = range(0.02f, 0.05f), p.grow = range(0.16f, 0.5f) * (0.5f + 0.7f * much);
        p.turn = range(0, 360), p.spin = range(-50, 50), p.dark = palest * range(0.55f, 1), p.tile = (int)(dice() * 3.99f);
        add(p);
    }
}

void Plume::rubber(V road, V way, V car, float much, float dt, float& owed) {
    owed += much * 62 * dt;
    while (owed >= 1) {
        owed -= 1;
        Puff p;
        float across = range(-1, 1);
        p.pale = true, p.at = road - car * (dice() * dt) + V{range(-0.1f, 0.1f), range(0.02f, 0.12f), range(-0.1f, 0.1f)};
        p.speed = car * 0.25f + way * range(1.5f, 4.5f) + V{way.z * across * 1.5f, range(0.3f, 1.5f), -way.x * across * 1.5f};
        p.life = range(2.2f, 4.6f) * (0.55f + 0.45f * much), p.size = range(0.22f, 0.4f), p.grow = range(1.8f, 3.6f) * (0.45f + 0.55f * much);
        p.turn = range(0, 360), p.spin = range(-45, 45), p.dark = palest * (0.45f + 0.55f * much) * range(0.7f, 1), p.tile = (int)(dice() * 3.99f);
        add(p);
    }
}

void Plume::flame(V pipe, V way, V car, float hard) {
    int count = 3 + (int)(6 * hard);
    for (int i = 0; i < count; i++) {
        float out = (float)i / (float)count;
        Puff p;
        p.fire = true, p.at = pipe + way * (0.05f + 0.62f * out * hard), p.speed = car + way * (2 + 4 * out) + V{range(-0.5f, 0.5f), range(-0.3f, 0.5f), range(-0.5f, 0.5f)};
        p.life = range(0.05f, 0.11f) * (0.7f + 0.6f * hard), p.size = (0.26f - 0.15f * out) * (0.45f + 0.6f * hard), p.grow = 0.5f;
        p.turn = range(0, 360), p.spin = range(-300, 300), p.dark = 1, p.tile = (int)(dice() * 3.99f);
        add(p);
    }
    Puff p;
    p.at = pipe + way * 0.3f, p.speed = car * 0.5f + way * 1.5f, p.life = 0.9f, p.size = 0.15f, p.grow = 0.9f, p.dark = 0.2f * hard, p.turn = range(0, 360), p.spin = 30, p.tile = 1;
    add(p);
}

void Plume::breath(V mouth, V way, V body, float much, Breath kind, float dt, float& owed) {
    struct Kind { float rate, push, size, grow, life, thick; };
    static constexpr Kind kinds[] = {{95, 1.9f, 0.05f, 0.85f, 4.6f, 0.5f}, {60, 1.5f, 0.035f, 0.55f, 3.6f, 0.34f}, {110, 1.7f, 0.06f, 1.0f, 5.2f, 0.46f}, {55, 1.5f, 0.035f, 0.5f, 3.2f, 0.34f}};
    const Kind& k = kinds[kind];
    owed += much * k.rate * dt;
    while (owed >= 1) {
        owed -= 1;
        float wide = 0.16f;
        Puff p;
        p.pale = true, p.speed = body + (way + V{range(-wide, wide), range(-wide, wide), range(-wide, wide)}) * (k.push * range(0.55f, 1.15f) * (0.5f + 0.5f * much));
        p.at = mouth + p.speed * (dice() * dt), p.life = k.life * range(0.65f, 1.15f), p.size = k.size * range(0.8f, 1.3f), p.grow = k.grow * range(0.6f, 1.2f);
        p.turn = range(0, 360), p.spin = range(-60, 60), p.dark = k.thick * range(0.55f, 1) * (0.4f + 0.6f * much), p.tile = (int)(dice() * 3.99f);
        add(p);
    }
}

void Plume::wisp(V tip, V body, float much, float dt, float& owed) {
    owed += much * 26 * dt;
    while (owed >= 1) {
        owed -= 1;
        Puff p;
        p.pale = true, p.at = tip, p.speed = body + V{range(-0.03f, 0.03f), range(0.2f, 0.32f), range(-0.03f, 0.03f)};
        p.life = range(1.3f, 2.2f), p.size = 0.012f, p.grow = range(0.08f, 0.17f), p.turn = range(0, 360), p.spin = range(-90, 90), p.dark = 0.2f, p.tile = (int)(dice() * 3.99f);
        add(p);
    }
}

void Plume::step(float dt, V wind) {
    dt = std::clamp(dt, 0.f, 0.1f);
    for (auto& p : puffs) {
        p.age += dt, p.turn += p.spin * dt * std::exp(-p.age);
        if (p.pale) p.speed = wind * 0.2f + V{0, 0.07f, 0} + (p.speed - wind * 0.2f - V{0, 0.07f, 0}) * std::exp(-2.6f * dt);
        else if (!p.fire) p.speed = wind + V{0, 0.7f, 0} + (p.speed - wind - V{0, 0.7f, 0}) * std::exp(-1.9f * dt);
        p.at = p.at + p.speed * dt;
    }
    std::erase_if(puffs, [](const Puff& p) { return p.age >= p.life; });
}

float alphaOf(const Puff& p) {
    float part = use::clamp01(p.age / p.life);
    return p.fire ? 1 - part : p.dark * std::min(1.f, p.age * 30 + 0.3f) * std::pow(1 - part, 1.25f);
}
static float sizeOf(const Puff& p) { return p.size + (p.fire ? p.grow * p.age : p.grow * std::pow(use::clamp01(p.age / p.life), 0.6f)); }
float levelOf(int band, bool pale) { return (pale ? palest : darkest) * std::pow(0.68f, (float)band); }
int bandOf(float alpha, bool pale) {
    int best = 0;
    for (int i = 1; i < smokeBands; i++)
        if (std::fabs(levelOf(i, pale) - alpha) < std::fabs(levelOf(best, pale) - alpha)) best = i;
    return best;
}

void Plume::draw(V eye, V right, V up, Sheet& out) const {
    out.points.clear(), out.uv.clear();
    for (auto& i : out.index) i.clear();
    std::vector<int> order(puffs.size());
    std::iota(order.begin(), order.end(), 0);
    std::vector<float> away(puffs.size());
    for (size_t i = 0; i < puffs.size(); i++) away[i] = use::length(puffs[i].at - eye);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return away[a] > away[b]; });
    for (int i : order) {
        const Puff& p = puffs[i];
        float half = sizeOf(p) / 2, alpha = alphaOf(p) * (p.fire ? 1 : p.pale ? (p.size > 0.07f ? use::ramp(away[i], 0.3f, 1.6f) : 0.35f + 0.65f * use::ramp(away[i], 0.1f, 0.6f)) : use::ramp(away[i], 0.3f, 1.4f));
        if (!p.fire && alpha < levelOf(smokeBands - 1, p.pale) * 0.4f) continue;
        int band = p.fire ? smokeBands + (p.age > p.life * 0.45f || half > 0.13f) : p.pale ? paleFirst + bandOf(alpha, true) : bandOf(alpha), first = (int)out.points.size();
        float a = p.turn * use::turnsToRadians, c = std::cos(a) * half, s = std::sin(a) * half, u = 0.5f * (float)(p.tile & 1), v = 0.5f * (float)(p.tile >> 1);
        static constexpr float corner[4][2] = {{-1, -1}, {-1, 1}, {1, 1}, {1, -1}};
        for (auto& k : corner) {
            out.points.push_back(p.at + right * (k[0] * c - k[1] * s) + up * (k[0] * s + k[1] * c));
            out.uv.push_back(u + 0.25f + 0.245f * k[0]), out.uv.push_back(v + 0.25f + 0.245f * k[1]);
        }
        for (int k : {0, 1, 2, 0, 2, 3}) out.index[band].push_back(first + k);
    }
}

static float grain(int x, int y, int salt) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 65535) / 65535.f;
}
static float noise(float x, float y, int salt) {
    int i = (int)std::floor(x), j = (int)std::floor(y);
    float u = use::smooth(x - (float)i), v = use::smooth(y - (float)j);
    return use::mix(use::mix(grain(i, j, salt), grain(i + 1, j, salt), u), use::mix(grain(i, j + 1, salt), grain(i + 1, j + 1, salt), u), v);
}

std::vector<unsigned char> picture(int wide) {
    std::vector<unsigned char> out((size_t)wide * wide * 4);
    int half = wide / 2;
    for (int y = 0; y < wide; y++)
        for (int x = 0; x < wide; x++) {
            int salt = x / half + 2 * (y / half);
            float a = ((float)(x % half) + 0.5f) / (float)half * 2 - 1, b = ((float)(y % half) + 0.5f) / (float)half * 2 - 1, sum = 0, part = 0.5f, size = 2.6f;
            for (int k = 0; k < 5; k++, part *= 0.52f, size *= 2.05f) sum += part * noise(a * size + 31, b * size + 17, salt * 7 + k);
            float away = std::sqrt(a * a + b * b) + (0.5f - sum) * 0.75f, full = 1 - use::ramp(away, 0.3f, 0.92f);
            full *= use::ramp(1 - std::max(std::fabs(a), std::fabs(b)), 0, 0.12f);
            float light = use::clamp01(0.45f + 1.15f * (sum - 0.28f));
            unsigned char* p = &out[((size_t)y * wide + x) * 4];
            p[0] = p[1] = p[2] = (unsigned char)(255 * light), p[3] = (unsigned char)(255 * use::clamp01(full * (0.55f + 0.9f * sum)));
        }
    return out;
}
}
