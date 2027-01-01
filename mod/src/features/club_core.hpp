#pragma once
#include <functional>
#include <string>

namespace club {
inline constexpr int cover = 20, buyers = 6, eachBuys = 2, salesPerNight = buyers * eachBuys;
inline constexpr float bouncerSees = 5.5f;
using Dice = std::function<float()>;

enum class Catch { None, Warned, Out, Police };

struct Night {
    int night = -1, entries = 0, sales = 0, earned = 0, warnings = 0, spy = -1;
    int bought[buyers] = {};
    float heat = 0;
    bool barred = false;
};
struct Door { bool ok = false; int pay = 0; std::string text; };
struct Sold { bool ok = false; Catch how = Catch::None; };

bool openAt(int clock);
int nightOf(int day, int clock);
bool newNight(Night& n, int night, int bounty, const Dice& dice);
Door knock(const Night& n, bool open, float cash, int stars);
void entered(Night& n);
float factorOf(const Night& n, int buyer);
bool wants(const Night& n, int buyer);
float riskOf(const Night& n, float bouncerAway, bool bouncerLooks);
Sold sold(Night& n, int buyer, int price, float bouncerAway, bool bouncerLooks, const Dice& dice);
void cool(Night& n, float seconds);

std::string pack(const Night& n);
bool unpack(const std::string& text, Night& out);
}
