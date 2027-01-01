#include "cleanup_core.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace cleanup {
static constexpr float warning = 120, guardWhenNever = 30, always = 10, sight = 80, cone = 0.45f;

int indexOf(const std::vector<int>& choices, int value, int fallback) {
    for (int want : {value, fallback})
        for (int i = 0; i < (int)choices.size(); i++)
            if (choices[i] == want) return i;
    return 0;
}

std::string encode(const Options& o) {
    return "drop_minutes=" + std::to_string(o.dropMinutes) + "\nlitter_minutes=" + std::to_string(o.litterMinutes) + "\ndrop_most=" + std::to_string(o.dropMost) +
           "\nlitter_most=" + std::to_string(o.litterMost) + "\nrate=" + std::to_string(o.rate) + "\n";
}

static void take(const std::string& line, const char* name, const std::vector<int>& choices, int& out) {
    std::string key = std::string(name) + "=";
    if (line.rfind(key, 0) != 0) return;
    std::istringstream in(line.substr(key.size()));
    int value = 0;
    if (in >> value && std::find(choices.begin(), choices.end(), value) != choices.end()) out = value;
}

Options decode(const std::string& text) {
    Options o;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        take(line, "drop_minutes", times, o.dropMinutes);
        take(line, "litter_minutes", times, o.litterMinutes);
        take(line, "drop_most", dropCounts, o.dropMost);
        take(line, "litter_most", litterCounts, o.litterMost);
        take(line, "rate", rates, o.rate);
    }
    return o;
}

bool expired(float age, int minutes) { return minutes > 0 && age >= minutes * 60.f; }
bool warns(float age, int minutes) { return minutes > 0 && age >= minutes * 60.f - warning; }
bool guarded(float age, bool kept, int minutes) { return kept && age < (minutes > 0 ? minutes : guardWhenNever) * 60.f; }
float noticed(float notice, bool due, float dt) { return due ? notice + dt : 0; }
bool ripe(float notice) { return notice >= warning - 0.5f; }
bool sheltered(const Facts& f) { return f.bag || f.carried || f.special || f.owned || f.watched; }

bool watched(const float at[3], const std::vector<Eye>& eyes) {
    for (auto& eye : eyes) {
        float to[3] = {at[0] - eye.at[0], at[1] - eye.at[1], at[2] - eye.at[2]};
        float apart = std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        if (apart <= always) return true;
        float facing = to[0] * eye.look[0] + to[1] * eye.look[1] + to[2] * eye.look[2];
        if (apart <= sight && facing > cone * apart) return true;
    }
    return false;
}

int scaled(int count, int rate, float roll, int room) {
    if (count <= 0 || rate <= 0) return 0;
    float wanted = count * rate / 100.f;
    int out = (int)wanted + (roll < wanted - std::floor(wanted) ? 1 : 0);
    return rate > 100 ? std::min(out, std::max(count, room)) : out;
}

bool sweep(Cursor& c, int most, int budget, const std::function<int()>& count, const Visit& expire, const Visit& trim) {
    if (count() <= most) c.trim = 0;
    for (int i = 0; i < budget && count() > most; i++) {
        if (c.trim >= count()) {
            c.trim = 0;
            break;
        }
        if (!trim(c.trim)) c.trim++;
    }
    for (int i = 0; i < budget && count() > 0; i++) {
        if (c.age >= count()) {
            c.age = 0;
            return true;
        }
        if (!expire(c.age)) c.age++;
    }
    return false;
}
}
