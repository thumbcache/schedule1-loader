#include "guests_core.hpp"

namespace guests {
const Place places[placeCount] = {
    {Post::Wheel, 24.79f, 93.71f, 270, "wheel1"}, {Post::Wheel, 24.79f, 94.29f, 270, "wheel2"}, {Post::Wheel, 24.33f, 95.13f, 180, "wheel3"}, {Post::Wheel, 23.75f, 95.13f, 180, "wheel4"}, {Post::Wheel, 23.17f, 95.13f, 180, "wheel5"},
    {Post::Slots, 21.98f, 95.68f, 0, "slot1"}, {Post::Slots, 23.48f, 95.68f, 0, "slot2"}, {Post::Slots, 24.98f, 95.68f, 0, "slot3"},
    {Post::Cards, 18.76f, 94.55f, 270, "cards1"}, {Post::Cards, 16.24f, 94.55f, 90, "cards2"}, {Post::Cards, 12.75f, 93.18f, 0, "cards3"}, {Post::Cards, 12.75f, 95.78f, 180, "cards4"},
    {Post::Bar, 17.62f, 88.08f, 180, "bar1"}, {Post::Bar, 18.26f, 88.08f, 180, "bar2"}, {Post::Bar, 15.46f, 88.08f, 180, "bar3"},
    {Post::Wall, 20.50f, 96.28f, 180, "wall1", true}, {Post::Wall, 15.24f, 91.00f, 90, "wall2", true}, {Post::Wall, 20.02f, 86.50f, 270, "wall3", true},
    {Post::Wall, 20.02f, 89.45f, 270, "wall4", true}, {Post::Wall, 15.96f, 96.46f, 180, "wall5", true}, {Post::Wall, 13.40f, 96.46f, 180, "wall6", true},
    {Post::High, 10.80f, 90.38f, 225, "high1"}, {Post::High, 9.94f, 88.14f, 0, "high2"}, {Post::High, 12.18f, 85.78f, 315, "high3"},
};

bool yields(int place) { return places[place].post == Post::Slots || places[place].post == Post::Wheel; }
bool inLane(float x, float z) { return (x > 20.9f && x < 26 && z > 94.9f && z < 96.9f) || (x > 24.7f && x < 26 && z > 92.7f && z < 96.9f); }
bool within(float x, float z) { return (x > 14.5f && x < 20.4f && z > 85.2f && z < 91.2f) || (x > 8.7f && x < 26.4f && z >= 91.2f && z < 96.9f); }
}
