#pragma once
#include "roulette_view.hpp"

namespace roulette {
inline constexpr int sideTall = 5, sideMost = 60;

struct SideBet {
    int guest = 0, spot = 0, slot = 0, colour = 0, count = 0, amount = 0;
    P3 from;
};
class Side {
public:
    bool put(int guest, int spot, int amount, const Limits& l, const Slip& player, const P3* from = nullptr);
    void away(int guest);
    void trim(const Slip& player, const Limits& l);
    void clear();
    void wipe();
    bool step(float dt, bool held, bool seated, const Limits& l);
    std::vector<Pile> piles() const;
    int chips() const;
    const std::vector<SideBet>& bets() const { return laid; }
    int round = 1;
    Countdown call;

private:
    struct Guest { int id = 0, colour = 0; bool gone = false; };
    std::vector<SideBet> laid;
    std::vector<Guest> guests;
    int colourOf(int guest);
};
int sideRoom(const Slip& player, const Limits& l);
}
