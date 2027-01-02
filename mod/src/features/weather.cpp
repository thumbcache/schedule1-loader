#include "game.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "seasons.hpp"
#include "style.hpp"
#include "weather_core.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>

namespace weather {
static std::atomic<int> mix{0};
static std::atomic<bool> dirty{false}, hosting{false};
static std::mutex lock;
static std::string today;
static std::map<std::string, float>& own = *new std::map<std::string, float>;
static il::Held manager;
static bool begun;
static int applied = -1, inSeason = -2;

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-weather.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("mix=", 0) == 0) mix = std::clamp(std::atoi(line.c_str() + 4), 0, (int)Mix::Count - 1);
}
static void save() { std::ofstream(file()) << "mix=" << mix << '\n'; }

static std::string idOf(Object* sequence) { return il::alive(sequence) ? il::text(il::call(sequence, "get_Id")) : ""; }
static std::string current() { return idOf(il::get<Object*>(manager.object, "_currentWeatherSequence", nullptr)); }

static bool find() {
    if (il::alive(manager.object)) return true;
    Object* found = il::singleton(il::cls("ScheduleOne.Weather", "EnvironmentManager"));
    manager.set(il::alive(found) ? found : nullptr);
    return manager.object != nullptr;
}

static int weigh(Mix m, int season) {
    int count = 0;
    for (Object* entry : il::list(il::get<Object*>(manager.object, "_dailyWeatherSequences", nullptr))) {
        std::string id = entry ? idOf(il::get<Object*>(entry, "Sequence", nullptr)) : "";
        if (!daily(id)) continue;
        float base = own.try_emplace(id, il::get<float>(entry, "Weight", 1.f)).first->second;
        const Day* d = dayOf(id);
        float turn = season < 0 || !d ? 1 : seasons::weigh(season, d->rain, d->storm);
        count += il::write(entry, "Weight", weightOf(m, id, base) * turn);
    }
    return count;
}

static void choose() {
    int want = mix, season = seasons::current();
    if (applied == want && inSeason == season) return;
    std::string before = current();
    if (before.empty()) return;
    int count = weigh((Mix)want, season);
    bool again = !begun && want && daily(before);
    begun = true, applied = want, inSeason = season;
    if (again) il::call(manager.object, "SetRandomWeatherSequence");
    logf("weather: %s, %d kinds of day set, today %s", mixNames()[(size_t)want].c_str(), count, current().c_str());
}

static void forget() {
    manager.set(nullptr);
    own.clear(), begun = false, applied = -1, inSeason = -2, hosting = false;
    std::lock_guard g(lock);
    today.clear();
}

static void enter(const Frame&) { forget(); }

static void tick(const Frame& f) {
    static DWORD last;
    if (dirty.exchange(false)) save();
    hosting = f.host;
    if (GetTickCount() - last < 1000 || !f.host || !il::alive(f.player)) return;
    last = GetTickCount();
    if (!find()) return;
    choose();
    std::string line = lineOf(current());
    std::lock_guard g(lock);
    today = line;
}

static void leave() {
    if (il::alive(manager.object) && applied >= 0) weigh(Mix::Own, -1);
    forget();
}

static void settings() {
    int now = mix;
    if (ui::gameDropdown("Weather", mixNames(), now)) mix = std::clamp(now, 0, (int)Mix::Count - 1), dirty = true;
    std::string line;
    {
        std::lock_guard g(lock);
        line = today;
    }
    if (!line.empty()) ui::hintText(("Today: " + line + ".").c_str());
    ui::hintText("How often fog, rain and storms come. A change counts from the next morning. In a shared game everyone gets the host's weather.");
}

static void demo() {
    std::lock_guard g(lock);
    today = lineOf("foggytoheavyrain");
}
}

extern const Module weatherModule;
const Module weatherModule{.name = "Weather", .load = weather::load, .save = weather::save, .enter = weather::enter, .tick = weather::tick, .leave = weather::leave, .settings = weather::settings, .demo = weather::demo};
