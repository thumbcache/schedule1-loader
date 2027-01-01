#include "club_core.hpp"
#include <algorithm>
#include <cstdio>
#include <sstream>

namespace club {
bool openAt(int clock) { return clock >= 2000 || clock < 400; }
int nightOf(int day, int clock) { return clock < 1200 ? day - 1 : day; }

bool newNight(Night& n, int night, int bounty, const Dice& dice) {
    if (night <= n.night) return false;
    n = {};
    n.night = night;
    float chance = std::min(0.45f, 0.12f + (float)bounty / 5000);
    if (dice() < chance) n.spy = std::min(int(dice() * buyers), buyers - 1);
    return true;
}

Door knock(const Night& n, bool open, float cash, int stars) {
    if (!open) return {false, 0, "Closed. Come back between 8 pm and 4 am."};
    if (n.barred) return {false, 0, "Not tonight. You know why."};
    if (stars > 0) return {false, 0, "The police are after you. Not in here."};
    int pay = n.entries ? 0 : cover;
    if (cash < (float)pay) return {false, 0, "It is $" + std::to_string(cover) + " to get in."};
    return {true, pay, pay ? "Enjoy your night." : "Welcome back."};
}
void entered(Night& n) { n.entries++; }

float factorOf(const Night& n, int buyer) {
    static constexpr float offers[buyers] = {1.2f, 1.35f, 1.25f, 1.45f, 1.3f, 1.4f};
    return buyer < 0 || buyer >= buyers ? 0 : offers[(buyer + std::max(0, n.night)) % buyers] - 0.1f * (float)n.bought[buyer];
}
bool wants(const Night& n, int buyer) { return !n.barred && buyer >= 0 && buyer < buyers && n.bought[buyer] < eachBuys; }

float riskOf(const Night& n, float away, bool looks) {
    float close = away < bouncerSees && looks ? 0.75f : away < bouncerSees ? 0.3f : 0;
    return std::min(0.9f, 0.02f + close + n.heat * 0.3f);
}

Sold sold(Night& n, int buyer, int price, float away, bool looks, const Dice& dice) {
    if (!wants(n, buyer) || price <= 0) return {};
    float risk = riskOf(n, away, looks);
    n.bought[buyer]++, n.sales++, n.earned += price;
    n.heat = std::min(1.f, n.heat + 0.16f);
    if (buyer == n.spy) return n.barred = true, Sold{true, Catch::Police};
    if (dice() >= risk) return {true, Catch::None};
    if (n.warnings++ == 0) return {true, Catch::Warned};
    n.barred = true;
    return {true, n.heat > 0.6f && dice() < 0.4f ? Catch::Police : Catch::Out};
}

void cool(Night& n, float seconds) { n.heat = std::max(0.f, n.heat - seconds / 420); }

std::string pack(const Night& n) {
    std::ostringstream s;
    s << "1 " << n.night << ' ' << n.entries << ' ' << n.sales << ' ' << n.earned << ' ' << n.warnings << ' ' << n.spy << ' ' << n.barred << ' ' << int(n.heat * 1000);
    for (int b : n.bought) s << ' ' << b;
    return s.str();
}

bool unpack(const std::string& text, Night& out) {
    std::istringstream s(text);
    Night n;
    int version = 0, barred = 0, heat = 0;
    if (!(s >> version >> n.night >> n.entries >> n.sales >> n.earned >> n.warnings >> n.spy >> barred >> heat) || version != 1) return false;
    for (int& b : n.bought)
        if (!(s >> b) || b < 0 || b > eachBuys) return false;
    if (n.entries < 0 || n.sales < 0 || n.warnings < 0 || n.spy < -1 || n.spy >= buyers || heat < 0 || heat > 1000) return false;
    n.barred = barred != 0, n.heat = (float)heat / 1000;
    out = n;
    return true;
}
}
