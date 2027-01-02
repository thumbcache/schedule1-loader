#include "traffic_core.hpp"
#include <algorithm>

namespace traffic {
const std::vector<std::string>& levelNames() {
    static const std::vector<std::string> names = {"Game's own", "Light", "Normal", "Busy"};
    return names;
}

int wanted(Level level, int hour) {
    static constexpr int most[] = {0, 3, 5, carsMost};
    int full = most[std::clamp((int)level, 0, (int)Level::Count - 1)];
    bool rush = (hour >= 7 && hour < 10) || (hour >= 16 && hour < 19), night = hour >= 23 || hour < 6;
    return !full ? 0 : rush ? full : night ? std::max(1, full / 3) : std::max(1, full * 3 / 4);
}

Do step(Car& car, const Look& look, float dt) {
    if (!look.alive) return Do::Remove;
    car.age += dt;
    if (look.player) return Do::Release;
    if (!car.aboard) {
        if (look.seated) return car.aboard = true, Do::Route;
        if (car.age <= boardMost) return Do::Nothing;
        return look.hidden ? Do::Remove : Do::Release;
    }
    if (!look.driver) return Do::Release;
    if (look.hidden && look.watcher > farAway) return Do::Remove;
    car.still = look.speed < 1.5f ? car.still + dt : 0;
    car.idle = look.going ? 0 : car.idle + dt;
    if (car.still > stuckMost && look.hidden) return Do::Remove;
    if (look.left < close || car.idle > 3) {
        car.idle = 0;
        if (car.leaving && look.hidden) return Do::Remove;
        if (car.legs > 0) return car.legs--, Do::Route;
        return car.leaving = true, Do::Leave;
    }
    if (car.still >= backMost && look.room && look.going) return car.still = 0, car.backs++, Do::Back;
    if (int((car.still - dt) / waitMost) != int(car.still / waitMost)) return car.leaving ? Do::Leave : Do::Route;
    return Do::Nothing;
}

int pick(const std::vector<int>& weights, unsigned roll) {
    int sum = 0;
    for (int w : weights) sum += std::max(w, 0);
    if (!sum) return -1;
    int left = int(roll % (unsigned)sum);
    for (size_t i = 0; i < weights.size(); i++)
        if ((left -= std::max(weights[i], 0)) < 0) return (int)i;
    return -1;
}

int weightOf(const std::string& code) { return code == "shitbox" ? 5 : code == "dinkler" ? 3 : code == "hounddog" ? 2 : code == "veeper" ? 3 : 2; }
}
