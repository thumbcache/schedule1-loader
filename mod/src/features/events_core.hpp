#pragma once

namespace events {
enum class Kind { Brawl, Snatch, Breakdown, Deal, Count };
struct Clock { float wait = 240; int last = -1; };
bool due(Clock& c, bool calm, float dt, unsigned roll);
Kind pick(Clock& c, int hour, unsigned roll);
int reward(Kind k, unsigned roll);
constexpr float longest = 240, lost = 170;
}
