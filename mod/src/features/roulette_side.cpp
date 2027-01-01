#include "roulette_side.hpp"
#include <algorithm>

namespace roulette {
int sideRoom(const Slip& player, const Limits& l) {
    int most = 0;
    for (auto& c : player) most += std::min(tallest, c.amount / l.chips[0]);
    return std::clamp(mostChips - mostWon - mostPaid * paidTall - most, 0, sideMost);
}

int Side::colourOf(int guest) {
    bool taken[colours]{};
    for (auto& g : guests) {
        if (g.id == guest) return g.gone = false, g.colour;
        taken[g.colour] = true;
    }
    for (int i = 0; i < colours; i++)
        if (!taken[i]) return guests.push_back({guest, i, false}), i;
    return -1;
}

int Side::chips() const {
    int all = 0;
    for (auto& b : laid) all += b.count;
    return all;
}

bool Side::put(int guest, int spot, int amount, const Limits& l, const Slip& player, const P3* from) {
    if (spot < 0 || spot >= (int)spots().size() || amount <= 0 || amount > l.most || amount % l.chips[0]) return false;
    int all = amount, unit = l.chips[0], count = 1 + (amount >= unit * 5) + (amount >= unit * 10) + (amount >= unit * 50);
    SideBet* same = nullptr;
    for (auto& b : laid)
        if (b.guest == guest) {
            all += b.amount;
            if (b.spot == spot) same = &b;
        }
    if (all > l.most || chips() + count > sideRoom(player, l) || (same && same->count + count > sideTall)) return false;
    int slot = 0;
    while (!same && std::any_of(laid.begin(), laid.end(), [&](const SideBet& b) { return b.spot == spot && b.slot == slot; })) slot++;
    if (!same && slot >= sideSlots(spot)) return false;
    int colour = colourOf(guest);
    if (colour < 0) return false;
    if (same) return same->count += count, same->amount += amount, true;
    std::vector<P3> places = standing(0, 1);
    P3 start = from ? *from : places[(size_t)colour % places.size()];
    start = {std::clamp(start.x, -2.f, 2.f), 0.05f, std::clamp(start.z, -2.f, 2.f)};
    for (auto& b : laid)
        if (b.guest == guest) start = b.from;
    laid.push_back({guest, spot, slot, colour, count, amount, start});
    return true;
}

void Side::away(int guest) {
    bool lies = std::any_of(laid.begin(), laid.end(), [&](const SideBet& b) { return b.guest == guest; });
    for (auto& g : guests) g.gone |= g.id == guest;
    if (!lies) std::erase_if(guests, [&](const Guest& g) { return g.id == guest; });
}
void Side::trim(const Slip& player, const Limits& l) {
    for (int room = sideRoom(player, l); chips() > room;) laid.pop_back();
}
void Side::clear() {
    laid.clear(), call.stop(), round++;
    std::erase_if(guests, [](const Guest& g) { return g.gone; });
}
void Side::wipe() { guests.clear(), clear(); }

bool Side::step(float dt, bool held, bool seated, const Limits& l) {
    if (seated || laid.empty()) return call.stop(), false;
    if (!call.on && !held) call.changed(l.least, l, true);
    return call.step(dt, held);
}

std::vector<Pile> Side::piles() const {
    std::vector<Pile> out;
    for (auto& b : laid) out.push_back({b.spot, b.slot, b.colour, b.count, b.from});
    return out;
}
}
