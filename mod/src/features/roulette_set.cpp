#include "places_build.hpp"
#include "roulette.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>

namespace roulette {
namespace {
struct Part { places::Place place; places::Built built; };
struct Stand {
    Part table, rotor, ball;
    Desk3 space;
    bool read = false, good = false;
};
}
static Stand* stands = new Stand[2];

static std::filesystem::path assetFile(const wchar_t* file) { return std::filesystem::path(gameDir()) / L"leet-assets" / L"roulette" / file; }
static bool parse(const wchar_t* file, places::Place& out) {
    std::ifstream in(assetFile(file));
    return in && places::parse(in, out);
}

static void measure() {
    static bool done;
    if (std::exchange(done, true)) return;
    std::ifstream in(assetFile(L"measures.txt"));
    if (!in || !readMeasures(in, made)) logf("roulette: the measures of the table are missing or damaged");
}

static bool load(int i) {
    Stand& d = stands[i];
    if (d.read) return d.good;
    d.read = true;
    measure();
    d.good = parse(i ? L"high.txt" : L"hall.txt", d.table.place) && parse(L"rotor.txt", d.rotor.place) && parse(L"ball.txt", d.ball.place);
    d.good &= d.table.place.lane[0] > 0.3f && d.table.place.lane[0] < 2;
    if (!d.good) return logf("roulette: the files of table %d are missing or damaged", i), false;
    const places::Place& p = d.table.place;
    d.space = {{p.at.x, p.at.y, p.at.z}, p.yaw + made.turn, p.lane[0]};
    P3 wheel = d.space.out({made.wheelX, made.wheelHigh, made.wheelZ});
    d.rotor.place.at = d.ball.place.at = {wheel.x, wheel.y, wheel.z};
    return true;
}

static bool build(Part& p, float scale) {
    if (p.built.done) return true;
    bool off = false;
    places::buildStep(p.place, p.built);
    if (!p.built.done) return false;
    Vec3 size{scale, scale, scale};
    if (scale != 1) il::call(places::transformOf(p.built.root.object), "set_localScale", {&size});
    if (il::alive(p.built.label.object)) il::call(p.built.label.object, "SetActive", {&off});
    return true;
}

static void move(Stand& d, float turned, P3 at) {
    Object *rotor = places::transformOf(d.rotor.built.root.object), *ball = places::transformOf(d.ball.built.root.object);
    if (!rotor || !ball) return;
    float half = (d.space.yaw + made.wheelTurn) * 0.00872665f - std::remainder(turned, 6.2831853f) / 2;
    Quat q{0, std::sin(half), 0, std::cos(half)};
    il::call(rotor, "set_localRotation", {&q});
    Vec3 place = vec(d.space.out(at));
    il::call(ball, "set_position", {&place});
}

bool deskTick(int i, bool wanted, float rotor, P3 ball) {
    Stand& d = stands[i];
    if (!wanted) {
        for (Part* p : {&d.table, &d.rotor, &d.ball})
            if (p->built.step) places::remove(p->built);
        return false;
    }
    if (!load(i) || d.table.built.failed || d.rotor.built.failed || d.ball.built.failed) return false;
    bool was = d.ball.built.done;
    if (!build(d.table, 1) || !build(d.rotor, d.space.scale) || !build(d.ball, d.space.scale)) {
        if (d.table.built.failed || d.rotor.built.failed || d.ball.built.failed) logf("roulette: table %d could not be built", i);
        return false;
    }
    if (!was) logf("roulette: table %d is up", i);
    places::lamps(d.table.place, d.table.built, 1);
    move(d, rotor, ball);
    return true;
}

bool deskPlace(int i, Vec3& at, float& yaw) {
    if (!load(i)) return false;
    at = places::vec(stands[i].table.place.at), yaw = stands[i].table.place.yaw;
    return true;
}
bool deskSpace(int i, Desk3& out) {
    if (!load(i)) return false;
    out = stands[i].space;
    return true;
}

void clearDesks() {
    for (int i = 0; i < 2; i++) deskTick(i, false, 0, {});
}
}
