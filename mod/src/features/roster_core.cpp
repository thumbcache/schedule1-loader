#include "roster_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <sstream>

namespace roster {
static constexpr unsigned palette[] = {0x4CBFFF, 0xFFB347, 0x7BD66B, 0xFF7B7B, 0xC79BFF, 0xFFE066, 0x5FE0C6, 0xFF9AD5, 0xA8C7FF, 0xD9A066, 0xB6E36B, 0xFFA48A, 0x9FA8FF, 0x6FD3E8, 0xE3B7FF, 0xE8D8A0};
static constexpr float worldEdge = 5000;

std::string pack(const Status& s) {
    std::ostringstream out;
    out << "1;" << s.health << ';' << s.ping << ';' << s.stars << ';' << (int)s.doing << ';' << s.mark.turn;
    for (float v : {s.mark.x, s.mark.y, s.mark.z}) out << ';' << std::lround(v * 10);
    return out.str();
}

bool unpack(const std::string& text, Status& out) {
    if (text.size() > 120) return false;
    std::istringstream in(text);
    long v[9] = {};
    for (int i = 0; i < 9; i++) {
        char gap = 0;
        if (i && (!in.get(gap) || gap != ';')) return false;
        if (!(in >> v[i])) return false;
    }
    if (in.peek() != std::char_traits<char>::eof() || v[0] != 1) return false;
    if (v[1] < 0 || v[1] > 100 || v[2] < -1 || v[2] > 9999 || v[3] < 0 || v[3] > 4 || v[4] < 0 || v[4] >= (long)Doing::Count || v[5] < 0 || v[5] > 1000000) return false;
    for (int i = 6; i < 9; i++)
        if (std::labs(v[i]) > (long)worldEdge * 10) return false;
    out = {(int)v[1], (int)v[2], (int)v[3], (Doing)v[4], {(int)v[5], v[6] / 10.f, v[7] / 10.f, v[8] / 10.f}};
    return true;
}

int steadyPing(int known, int fresh) {
    if (fresh < 0) return -1;
    fresh = std::min(fresh, 9999);
    if (known >= 0 && std::abs(fresh - known) < std::max(12, known / 5)) return known;
    return std::min((fresh + 2) / 5 * 5, 9999);
}

int bars(int ping) { return ping < 0 ? 0 : ping < 90 ? 4 : ping < 160 ? 3 : ping < 300 ? 2 : 1; }

static std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c += 32;
    return s;
}

void sortRows(std::vector<Row>& rows) {
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        if (a.here != b.here) return a.here;
        if (a.host != b.host) return a.host;
        std::string x = lower(a.name), y = lower(b.name);
        return x != y ? x < y : a.code < b.code;
    });
}

std::vector<unsigned> coloursFor(const std::vector<std::string>& codes) {
    std::vector<size_t> order(codes.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return codes[a] < codes[b]; });
    std::vector<unsigned> out(codes.size());
    std::vector<bool> used(std::size(palette));
    for (size_t i : order) {
        unsigned hash = 2166136261u;
        for (unsigned char c : codes[i]) hash = (hash ^ c) * 16777619u;
        size_t at = hash % used.size(), tries = 0;
        while (used[at] && tries++ < used.size()) at = (at + 1) % used.size();
        used[at] = true, out[i] = palette[at];
    }
    return out;
}

std::string doingText(Doing d) {
    static const char* const names[] = {"On foot", "Driving", "Skating", "Asleep", "Down", "Arrested", "In a menu"};
    return names[std::clamp((int)d, 0, (int)Doing::Count - 1)];
}

std::string distanceText(float metres) {
    if (!(metres >= 0)) return "";
    char out[24];
    if (metres < 1000) snprintf(out, sizeof out, "%.0f m", metres);
    else snprintf(out, sizeof out, "%.1f km", metres / 1000);
    return out;
}

std::string shorten(const std::string& name, size_t letters) {
    size_t count = 0, i = 0;
    for (; i < name.size(); i++)
        if (((unsigned char)name[i] & 0xC0) != 0x80 && count++ == letters) break;
    return i >= name.size() ? name : name.substr(0, i) + "...";
}

std::string clockText(int time) {
    int hour = std::clamp(time / 100, 0, 23), minute = std::clamp(time % 100, 0, 59);
    char out[16];
    snprintf(out, sizeof out, "%d:%02d %s", hour % 12 ? hour % 12 : 12, minute, hour < 12 ? "am" : "pm");
    return out;
}

void Hold::begin(double now, bool opensPhone) { down = true, shown = false, phone = opensPhone, since = now; }

bool Hold::step(bool held, bool allowed, double now) {
    if (!down) return shown = false;
    if (held && allowed) return shown = now - since >= tapTime, false;
    bool tap = !held && allowed && !shown && phone;
    down = shown = false;
    return tap;
}

Edge edgeOf(float x, float y, float depth, float marginX, float marginY) {
    float dx = x - 0.5f, dy = y - 0.5f;
    if (depth < 0) dx = -dx, dy = -dy;
    float wide = 0.5f - marginX, high = 0.5f - marginY;
    bool inside = depth > 0 && std::fabs(dx) <= wide && std::fabs(dy) <= high;
    if (inside) return {x, y, 0, false};
    if (std::fabs(dx) < 1e-4f && std::fabs(dy) < 1e-4f) dy = 1;
    float scale = std::min(wide / std::max(std::fabs(dx), 1e-5f), high / std::max(std::fabs(dy), 1e-5f));
    return {0.5f + dx * scale, 0.5f + dy * scale, std::atan2(dy, dx), true};
}

float tagStrength(float distance, float reach) {
    if (!(distance >= 0) || distance >= reach) return 0;
    return std::min(1.f, (reach - distance) / (reach * 0.25f));
}

bool freshMark(Heard& known, int turn, double now) {
    if (known.turn < 0) return known.turn = turn, false;
    if (turn == known.turn) return false;
    known.turn = turn, known.at = now;
    return true;
}
}
