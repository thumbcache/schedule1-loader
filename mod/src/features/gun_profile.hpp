#pragma once
#include <string>

struct GunProfile {
    bool automatic = false;
    float climb = 1.2f, side = 0.35f, recovery = 0.6f;
    float kickBack = 0.04f, kickUp = 3, shake = 0.3f;
    float swaySpread = 1, adsZoom = 1;
    float sightUp = 0;
};

namespace gunplay {
void setProfile(const std::string& itemId, const GunProfile& profile);
GunProfile profileOf(const std::string& itemId);
}
