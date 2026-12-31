#include "attach_core.hpp"

namespace attach {
const std::vector<Skin>& skins() {
    static const std::vector<Skin> list = {
        {"m1911", "", {0.300f, 0.300f, 0.300f}, {0.200f, 0.200f, 0.200f}, false},
        {"revolver", "", {0.300f, 0.300f, 0.300f}, {0.200f, 0.200f, 0.200f}, false},
        {"pumpshotgun", "", {0.300f, 0.300f, 0.300f}, {0.200f, 0.200f, 0.200f}, false},
        {"leet_smg", "smg", {0.291f, 0.295f, 0.297f}, {0.131f, 0.089f, 0.069f}, true},
        {"leet_heavy_pistol", "heavy", {0.329f, 0.324f, 0.313f}, {0.292f, 0.212f, 0.145f}, true},
        {"leet_rifle", "rifle", {0.390f, 0.394f, 0.402f}, {0.365f, 0.253f, 0.166f}, true},
        {"leet_marksman", "marksman", {0.189f, 0.184f, 0.178f}, {0.410f, 0.264f, 0.167f}, true},
        {"leet_double", "double", {0.380f, 0.384f, 0.392f}, {0.348f, 0.240f, 0.157f}, true},
        {"leet_compact", "compact", {0.284f, 0.286f, 0.294f}, {0.157f, 0.157f, 0.163f}, false},
        {"leet_carbine", "carbine", {0.267f, 0.268f, 0.275f}, {0.348f, 0.297f, 0.233f}, false},
        {"leet_tactical", "tactical", {0.282f, 0.282f, 0.289f}, {0.168f, 0.168f, 0.174f}, false},
        {"leet_sniper", "sniper", {0.314f, 0.316f, 0.323f}, {0.222f, 0.224f, 0.181f}, false},
        {"leet_bullpup", "bullpup", {0.513f, 0.508f, 0.505f}, {0.057f, 0.057f, 0.058f}, false},
        {"leet_snub", "snub", {0.356f, 0.357f, 0.364f}, {0.357f, 0.247f, 0.162f}, true},
        {"leet_lmg", "lmg", {0.297f, 0.298f, 0.306f}, {0.184f, 0.185f, 0.180f}, false},
        {"leet_lever", "lever", {0.415f, 0.418f, 0.426f}, {0.357f, 0.247f, 0.162f}, true},
    };
    return list;
}
}
