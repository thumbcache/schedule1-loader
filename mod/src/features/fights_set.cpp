#include "fights.hpp"
#include "places_build.hpp"
#include <filesystem>
#include <fstream>

namespace fights {
static places::Place& place = *new places::Place;
static places::Built& built = *new places::Built;
static bool read, good;

static bool load() {
    if (read) return good;
    read = true;
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"fights" / L"court.txt");
    good = in && places::parse(in, place);
    logf("fights: %s", good ? "the court is ready to be set up" : "court.txt is missing or damaged, no lamps and no ring");
    return good;
}

bool setTick(bool wanted, int) {
    if (!wanted) {
        clearSet();
        return false;
    }
    if (!load() || built.failed) return false;
    if (built.done) return places::lamps(place, built, 1), true;
    places::buildStep(place, built);
    if (built.done) drawChalk(places::transformOf(built.root.object), places::vec(places::transformOf(built.root.object), "get_position"));
    if (built.done || built.failed) logf("fights: the court %s", built.done ? "is up" : "could not be set up");
    return built.done;
}

void clearSet() {
    if (built.step) places::remove(built);
}
}
