#pragma once

namespace security {
constexpr float hears = 45, notices = 18, gives = 60, anger = 45, back = 900;
struct Temper {
    float left = 0;
    bool hear(float away, bool seen);
    bool step(float away, bool beaten, float dt);
    bool angry() const { return left > 0; }
};
int guardsAt(int clock, int most);
}
