#include "cut_core.hpp"

namespace bench {
void Bench::begin(const Sheet& s, float atX, float atY) {
    *this = {};
    sheet = s, x = atX, y = atY;
    wide = (int)std::ceil((s.right - s.left) / cell), tall = (int)std::ceil((s.high - s.low) / cell);
    depth.assign(size_t(wide) * tall, 0), heat = depth;
}

float Bench::at(float px, float py) const {
    int i = (int)std::floor((px - sheet.left) / cell), j = (int)std::floor((py - sheet.low) / cell);
    return i < 0 || j < 0 || i >= wide || j >= tall ? 0 : depth[size_t(j) * wide + i];
}

static bool near_(const Bolt& b, float px, float py) { return std::abs(px - b.x) < 0.02f && std::abs(py - b.y) < b.half + 0.002f; }

void Bench::step(const Input& in, float dt) {
    dt = std::min(dt, 0.05f);
    tilt = std::clamp(tilt + in.tilt, -50.f, 50.f);
    int goalBolt = nearest();
    float offX = goalBolt < 0 ? 0 : sheet.bolts[goalBolt].x - x, offY = goalBolt < 0 ? 0 : sheet.bolts[goalBolt].y - y;
    bool there = goalBolt >= 0 && std::abs(offX) < 0.01f && std::abs(offY) < 0.016f, lean = in.lean || (in.trigger && there && (spin > 0.5f || press > 0.5f));
    press = std::clamp(press + (lean ? dt / 0.28f : -dt / 0.16f), 0.f, 1.f);
    if (jammed && !in.trigger) jammed = false;
    biting = press > 0.7f && spin > 0.2f && !jammed;
    float a = tilt * use::turnsToRadians, ux = std::sin(a), uy = std::cos(a), dx = in.x, dy = in.y, want = 0;
    bool inside = press > 0.7f && at(x, y) > 0.15f;
    if (inside || biting) {
        float along = dx * ux + dy * uy, across = dx * uy - dy * ux, most = feed * spin * dt;
        want = std::max(0.f, std::abs(along) / std::max(dt * feed, 1e-5f) - 1) * 0.1f + std::abs(across) / std::max(dt * feed, 1e-5f) * 0.3f;
        along = std::clamp(along, -most, most), across = std::clamp(across, -most * 0.12f, most * 0.12f);
        dx = along * ux + across * uy, dy = along * uy - across * ux;
    }
    if (float far_ = std::hypot(offX, offY); goalBolt >= 0 && in.trigger && !jammed && (press < 0.7f || far_ < 0.03f) && (!in.lean || far_ < 0.03f)) {
        float pull = std::min(far_, 0.1f * dt);
        if (far_ > 1e-5f) dx += offX / far_ * pull, dy += offY / far_ * pull;
    }
    x = std::clamp(x + dx, sheet.left + cell, sheet.right - cell), y = std::clamp(y + dy, sheet.low + cell, sheet.high - cell);
    load += ((biting ? 0.2f + std::min(want, 1.1f) : 0) - load) * (1 - std::exp(-dt * 6));
    float goal = in.trigger && !jammed ? std::max(0.f, 1 - load) : 0;
    spin += std::clamp(goal - spin, -dt * (jammed ? 9.f : in.trigger ? 2.5f : 0.75f), dt * 2.2f);
    kick = std::max(0.f, kick - dt * 3.5f);
    if (biting && load > 0.9f) jammed = true, kick = 1, biting = false;
    for (float& h : heat) h = std::max(0.f, h - dt * 0.55f);
    if (!biting) return;
    int reach = (int)std::ceil(disc / 2 / cell);
    bool fresh = false;
    for (int k = -reach * 2; k <= reach * 2; k++) {
        float s = k * cell * 0.5f, px = x + ux * s, py = y + uy * s;
        int i = (int)std::floor((px - sheet.left) / cell), j = (int)std::floor((py - sheet.low) / cell);
        if (i < 0 || j < 0 || i >= wide || j >= tall) continue;
        float edge = std::sqrt(std::max(0.f, 1 - s * s / (disc * disc / 4))), hard = 1;
        for (auto& b : sheet.bolts) if (near_(b, px, py)) hard = 0.8f;
        float& d = depth[size_t(j) * wide + i];
        float was = d;
        d = std::min(1.f, d + dt * spin * edge * hard * 0.75f);
        fresh |= d != was && (was == 0 || int(was * 6) != int(d * 6));
        if (d != was) heat[size_t(j) * wide + i] = 1;
    }
    if (fresh) shape++;
    int through = 0;
    for (int i = 0; i < (int)sheet.bolts.size(); i++) through += severed(i);
    cutThrough = through;
}

int Bench::nearest() const {
    int best = -1;
    float least = 9;
    for (int i = 0; i < (int)sheet.bolts.size(); i++) {
        float far_ = std::hypot(sheet.bolts[i].x - x, sheet.bolts[i].y - y);
        if (far_ < least && !severed(i)) least = far_, best = i;
    }
    return best;
}

float Bench::progress(int n) const {
    const Bolt& b = sheet.bolts[n];
    float least = 1;
    for (float py = b.y - b.half; py <= b.y + b.half + 1e-4f; py += cell) {
        float best = 0;
        for (float px = b.x - 0.018f; px <= b.x + 0.018f; px += cell) best = std::max(best, at(px, py));
        least = std::min(least, best / 0.97f);
    }
    return std::min(least, 1.f);
}

bool Bench::severed(int n) const {
    const Bolt& b = sheet.bolts[n];
    for (float py = b.y - b.half; py <= b.y + b.half + 1e-4f; py += cell) {
        float best = 0;
        for (float px = b.x - 0.018f; px <= b.x + 0.018f; px += cell) best = std::max(best, at(px, py));
        if (best < 0.97f) return false;
    }
    return true;
}
bool Bench::open() const {
    for (int i = 0; i < (int)sheet.bolts.size(); i++) if (!severed(i)) return false;
    return !sheet.bolts.empty();
}
}
