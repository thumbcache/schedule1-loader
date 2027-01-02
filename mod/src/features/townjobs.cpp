#include "townjobs.hpp"
#include "beacon.hpp"
#include "style.hpp"
#include <filesystem>
#include <fstream>
#include <utility>

namespace townjobs {
static std::atomic<bool> guards{true}, couriers{true}, medics{true}, dirty{false};

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-townjobs.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("guards=", 0) == 0) guards = line != "guards=0";
        if (line.rfind("couriers=", 0) == 0) couriers = line != "couriers=0";
        if (line.rfind("medics=", 0) == 0) medics = line != "medics=0";
    }
}
static void save() { std::ofstream(file()) << "guards=" << guards << "\ncouriers=" << couriers << "\nmedics=" << medics << '\n'; }

static void tick(const Frame& f) {
    static float gathered;
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player) || f.paused) return;
    pizza::dress(f.dt), ambulance::dress(f.dt), beacon::tick(f.dt);
    if (!f.host || (gathered += f.dt) < 0.5f) return;
    float dt = std::exchange(gathered, 0.f);
    security::tick(f, guards, dt);
    pizza::tick(f, couriers, dt);
    ambulance::tick(f, medics, dt);
}
static void leave() { security::leave(), pizza::leave(), ambulance::leave(), beacon::leave(); }

static void settings() {
    bool a = guards, b = couriers, c = medics;
    if (ui::gameTick("Private security at the bank, casino and other places", a)) guards = a, dirty = true;
    if (ui::gameTick("Pizza couriers", b)) couriers = b, dirty = true;
    if (ui::gameTick("Ambulances for people who are knocked out", c)) medics = c, dirty = true;
    ui::hintText("Security guards go after anybody who robs a place close to them. In a shared game the host decides.");
}
}

extern const Module townJobsModule;
const Module townJobsModule{.name = "People at work", .load = townjobs::load, .save = townjobs::save, .tick = townjobs::tick, .leave = townjobs::leave, .settings = townjobs::settings};
