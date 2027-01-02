#include "farm_core.hpp"
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace farm {
const Crop crop[crops] = {
    {"Snowleaf", "Snowleaf seedling", "Pink Cocaine", 120, 30},
    {"Nightbell", "Nightbell seedling", "Black Tar Heroin", 150, 36},
    {"Mistroot", "Mistroot seedling", "Ketamine", 100, 26},
    {"Suncap", "Suncap spores", "DMT", 90, 22},
};
static constexpr float dryIn = 16 * 60;

void advance(Farm& f, float minutes) {
    if (!(minutes > 0) || !f.owned) return;
    for (Bed& b : f.bed) {
        if (b.crop < 0) continue;
        float wet = std::min(minutes, b.water * dryIn), dry = b.grown < 1 ? minutes - wet : 0;
        b.water = std::max(0.f, b.water - minutes / dryIn);
        b.grown = std::min(1.f, b.grown + wet / (float)(crop[b.crop].hours * 60));
        b.care = std::max(0.f, b.care - dry / (24 * 60));
    }
    Bench& w = f.bench;
    if (w.crop < 0 || w.left <= 0) return;
    w.left -= minutes;
    if (w.left <= 0) w.left = 0, w.ready = yield;
}

Todo todo(const Bed& b) { return b.crop < 0 ? Todo::Plant : b.ripe() ? Todo::Harvest : b.water < 0.5f ? Todo::Water : Todo::Wait; }

bool plant(Farm& f, int at, int kind) {
    if (!f.owned || at < 0 || at >= beds || kind < 0 || kind >= crops || f.bed[at].crop >= 0) return false;
    f.bed[at] = {kind, 0, 0.3f, 1};
    return true;
}
bool water(Farm& f, int at) {
    if (!f.owned || at < 0 || at >= beds || f.bed[at].crop < 0 || f.bed[at].ripe() || f.bed[at].water > 0.95f) return false;
    f.bed[at].water = 1;
    return true;
}
int harvest(Farm& f, int at, unsigned luck) {
    if (!f.owned || at < 0 || at >= beds || !f.bed[at].ripe()) return 0;
    Bed b = f.bed[at];
    int got = 4 + (int)std::lround(b.care * 4) + (int)(luck % 3);
    int& pile = f.store[b.crop][b.care > 0.85f];
    pile = std::min(most, pile + got), f.bed[at] = {};
    return got;
}

int nextFor(const Farm& f, int after) {
    for (int i = 1; i <= crops; i++)
        if (int k = (after + i) % crops; f.store[k][0] + f.store[k][1] >= batch) return k;
    return -1;
}
bool start(Farm& f, int kind) {
    if (!f.owned || kind < 0 || kind >= crops || f.bench.crop >= 0) return false;
    int *pile = f.store[kind], fine = std::min(pile[1], batch);
    if (pile[0] + pile[1] < batch) return false;
    pile[1] -= fine, pile[0] -= batch - fine;
    f.bench = {kind, fine * 2 > batch, 180, 0};
    return true;
}
int collect(Farm& f, int room) {
    int got = std::clamp(room, 0, f.bench.ready);
    f.bench.ready -= got;
    if (f.bench.crop >= 0 && f.bench.left <= 0 && !f.bench.ready) f.bench = {};
    return got;
}

std::string left(float minutes) {
    int m = std::max(1, (int)std::ceil(minutes));
    return m >= 60 ? std::to_string((m + 30) / 60) + " h" : std::to_string(m) + " min";
}

std::string pack(const Farm& f) {
    std::ostringstream o;
    o << "1 " << f.owned;
    for (auto& b : f.bed) o << ' ' << b.crop << ' ' << (int)std::floor(b.grown * 1000 + 0.01f) << ' ' << (int)std::lround(b.water * 1000) << ' ' << (int)std::lround(b.care * 1000);
    for (auto& s : f.store) o << ' ' << s[0] << ' ' << s[1];
    o << ' ' << f.bench.crop << ' ' << f.bench.fine << ' ' << (int)std::ceil(f.bench.left) << ' ' << f.bench.ready;
    return o.str();
}

bool unpack(const std::string& text, Farm& out) {
    std::istringstream in(text);
    Farm f;
    int version = 0, owned = 0, fine = 0, minutes = 0;
    if (!(in >> version >> owned) || version != 1) return false;
    f.owned = owned == 1;
    for (auto& b : f.bed) {
        int grown = 0, wet = 0, care = 0;
        if (!(in >> b.crop >> grown >> wet >> care) || b.crop < -1 || b.crop >= crops || std::min({grown, wet, care}) < 0 || std::max({grown, wet, care}) > 1000) return false;
        b.grown = (float)grown / 1000, b.water = (float)wet / 1000, b.care = (float)care / 1000;
    }
    for (auto& s : f.store)
        for (int& n : s)
            if (!(in >> n) || n < 0 || n > most) return false;
    if (!(in >> f.bench.crop >> fine >> minutes >> f.bench.ready) || f.bench.crop < -1 || f.bench.crop >= crops || minutes < 0 || minutes > 180 || f.bench.ready < 0 || f.bench.ready > yield) return false;
    f.bench.fine = fine == 1, f.bench.left = (float)minutes;
    return out = f, true;
}

std::string askText(const Ask& a) { return std::to_string(a.number) + " " + a.verb + " " + std::to_string(a.at) + " " + std::to_string(a.crop); }
bool askFrom(const std::string& text, Ask& a) {
    Ask r;
    if (std::sscanf(text.c_str(), "%d %c %d %d", &r.number, &r.verb, &r.at, &r.crop) != 4) return false;
    return a = r, true;
}
bool obey(Farm& f, const Ask& a, unsigned luck) {
    bool bedOk = a.at >= 0 && a.at < beds, cropOk = a.crop >= 0 && a.crop < crops;
    if (!f.owned) return false;
    switch (a.verb) {
    case 'p': return bedOk && cropOk && plant(f, a.at, a.crop);
    case 'w': return bedOk && water(f, a.at);
    case 'h': return bedOk && todo(f.bed[a.at]) == Todo::Harvest && harvest(f, a.at, luck) > 0;
    case 's': return cropOk && start(f, a.crop);
    case 't': return f.bench.ready > 0 && collect(f, f.bench.ready) >= 0;
    }
    return false;
}
}
