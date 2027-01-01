#include "loot_world.hpp"
#include "style.hpp"

namespace robbery::loot {
void rows(bool& cars, bool& homes) {
    ui::gameTick("Cars can be robbed", cars);
    ui::gameTick("Houses can be broken into", homes);
    ui::hintText("Four cars and two houses a day. Crouch at a front door to work on it, standing still knocks as usual.");
}
}
