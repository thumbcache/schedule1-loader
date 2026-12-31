#pragma once
#include <string>
#include <vector>

namespace rules {
enum class Arrest { Normal, Carried, Everything, Count };
enum class Death { Normal, Respawn, RespawnLoseCarried, Count };

struct World {
    Arrest arrest = Arrest::Normal;
    Death death = Death::Normal;
    std::string outfit;
};

const World& now();
}

namespace outfits {
std::vector<std::string> names();
bool wear(const std::string& name);
}
