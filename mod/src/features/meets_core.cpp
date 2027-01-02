#include "meets_core.hpp"
#include <algorithm>
#include <cmath>

namespace meets {
const std::vector<Site>& sites() {
    static const auto& all = *new std::vector<Site>{
        {"west lot", "the big car park in Westville", {{-175.9f, -4, 89.3f, 180}, {-172.9f, -4, 89.3f, 180}, {-169.9f, -4, 89.3f, 180}, {-166.9f, -4, 89.3f, 180}, {-163.9f, -4, 89.3f, 180}, {-160.9f, -4, 89.3f, 180}}},
        {"burger lot", "the fast food car park in Northtown", {{-47.5f, 0, 72.2f, 180}, {-44.5f, 0, 72.3f, 180}, {-41.4f, 0, 72.3f, 180}, {-38.4f, 0, 72.3f, 180}}},
        {"park lot", "the car park next to the Westville park", {{-147.7f, -4, 59, 180}, {-141.7f, -4, 59, 180}, {-138.7f, -4, 59, 180}, {-135.8f, -4, 58.9f, 180}, {-132.7f, -4, 58.9f, 180}}},
    };
    return all;
}

static unsigned mix(unsigned v) { return v ^= v >> 16, v *= 0x45d9f3bu, v ^= v >> 16, v *= 0x45d9f3bu, v ^ v >> 16; }

bool night(int day) { return day >= 0 && day % 3 == 1; }
bool open(int day, int clock) { return night(day) && clock >= 1900 && clock < 2400; }
int siteOf(int day) { return day < 0 ? 0 : day / 3 % (int)sites().size(); }

const char* carAt(int slot, int day) {
    static constexpr const char* cars[] = {"leet_hyper", "leet_tuner", "leet_muscle", "leet_compact", "leet_racer", "leet_apex", "leet_grand", "leet_vintage", "leet_trail", "leet_coupe", "leet_tourer"};
    constexpr int count = sizeof cars / sizeof *cars;
    return cars[(std::max(day, 0) / 3 * 5 + std::max(slot, 0) * 4) % count];
}
int paintAt(int slot, int day, int paints) { return paints > 0 ? (int)(mix((unsigned)(std::max(day, 0) * 31 + slot)) % (unsigned)paints) : 0; }

float scoreOf(const Entry& e) {
    float worth = std::clamp(std::log10(std::max(e.worth, 1000.f)) - 3, 0.f, 3.7f) / 3.7f * 42;
    float work = std::min(std::max(e.tuned, 0), 12) * 3.f + (e.painted ? 9.f : 0) + (e.rims ? 9.f : 0);
    return std::clamp(18 + worth + work - std::clamp(e.damage, 0.f, 1.f) * 55, 0.f, 100.f);
}

std::array<float, rivals> field(int day) {
    std::array<float, rivals> all{};
    for (int i = 0; i < rivals; i++) all[(size_t)i] = 34 + (float)i * 11 + (float)(mix((unsigned)(std::max(day, 0) * 97 + i * 13 + 5)) % 90) / 10;
    return all;
}
int placeOf(float score, int day) {
    int place = 1;
    for (float rival : field(day)) place += rival > score;
    return place;
}
int prizeOf(int place) { return place == 1 ? 1500 : place == 2 ? 700 : place == 3 ? 350 : 0; }

std::string verdict(int place, const Entry& e) {
    if (place == 1) return "First place! Nobody else came close tonight. Here is fifteen hundred.";
    std::string end = place == 2 ? " Second place, seven hundred dollars." : place == 3 ? " Third place, three fifty." : " Not in the top three tonight.";
    if (e.damage > 0.25f) return "People talked about the dents more than the car." + end;
    if (!e.painted && !e.rims) return "Good base, but it looks like it just left the factory." + end;
    if (e.tuned < 3) return "Looks the part, but there is not much done under the bonnet." + end;
    return "Strong car, strong field." + end;
}

bool step(Show& s, int cars, float dt) {
    if (cars <= 0) return s = {}, false;
    auto roll = [&] { return (float)((s.luck = mix(s.luck + 77)) % 1000) / 1000; };
    if ((s.wait -= dt) > 0) return s.car >= 0;
    if (s.blips > 0) {
        s.foot = s.foot > 0.1f ? 0 : 0.55f + 0.45f * roll();
        s.wait = s.foot > 0 ? 0.25f + 0.9f * roll() : 0.35f + 0.5f * roll();
        s.blips--;
        return true;
    }
    if (s.car >= 0) return s.car = -1, s.foot = 0, s.wait = 5 + 12 * roll(), false;
    s.car = (int)(roll() * (float)cars) % cars, s.blips = 4 + 2 * (int)(roll() * 4), s.foot = 0, s.wait = 2.2f;
    return true;
}

std::vector<Spot> crowd(const Site& site, int day) {
    std::vector<Spot> out;
    for (int i = 0; i < (int)site.slots.size(); i++) {
        const Slot& s = site.slots[(size_t)i];
        float a = s.yaw * 0.0174533f, ax = std::sin(a), az = std::cos(a);
        unsigned luck = mix((unsigned)(std::max(day, 0) * 11 + i));
        out.push_back({s.x + ax * 3.6f + az * 0.5f, s.z + az * 3.6f - ax * 0.5f, s.yaw + 180, i});
        if (luck % 2) out.push_back({s.x + ax * 4.4f - az * 0.6f, s.z + az * 4.4f + ax * 0.6f, s.yaw + 165, i});
    }
    return out;
}
}
