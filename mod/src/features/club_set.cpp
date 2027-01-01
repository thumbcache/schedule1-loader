#include "club.hpp"
#include "places_build.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>

namespace club {
static places::Place& place = *new places::Place;
static places::Built& built = *new places::Built;
static bool read, good;

static bool load() {
    if (read) return good;
    read = true;
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"club" / L"club.txt");
    good = in && places::parse(in, place);
    logf("club: %s", good ? "the room is ready to be built" : "club.txt is missing or damaged, the club stays closed");
    return good;
}

static void glow(float seconds) {
    static float last;
    bool moving = options.moving;
    if (std::fabs(seconds - last) < 0.04f) return;
    last = seconds;
    for (size_t i = 0; i < built.lamps.size() && i < place.lamps.size(); i++) {
        if (!il::alive(built.lamps[i].object)) continue;
        bool party = place.lamps[i].angle > 0;
        float power = place.lamps[i].strength * (moving && party ? 0.65f + 0.35f * std::sin(seconds * 2.1f + (float)i * 1.57f) : 0.8f);
        il::call(built.lamps[i].object, "set_intensity", {&power});
    }
}

bool setTick(bool wanted, float seconds) {
    if (!wanted) {
        clearSet();
        return false;
    }
    if (!load() || built.failed) return false;
    if (built.done) return places::lamps(place, built, 1), glow(seconds), true;
    places::buildStep(place, built);
    if (built.done || built.failed) logf("club: the room %s", built.done ? "is up" : "could not be built");
    return built.done;
}

void clearSet() {
    if (built.step) places::remove(built);
}
}
