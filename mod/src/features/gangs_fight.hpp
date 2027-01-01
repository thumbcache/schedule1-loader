#pragma once
#include "gangs_core.hpp"

namespace gangs {
enum class Scene { Corner, Challenge, Robbers, Raid };
enum class Stage { Standing, Warned, Fighting, Over };
enum class Act { None, Warn, Angry, Attack, Won, Lost, Left };

struct Eye {
    int standing = 0, total = 0;
    float closest = 1e9f;
    bool hurt = false, down = false, busy = false;
};
struct Fight {
    Scene scene = Scene::Corner;
    Stage stage = Stage::Standing;
    float clock = 0, away = 0, rest = 0;
    int warnings = 0;
};

inline constexpr float warnAt = 8, leaveAt = 15, meetAt = 20, fleeAt = 60, warnTime = 10, fleeTime = 12, longest = 300;
inline constexpr float hostileHeat = 20;

Act step(Fight& f, const Eye& e, float heat, float dt);
}
