#include "attach_core.hpp"

namespace attach {
const std::vector<Part>& parts() {
    static const std::vector<Part> all = {
        {"leet_part_reddot", "Red Dot Sight", "A bright dot instead of iron sights. Aimed shots land closer together. The gun swings a little more.", "reddot", Sight, 'r', 350, false,
         {.aimedSpread = 0.88f, .sway = 1.05f}},
        {"leet_part_holo", "Holographic Sight", "A wide window with a ring and a dot. Quick to aim and tighter than a red dot, but heavier.", "holo", Sight, 'h', 700, true,
         {.aimedSpread = 0.84f, .sway = 1.1f, .aimTime = 0.9f}},
        {"leet_part_scope2", "2x Scope", "Doubles what you see when you aim. Slower to raise and wider from the hip.", "scope2", Sight, '2', 900, false,
         {.aimedSpread = 0.78f, .hipSpread = 1.1f, .sway = 1.12f, .aimTime = 1.2f, .zoom = 2}},
        {"leet_part_scope4", "4x Scope", "Four times closer. Made for distance and in the way up close.", "scope4", Sight, '4', 1800, true,
         {.aimedSpread = 0.65f, .hipSpread = 1.25f, .sway = 1.2f, .aimTime = 1.45f, .zoom = 4}},
        {"leet_part_suppressor", "Suppressor", "People only hear the shot when they are close. Bullets hit a little softer and do not reach as far.", "suppressor", Muzzle, 's', 1600, true,
         {.climb = 0.95f, .sway = 1.1f, .damage = 0.92f, .range = 0.9f, .noise = 0.3f}},
        {"leet_part_compensator", "Compensator", "Pushes the muzzle back down after each shot. Louder for everybody around you.", "compensator", Muzzle, 'c', 450, false,
         {.climb = 0.72f, .side = 0.8f, .kick = 0.85f, .noise = 1.3f}},
        {"leet_part_magazine", "Extended Magazine", "A longer magazine base with room for more rounds. Reloading takes longer.", "magazine", Magazine, 'e', 500, false,
         {.sway = 1.06f, .reload = 1.18f}},
        {"leet_part_foregrip", "Angled Foregrip", "Keeps the front hand locked in place, so the gun drifts less to the side. A bit slower to aim.", "foregrip", Grip, 'g', 380, false,
         {.climb = 0.9f, .side = 0.65f, .aimTime = 1.1f}},
        {"leet_part_laser", "Laser", "Puts a red point where the gun is aimed. Better from the hip, and slower to raise.", "laser", Laser, 'l', 650, true,
         {.hipSpread = 0.7f, .aimTime = 1.08f, .laser = true}},
        {"leet_part_stock", "Padded Stock", "Soaks up the kick and steadies the shot. Heavy, so the gun moves slower.", "stock", Stock, 'k', 800, false,
         {.aimedSpread = 0.92f, .climb = 0.8f, .kick = 0.65f, .aimTime = 1.18f}},
        {"leet_finish_nickel", "Brushed Nickel", "Bright bare metal with a soft shine.", "", Finish, 'n', 350, false, {}},
        {"leet_finish_blue", "Deep Blue Steel", "Dark polished steel with a blue tone.", "", Finish, 'b', 300, false, {}},
        {"leet_finish_gold", "Gold Plate", "Real plating on all the metal. Nobody will miss it.", "", Finish, 'g', 2500, false, {}},
        {"leet_finish_desert", "Desert Paint", "Flat sand coloured paint over the whole gun.", "", Finish, 'd', 180, false, {}},
        {"leet_finish_olive", "Olive Paint", "Flat green paint over the whole gun.", "", Finish, 'o', 180, false, {}},
        {"leet_finish_black", "Matte Black", "Flat black paint over the whole gun.", "", Finish, 'k', 180, false, {}},
        {"leet_finish_walnut", "Dark Walnut", "The wood stained dark and oiled.", "", Finish, 'w', 220, false, {}},
        {"leet_finish_ash", "Pale Ash", "The wood stripped back to a light tone.", "", Finish, 'a', 220, false, {}},
    };
    return all;
}

const Coat* coatOf(char letter) {
    static const std::vector<Coat> list = {
        {'n', false, {true, false, 0.50f, 0.49f, 0.47f, 0.95f}, {}},
        {'b', false, {true, false, 0.12f, 0.13f, 0.155f, 1.25f}, {}},
        {'g', false, {true, false, 0.70f, 0.54f, 0.29f, 1.2f}, {}},
        {'d', false, {true, true, 0.42f, 0.33f, 0.215f, 0.3f}, {true, true, 0.38f, 0.295f, 0.19f, 0.28f}},
        {'o', false, {true, true, 0.17f, 0.185f, 0.105f, 0.3f}, {true, true, 0.15f, 0.165f, 0.09f, 0.28f}},
        {'k', false, {true, true, 0.05f, 0.05f, 0.052f, 0.34f}, {true, true, 0.042f, 0.042f, 0.044f, 0.3f}},
        {'w', true, {}, {true, false, 0.15f, 0.08f, 0.045f, 1.1f}},
        {'a', true, {}, {true, false, 0.55f, 0.41f, 0.26f, 0.95f}},
    };
    for (auto& c : list)
        if (c.letter == letter) return &c;
    return nullptr;
}

static constexpr float reflexUp = 0.0175f, reflexRear = -0.012f;

static std::vector<Look> small() { return {{'r', "reflex", reflexUp, reflexRear}}; }
static std::vector<Look> all() { return {{'r', "reddot", 0.032f, -0.032f}, {'h', "holo", 0.030f, -0.030f}, {'2', "scope2", 0.036f, -0.062f}, {'4', "scope4", 0.040f, -0.098f}}; }
static std::vector<Look> some(const char* letters) {
    std::vector<Look> found;
    for (auto& l : all())
        for (const char* c = letters; *c; c++)
            if (l.letter == *c) found.push_back(l);
    return found;
}

const std::vector<Seat>& seats() {
    static const std::vector<Seat> list = {
        {"m1911", Sight, "Slide", {0, 0.0665f, -0.052f}, 0, "", small(), {"RearSight"}},
        {"m1911", Muzzle, "1911", {0, 0.0575f, 0.1095f}, 0, "", {{'s', "can_pistol", 0.122f}, {'c', "brake_pistol", 0.036f}}, {}},
        {"m1911", Magazine, "Magazine", {0, 0, 0}, 0, "", {{'e', "mag_m1911"}}, {}, 4},
        {"m1911", Laser, "1911", {0, 0.0276f, 0.044f}, 0, "", {{'l', "laser"}}, {}},

        {"revolver", Sight, "Revolver", {0, 0.0747f, 0.005f}, 0, "plate", small(), {}},
        {"revolver", Muzzle, "Revolver", {0, 0.0562f, 0.1205f}, 0, "", {{'c', "brake_pistol", 0.036f}}, {}},
        {"revolver", Laser, "Revolver", {0, 0.0383f, 0.0635f}, 0, "", {{'l', "laser"}}, {}},

        {"leet_snub", Sight, "Revolver", {0, 0.0715f, -0.008f}, 0, "plate", small(), {}},
        {"leet_snub", Laser, "Revolver", {0, 0.0412f, 0.055f}, 0, "", {{'l', "laser"}}, {}},

        {"leet_heavy_pistol", Sight, "Slide", {0, 0.058f, -0.022f}, 0, "plate", small(), {}},
        {"leet_heavy_pistol", Muzzle, "1911", {-0.0005f, 0.046f, 0.1008f}, 0, "", {{'s', "can_pistol", 0.122f}, {'c', "brake_pistol", 0.036f}}, {}},
        {"leet_heavy_pistol", Magazine, "1911", {0, 0, 0}, 0, "", {{'e', "mag_heavy"}}, {}, 4},

        {"leet_compact", Sight, "Slide", {0, 0.0614f, -0.050f}, 0, "", small(), {"leet sight"}},
        {"leet_compact", Muzzle, "1911", {0, 0.05f, 0.0828f}, 0, "", {{'s', "can_pistol", 0.122f}, {'c', "brake_pistol", 0.036f}}, {}},
        {"leet_compact", Magazine, "Magazine", {0, 0, 0}, 0, "", {{'e', "mag_compact"}}, {}, 6},
        {"leet_compact", Laser, "1911", {0, 0.0214f, 0.046f}, 0, "", {{'l', "laser"}}, {}},

        {"leet_smg", Sight, "1911", {0, 0.0868f, -0.012f}, 0, "riser", small(), {}},
        {"leet_smg", Muzzle, "1911", {0, 0.0574f, 0.1874f}, 0, "", {{'s', "can_pistol", 0.122f}, {'c', "brake_pistol", 0.036f}}, {}},
        {"leet_smg", Magazine, "Magazine", {0, 0, 0}, 0, "", {{'e', "mag_smg"}}, {}, 10, 0.030f},

        {"leet_bullpup", Sight, "1911", {0, 0.0703f, -0.030f}, 0, "", some("rh2"), {"leet sight"}},
        {"leet_bullpup", Muzzle, "1911", {0, 0.045f, 0.1023f}, 0, "", {{'s', "can_pistol", 0.122f}, {'c', "brake_pistol", 0.036f}}, {}},
        {"leet_bullpup", Magazine, "Magazine", {0, 0, 0}, 0, "", {{'e', "mag_bullpup"}}, {}, 12, 0.036f},

        {"pumpshotgun", Sight, "shotty", {0, 0.0526f, -0.095f}, 0, "rail", some("rh"), {}},
        {"pumpshotgun", Muzzle, "shotty", {0, 0.0277f, 0.346f}, 0, "", {{'s', "can_shell", 0.176f}}, {}},
        {"pumpshotgun", Laser, "shotty", {-0.0147f, -0.001f, 0.306f}, -90, "", {{'l', "laser"}}, {}},

        {"leet_double", Sight, "leet barrel", {0, 0.0565f, -0.108f}, 0, "plate", small(), {}},

        {"leet_tactical", Sight, "shotty", {0, 0.0514f, -0.105f}, 0, "", some("rh2"), {}},
        {"leet_tactical", Muzzle, "shotty", {0, 0.028f, 0.4664f}, 0, "", {{'s', "can_shell", 0.176f}}, {}},
        {"leet_tactical", Laser, "shotty", {-0.0162f, 0, 0.396f}, -90, "", {{'l', "laser"}}, {}},
        {"leet_tactical", Stock, "shotty", {0, 0.008f, -0.224f}, 0, "", {{'k', "stock"}}, {"leet stock"}, 0, -0.444f},

        {"leet_rifle", Sight, "shotty", {0, 0.0408f, -0.130f}, 0, "rail", all(), {}},
        {"leet_rifle", Muzzle, "shotty", {0, 0.0076f, 0.3400f}, 0, "", {{'s', "can_rifle", 0.168f}}, {}},
        {"leet_rifle", Magazine, "leet mag", {0, 0, 0}, 0, "", {{'e', "mag_rifle"}}, {}, 10, 0.034f},
        {"leet_rifle", Grip, "shotty", {0, -0.0268f, 0.095f}, 0, "underrail", {{'g', "foregrip", -0.020f, 0}}, {}},
        {"leet_rifle", Laser, "shotty", {0, 0.0002f, 0.242f}, 0, "", {{'l', "laser"}}, {}},
        {"leet_rifle", Stock, "shotty", {0, -0.005f, -0.238f}, 0, "", {{'k', "stock"}}, {"leet stock"}, 0, -0.458f},

        {"leet_carbine", Sight, "shotty", {0, 0.0464f, -0.113f}, 0, "", all(), {"leet sight"}},
        {"leet_carbine", Muzzle, "shotty", {0, 0.02f, 0.340f}, 0, "", {{'s', "can_rifle", 0.168f}, {'c', "brake_rifle", 0.056f}}, {"leet muzzle"}},
        {"leet_carbine", Magazine, "leet mag", {0, 0, 0}, 0, "", {{'e', "mag_carbine"}}, {}, 10, 0.034f},
        {"leet_carbine", Grip, "shotty", {0, -0.0074f, 0.150f}, 0, "underrail", {{'g', "foregrip", -0.020f, 0}}, {}},
        {"leet_carbine", Laser, "shotty", {-0.0204f, 0.02f, 0.258f}, -90, "", {{'l', "laser"}}, {}},
        {"leet_carbine", Stock, "shotty", {0, 0.02f, -0.255f}, 0, "", {{'k', "stock"}}, {"leet stock"}, 0, -0.475f},

        {"leet_marksman", Sight, "shotty", {0, 0.0482f, -0.096f}, 0, "rail", some("r24"), {"leet sight"}},
        {"leet_marksman", Muzzle, "shotty", {0, 0.027f, 0.5915f}, 0, "", {{'s', "can_rifle", 0.168f}, {'c', "brake_rifle", 0.056f}}, {}},

        {"leet_sniper", Sight, "shotty", {0, 0.0416f, -0.073f}, 0, "", some("rh2"), {"leet sight"}},
        {"leet_sniper", Muzzle, "shotty", {0, 0.018f, 0.604f}, 0, "", {{'s', "can_rifle", 0.168f}, {'c', "brake_rifle", 0.056f}}, {"leet muzzle"}},
        {"leet_sniper", Magazine, "leet mag", {0, 0, 0}, 0, "", {{'e', "mag_sniper"}}, {}, 5, 0.024f},
        {"leet_sniper", Laser, "shotty", {-0.022f, -0.004f, 0.288f}, -90, "", {{'l', "laser"}}, {}},

        {"leet_lmg", Sight, "shotty", {0, 0.0664f, -0.040f}, 0, "", some("rh2"), {}},
        {"leet_lmg", Muzzle, "shotty", {0, 0.02f, 0.498f}, 0, "", {{'s', "can_rifle", 0.168f}, {'c', "brake_rifle", 0.056f}}, {"leet muzzle"}},
        {"leet_lmg", Laser, "shotty", {-0.0208f, 0.023f, 0.240f}, -90, "", {{'l', "laser"}}, {}},
        {"leet_lmg", Stock, "shotty", {0, 0.004f, -0.234f}, 0, "", {{'k', "stock"}}, {"leet stock"}, 0, -0.454f},

        {"leet_lever", Sight, "shotty", {0, 0.0452f, -0.115f}, 0, "rail", some("r2"), {}},
        {"leet_lever", Muzzle, "shotty", {0, 0.022f, 0.475f}, 0, "", {{'s', "can_rifle", 0.168f}}, {}},
    };
    return list;
}
}
