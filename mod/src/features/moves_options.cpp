#include "moves_options.hpp"
#include "common.hpp"
#include "moves.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>

namespace moves {
Options opt;
std::atomic<bool> hosting{true}, ruled{false};
std::atomic<float> hostChance{0};
static constexpr const char* key = "leet.moves";

static std::filesystem::path file() { return gameDir() + L"leet-movement.ini"; }

template <class F> static void entries(F&& each) {
    each("own_steps", opt.gaits), each("slide", opt.slide), each("climb_over", opt.climb), each("hands_on_ladders", opt.hands), each("camera_tilt", opt.tilt);
    each("tackle", opt.tackle), each("tackle_chance", opt.chance);
}

void loadOptions() {
    std::ifstream f(file());
    std::map<std::string, std::string> found;
    for (std::string line; std::getline(f, line);)
        if (auto eq = line.find('='); eq != std::string::npos) found[line.substr(0, eq)] = line.substr(eq + 1);
    entries([&](const char* name, auto& value) {
        if (auto it = found.find(name); it != found.end()) value = (std::decay_t<decltype(value.load())>)std::atof(it->second.c_str());
    });
    opt.tilt = std::clamp(opt.tilt.load(), 0.f, 1.f), opt.chance = std::clamp(opt.chance.load(), 0.1f, 1.f);
}

void saveOptions() {
    std::ofstream f(file());
    entries([&](const char* name, auto& value) { f << name << '=' << value.load() << '\n'; });
}

Rule ruleNow(bool host) {
    hosting = host;
    if (host) {
        static std::string sent;
        char text[32];
        snprintf(text, sizeof text, "1 %d %.2f", opt.tackle ? 1 : 0, opt.chance.load());
        static ULONGLONG checked;
        if (ULONGLONG now = GetTickCount64(); sent != text || now - checked > 2000) {
            checked = now;
            if (servers::shared(key) != text) servers::share(key, text);
            sent = text;
        }
        ruled = true, hostChance = opt.tackle ? opt.chance.load() : 0;
        return {opt.tackle, opt.chance};
    }
    int version = 0, on = 0;
    float chance = 0;
    bool known = sscanf(servers::shared(key).c_str(), "%d %d %f", &version, &on, &chance) == 3 && version == 1 && chance >= 0;
    ruled = known, hostChance = known && on ? std::min(chance, 1.f) : 0;
    return known ? Rule{on == 1, std::min(chance, 1.f)} : Rule{};
}

static bool tick(const char* label, std::atomic<bool>& value) {
    bool on = value;
    if (!ui::gameTick(label, on)) return false;
    value = on;
    return true;
}

static bool percent(const char* label, std::atomic<float>& value, float least) {
    std::atomic<float> shown{value * 100};
    if (!ui::gameSlider(label, shown, least, 100, "%.0f%%")) return false;
    value = shown / 100;
    return true;
}

static void saveLater(bool now) {
    static bool changed;
    changed |= now;
    if (changed && !ImGui::IsMouseDown(0)) saveOptions(), changed = false;
}

void drawRules() {
    if (hosting) {
        bool changed = tick("Police can tackle you when you run", opt.tackle);
        ImGui::BeginDisabled(!opt.tackle);
        changed |= percent("Chance of a tackle", opt.chance, 10);
        ImGui::EndDisabled();
        ui::hintText("The tackle rule is the same in all your worlds.");
        saveLater(changed);
        return;
    }
    std::atomic<bool> on{hostChance > 0};
    std::atomic<float> chance{hostChance.load()};
    ImGui::BeginDisabled();
    tick("Police can tackle you when you run", on);
    if (on) percent("Chance of a tackle", chance, 10);
    ImGui::EndDisabled();
}

void drawSettings() {
    bool changed = tick("Several ways of walking, running and jumping", opt.gaits);
    changed |= tick("Slide when you crouch while sprinting", opt.slide);
    changed |= tick("Climb over low walls and ledges", opt.climb);
    changed |= tick("Put both hands on ladders", opt.hands);
    changed |= percent("Camera tilt while moving", opt.tilt, 0);
    ui::hintText("Walk towards a wall and jump to climb over it. On a ladder you put away what you hold.");
    saveLater(changed);
}
}
