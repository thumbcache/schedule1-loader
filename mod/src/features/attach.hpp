#pragma once
#include <string>

namespace gunpose { struct Hold; }

namespace attach {
struct Effect {
    float aimedSpread = 1, hipSpread = 1;
    float climb = 1, side = 1, kick = 1, sway = 1;
    float aimTime = 1, reload = 1;
    float damage = 1, range = 1;
    float noise = 1;
    float zoom = 1;
    int magazine = 0;
    float sightUp = 0, sightRear = 0;
    bool laser = false;
};

std::string gunOf(const std::string& id);
bool fitted(const std::string& id);
Effect effectOf(const std::string& id);
gunpose::Hold holdFor(const std::string& id, const gunpose::Hold& bare);
const char* donorFor(const std::string& id);
}
