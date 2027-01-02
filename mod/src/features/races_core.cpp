#include "races_core.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace races {
const std::vector<Course>& courses() {
    static const auto& all = *new std::vector<Course>{
        {"Downtown loop", 2, 509, {{12.0f, 0.0f, 49.5f, 90, true}, {70.0f, 0.0f, 49.5f, 90, false}, {90.0f, 0.0f, 30.0f, 180, true}, {90.0f, 1.6f, -40.0f, 180, false}, {90.0f, 4.0f, -85.0f, 180, false}, {50.0f, 4.0f, -103.5f, -90, false}, {5.0f, 0.0f, -103.5f, -90, false}, {-17.0f, 0.0f, -75.0f, 0, true}, {-17.0f, 0.0f, -15.0f, 0, false}, {-17.0f, 0.0f, 30.0f, 0, false}}},
        {"West side", 2, 392, {{-17.0f, 0.0f, 83.0f, -0, true}, {-17.0f, -1.8f, 115.0f, -0, false}, {-35.0f, -4.0f, 132.1f, -90, false}, {-90.0f, -3.3f, 124.9f, -91, false}, {-140.0f, -4.0f, 124.0f, -90, false}, {-156.0f, -4.0f, 105.0f, -180, false}, {-120.5f, -4.0f, 80.7f, 110, false}, {-65.5f, 0.0f, 60.7f, 110, false}}},
        {"Docks and back", 2, 424, {{93.0f, 4.0f, -65.0f, -0, true}, {93.0f, 0.0f, -15.0f, 0, false}, {75.0f, 0.0f, 12.5f, -90, true}, {45.0f, 0.0f, 12.5f, -90, false}, {30.0f, 0.0f, -5.0f, -180, false}, {9.8f, 0.0f, -27.7f, -120, false}, {-20.0f, 0.0f, -70.0f, -180, false}, {15.0f, 0.0f, -106.5f, 90, false}, {70.0f, 4.0f, -106.5f, 90, true}}},
    };
    return all;
}

bool night(int day) { return day >= 0 && day % 3 == 2; }
bool open(int day, int clock) { return night(day) && clock >= 2100 && clock < 2400; }
int courseOf(int day) { return day < 0 ? 0 : day / 3 % (int)courses().size(); }

int whole(const Course& c) { return c.laps * (int)c.gates.size(); }
const Gate& nextGate(const Course& c, int passed) { return c.gates[(size_t)(std::max(passed, 0) + 1) % c.gates.size()]; }

bool advance(Racer& r, const Course& c, float x, float z, float speed, float dt) {
    if (r.home || r.out) return false;
    r.time += dt;
    r.still = speed < 3 ? r.still + dt : 0;
    const Gate& g = nextGate(c, r.passed);
    r.left = std::hypot(g.x - x, g.z - z);
    if (r.left > gateReach) return false;
    r.passed++;
    r.home = r.passed >= whole(c);
    const Gate& n = nextGate(c, r.passed);
    r.left = r.home ? 0 : std::hypot(n.x - x, n.z - z);
    return true;
}
float done(const Racer& r, const Course& c) {
    if (r.home) return 1e6f - r.time;
    const Gate &a = c.gates[(size_t)r.passed % c.gates.size()], &b = nextGate(c, r.passed);
    float size = std::max(1.f, std::hypot(a.x - b.x, a.z - b.z));
    return ((float)r.passed + std::clamp(1 - r.left / size, 0.f, 0.99f)) * 100 - (r.out ? 1e5f : 0);
}
int placeOf(const std::vector<Racer>& all, size_t who, const Course& c) {
    int place = 1;
    for (size_t i = 0; i < all.size(); i++) {
        float mine = done(all[who], c), other = done(all[i], c);
        if (i != who && (other > mine || (other == mine && i < who))) place++;
    }
    return place;
}
int target(const Course& c, int passed) {
    int last = whole(c);
    for (int k = passed + 1; k < last; k++)
        if (c.gates[(size_t)k % c.gates.size()].leg) return k;
    return last;
}

Side grid(const Gate& line, int slot) {
    float a = line.yaw * 0.0174533f, back = 5 + 7.5f * (float)slot;
    return {line.x - std::sin(a) * back, line.z - std::cos(a) * back};
}
bool inBox(const Gate& line, float x, float z) {
    float a = line.yaw * 0.0174533f, dx = x - line.x, dz = z - line.z, along = dx * std::sin(a) + dz * std::cos(a), side = dx * std::cos(a) - dz * std::sin(a);
    return along < 0.5f && along > -11 && std::fabs(side) < 5.5f;
}
float paceOf(int rival, float ahead) { return std::clamp(62 + (float)rival * 5 - std::clamp(ahead / 8, -9.f, 9.f), 48.f, 84.f); }
int winnings(int stake, int place) { return place == 1 ? stake * 3 : place == 2 ? stake + stake / 4 : 0; }
std::string ordinal(int place) {
    const char* end = place % 100 / 10 == 1 ? "th" : place % 10 == 1 ? "st" : place % 10 == 2 ? "nd" : place % 10 == 3 ? "rd" : "th";
    return std::to_string(place) + end;
}

std::string pack(const Shared& s) {
    std::ostringstream out;
    out << (int)s.phase << ' ' << s.course << ' ' << s.count << ' ' << s.field.size();
    for (auto& r : s.field) out << ' ' << r.passed << ' ' << (int)r.left << ' ' << (int)r.time << ' ' << (r.home ? 1 : r.out ? 2 : 0);
    return out.str();
}
bool read(const std::string& text, Shared& out) {
    std::istringstream in(text);
    Shared s;
    int phase = 0, size = 0;
    if (!(in >> phase >> s.course >> s.count >> size) || phase < 0 || phase > (int)Phase::Over || s.course < 0 || s.course >= (int)courses().size() || size < 0 || size > 24) return false;
    for (int i = 0, state = 0; i < size; i++) {
        Racer r;
        if (!(in >> r.passed >> r.left >> r.time >> state) || r.passed < 0) return false;
        r.passed = std::min(r.passed, whole(courses()[(size_t)s.course])), r.home = state == 1, r.out = state == 2, s.field.push_back(r);
    }
    return s.phase = (Phase)phase, out = s, true;
}
}
