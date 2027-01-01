#include "market_core.hpp"

namespace market {
const std::vector<Good>& goods() {
    static const std::vector<Good> all = {
        {"leet_part_holo", "Holographic Sight", "Wide window, quick to aim.", Kind::Part, 1050, 45, 2},
        {"leet_part_scope4", "4x Scope", "For distance.", Kind::Part, 2600, 35, 1},
        {"leet_part_suppressor", "Suppressor", "Keeps shots from being heard far away.", Kind::Part, 2400, 35, 2},
        {"leet_part_laser", "Laser", "Better aim from the hip.", Kind::Part, 950, 45, 2},
        {"leet_part_scope2", "2x Scope", "A bit closer.", Kind::Part, 1250, 40, 1},
        {"leet_part_magazine", "Extended Magazine", "Room for more rounds.", Kind::Part, 700, 50, 3},
        {"leet_part_stock", "Padded Stock", "Soaks up the kick.", Kind::Part, 1100, 35, 1},
        {"leet_break_tools", "Break-in Tools", "For doors that should stay shut.", Kind::Part, 650, 70, 1},
        {"leet_box_pistol", "Box of Pistol Rounds", "70 rounds, no questions.", Kind::Ammo, 210, 85, 3},
        {"leet_box_shells", "Box of Shotgun Shells", "25 shells, no questions.", Kind::Ammo, 130, 75, 3},
        {"leet_box_revolver", "Box of Revolver Rounds", "36 rounds, no questions.", Kind::Ammo, 65, 65, 3},
        {"leet_lmg", "Light Machine Gun", "Nobody asks where it came from.", Kind::Gun, 21000, 12, 1},
        {"leet_sniper", "Sniper Rifle", "Barely used.", Kind::Gun, 16000, 15, 1},
        {"leet_bullpup", "Bullpup SMG", "Short and quick.", Kind::Gun, 9500, 22, 1},
        {"leet_carbine", "Tactical Carbine", "Fell off a truck.", Kind::Gun, 11000, 22, 1},
        {"leet_snub", "Snub Revolver", "Fits in a pocket.", Kind::Gun, 2200, 35, 2},
        {"car_shitbox", "Stolen Shitbox", "Runs. Keep it away from the police.", Kind::Car, 2700, 40, 1},
        {"car_veeper", "Stolen Veeper", "Still smells of parcels.", Kind::Car, 4900, 32, 1},
        {"car_bruiser", "Stolen Bruiser", "The owner is still looking for it.", Kind::Car, 6600, 26, 1},
        {"car_dinkler", "Stolen Dinkler", "Bed is empty. Mostly.", Kind::Car, 8200, 22, 1},
        {"car_hounddog", "Stolen Hounddog", "Paint it before you drive it far.", Kind::Car, 13500, 14, 1},
        {"car_cheetah", "Stolen Cheetah", "Everybody saw this one leave.", Kind::Car, 21500, 9, 1},
        {"leet_crate_small", "Mixed Crate", "Three things, parts or ammo. No choosing.", Kind::Crate, 900, 70, 2},
    };
    return all;
}
}
