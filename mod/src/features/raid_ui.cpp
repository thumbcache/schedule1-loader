#include "defence.hpp"
#include "hud_line.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <mutex>

namespace defence {
using namespace ui;
static std::mutex guard;
static RaidSeen seenNow;
static constexpr unsigned red = 0xFF6161, green = 0x54E717;

void setRaid(const RaidSeen& seen) {
    std::lock_guard g(guard);
    seenNow = seen;
}

static std::string clockText(float seconds) {
    int s = std::max(0, (int)std::ceil(seconds));
    char out[16];
    snprintf(out, sizeof out, "%d:%02d", s / 60, s % 60);
    return out;
}
static std::string many(int n, const char* one, const char* more) { return std::to_string(n) + " " + (n == 1 ? one : more); }

static std::string detail(const RaidSeen& r) {
    using heist::Phase;
    if (r.over) return r.lost.empty() ? "Nothing is missing" : "Taken: " + r.lost;
    if (r.coming) return many(r.people, "robber", "robbers") + " on the way, " + clockText(r.left);
    std::string crew = many(r.standing ? r.standing : r.people, "robber", "robbers");
    if (r.phase == Phase::Door && r.left > 0) return crew + ", door holds " + clockText(r.left);
    if (r.bags) return crew + ", carrying " + many(r.bags, "bag", "bags");
    return crew;
}

static void box(const RaidSeen& r) {
    std::string line = r.over ? "Raid on " + r.name + " is over. " + detail(r) : "Raid on " + r.name + ": " + detail(r);
    if (hudline::want("raid", line)) return;
    Slot s = slot("raid", ui::Place::Top, {measure(line.c_str(), 16.6f).x + 40 * G, 25 * G}, 55);
    if (!s) return;
    hudText(hudShade(s, 0.34f), {s.at.x + s.size.x / 2, s.at.y + s.size.y / 2}, line, 16.6f, r.over && r.lost.empty() ? green : red, 0.5f);
    endHudBox();
}

static bool sampled(RaidSeen& r) {
    static std::string way;
    static bool asked;
    if (!asked) {
        asked = true;
        char text[16] = "";
        GetEnvironmentVariableA("LEET_RAID", text, sizeof text);
        way = text;
        GetEnvironmentVariableA("LEET_DEFENCE", text, sizeof text);
        if (way.empty() && std::string(text) == "raid") way = "coming";
    }
    if (way.empty()) return false;
    using heist::Phase;
    static const std::string names[] = {"coming", "door", "inside", "leaving", "fleeing", "over"};
    int step = int(std::find(std::begin(names), std::end(names), way) - std::begin(names));
    if (step > 5) step = std::min(5, (int)(ImGui::GetTime() / 3));
    static const Phase phases[] = {Phase::Coming, Phase::Door, Phase::Inside, Phase::Leaving, Phase::Fleeing, Phase::Over};
    r = {};
    r.on = true, r.phase = phases[step], r.name = "Barn", r.people = 6, r.standing = step > 2 ? 4 : 6, r.bags = step == 2 ? 1 : step > 2 ? 3 : 0;
    r.coming = step == 0, r.left = step == 0 ? 92 : 38, r.over = step == 5, r.away = step == 4 ? 143 : 86, r.turn = step == 4 ? 2.3f : 0.5f;
    r.shown = step != 4, r.x = 0.62f, r.y = 0.55f, r.line = r.over ? "They got away" : heist::lineOf(r.phase), r.lost = r.over ? "12 OG Kush, 8 Green Crack" : "";
    return true;
}

void raidDraw() {
    RaidSeen r;
    if (!sampled(r)) {
        std::lock_guard g(guard);
        r = seenNow;
    }
    if (!r.on || screen().open) return;
    box(r);
}
}
