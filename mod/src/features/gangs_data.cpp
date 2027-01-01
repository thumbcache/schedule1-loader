#include "gangs_core.hpp"

namespace gangs {
const std::vector<Street>& streets = *new std::vector<Street>{
    {"Motel Row", 0, {{-55.9f, 0.1f, 104.4f}, {-45.9f, 0.1f, 95.1f}, {-32.1f, 0, 113.1f}, {-44.1f, 0.1f, 75.1f}}},
    {"Pizza Steps", 0, {{-25.1f, -3.9f, 124.4f}, {-21.9f, -3.9f, 145.9f}, {-33.9f, -3.9f, 160.9f}, {-48.4f, -4, 148.9f}}},
    {"Tattoo Alley", 1, {{-138.9f, -3.9f, 73.1f}, {-131.4f, -4, 93.1f}, {-143.4f, -3.8f, 114.4f}}},
    {"The Court", 1, {{-108.4f, -3.8f, 125.4f}, {-108.9f, -3.8f, 112.6f}}},
    {"West Park", 1, {{-110.4f, -3.9f, 54.4f}, {-136.9f, -3.9f, 41.6f}, {-97.4f, -4, 60.1f}}},
    {"Diner Block", 2, {{-11.9f, 0.1f, 34.1f}, {1.9f, 0.1f, 24.1f}, {-13.9f, 0.1f, 8.1f}}},
    {"Casino Strip", 2, {{7.6f, 0.1f, 92.9f}, {-10.1f, 0.1f, 88.6f}, {8.1f, 0.1f, 64.9f}}},
    {"Post Row", 2, {{47.4f, 0, -5.1f}, {3.1f, 0.1f, -9.9f}, {39.9f, 0.1f, -42.1f}}},
    {"Court Square", 2, {{71.4f, 0, 24.6f}, {80.1f, 0, 36.4f}, {80.4f, 0, -20.9f}}},
    {"Container Yard", 3, {{-47.9f, -2.4f, -67.9f}, {-54.6f, -2.5f, -84.9f}, {-54.4f, -2.5f, -55.9f}}},
    {"Pawn Corner", 3, {{-62.1f, -2.5f, 42.4f}, {-75.1f, -2.4f, 40.6f}, {-33.9f, -2.5f, 32.1f}}},
    {"Bait Wharf", 3, {{-73.4f, -2.4f, -49.6f}, {-94.4f, -2.2f, -42.1f}, {-74.9f, -2.4f, -29.9f}}},
    {"The Overpass", 4, {{-7.6f, 0, -98.1f}, {-10.4f, 0.2f, -115.6f}, {14.6f, 0, -77.9f}}},
    {"Green Hill", 4, {{91.6f, 3.6f, -53.9f}, {75.6f, 4, -77.9f}, {105.1f, 4, -74.9f}}},
    {"Park End", 4, {{91.4f, 4.1f, -112.4f}, {83.4f, 4, -122.4f}, {111.1f, 4, -112.4f}}},
    {"French Wharf", 5, {{46.6f, 0.1f, 100.9f}, {41.6f, 0.2f, 74.4f}, {66.1f, 0.1f, 63.6f}}},
    {"Graveyard Hill", 5, {{124.1f, 0.1f, 26.1f}, {136.1f, 0, 31.1f}, {123.6f, 0.1f, 22.9f}, {108.9f, 0, 69.6f}}},
};

const Crew crewList[crews] = {
    {"The Tidemen", "Tidemen", 0x2FA7A0, 9, "This is Tidemen ground. Keep walking.", "You were told once.", "This street is ours now.", "You want it back? Come and take it."},
    {"Rust Row", "Rust Row", 0xD07A35, 3, "You lost? Rust Row starts here.", "Wrong street, wrong day.", "Pack up. Rust Row is moving in.", "Finders keepers."},
    {"The Velvets", "Velvets", 0x9A5CC6, 6, "Members only on this block, friend.", "Show this one the door.", "We are here about the lease.", "What bag? I see no bag."},
};

const char* const regionNames[regionCount] = {"Northtown", "Westville", "Downtown", "Docks", "Suburbia", "Uptown"};
const int regionPay[regionCount] = {30, 35, 50, 45, 55, 70};
}
