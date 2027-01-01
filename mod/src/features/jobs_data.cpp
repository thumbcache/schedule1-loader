#include "jobs_board.hpp"

namespace jobs {
const std::vector<Place>& places = *new std::vector<Place>{
    {"behind the western gas station", {-110.38f, -4, 54.85f}},
    {"behind Taco Ticklers", {-35.23f, 0, 84.66f}},
    {"behind the pizzeria", {-22.53f, -3.9f, 145.91f}},
    {"behind the suburbs bus stop", {111.12f, 4, -112.47f}},
    {"at the skatepark", {-45.14f, 0.1f, 74.2f}},
    {"behind the dealership", {39.76f, 0, -42.2f}},
    {"behind the thrift shop", {-32.73f, -2.4f, 16.76f}},
    {"at the south overpass", {-10.37f, 0, -115.58f}},
    {"in the alley by the law office", {81.23f, 0.09f, 67.03f}},
    {"in front of the motel", {-55.75f, 0.1f, 104.31f}},
    {"behind the diner", {-11.74f, 0.05f, 34.57f}},
    {"by the statue in the west park", {-136.83f, -3.9f, 41.51f}},
    {"next to the medical center", {108.4f, 0, 69.49f}},
    {"at the western wharf", {-136.78f, -5.3f, 19.92f}},
    {"next to the parking garage", {-10.1f, 0, 88.49f}},
    {"behind the construction site", {-143.37f, -3.9f, 114.33f}},
    {"behind the containers at the docks", {-54.58f, -2.4f, -85.19f}},
    {"next to the courthouse", {71.71f, 0.09f, 24.63f}},
    {"at the graveyard", {136.11f, 0, 31.1f}},
    {"at the basketball court", {-79.15f, -3.9f, 131.81f}},
    {"behind the green house", {75.66f, 4, -77.89f}},
    {"behind the hardware store", {123.68f, 0.1f, 22.84f}},
    {"under the west bridge", {-85.14f, -5.4f, 66.74f}},
    {"behind the casino", {8.14f, 0.1f, 92.95f}},
    {"in the residential park", {83.45f, 4, -122.29f}},
    {"behind the tattoo shop", {-138.41f, -3.9f, 73.24f}},
    {"behind the post office", {47.39f, 0, -4.88f}},
    {"behind the bait shop", {-97.3f, -2.5f, -37.24f}},
    {"at the brick warehouse by the docks", {-73.26f, -2.4f, -49.61f}},
    {"at the north waterfront", {-47.28f, -5, 164.27f}},
    {"behind the auto shop", {0.93f, 0, -5.28f}},
    {"behind the pawn shop", {-62.17f, -2.5f, 41.87f}},
    {"behind the bank", {80, 0, 36.59f}},
    {"next to the barbershop", {-29.19f, 0, 35.77f}},
    {"at the wharf by the French restaurant", {46.65f, 0, 101.49f}},
};

const std::vector<Place>& spots = *new std::vector<Place>{
    {"in the Slums Park lot", {-132.7f, -3.85f, 58.95f}, 180},
    {"in the Slums Park lot", {-141.75f, -3.85f, 58.95f}, 180},
    {"in the west Westville lot", {-160.89f, -3.85f, 89.31f}, 180},
    {"in the west Westville lot", {-163.95f, -3.85f, 89.31f}, 180},
    {"in the west Westville lot", {-169.94f, -3.85f, 89.31f}, 180},
    {"at the medical center", {114.5f, 0.1f, 63.83f}, 180},
    {"at the medical center", {117.5f, 0.1f, 63.83f}, 180},
    {"at the medical center", {120.5f, 0.1f, 63.83f}, 180},
    {"behind the pizzeria", {-27.1f, -3.9f, 140.7f}, 180},
    {"behind the pizzeria", {-32.34f, -3.9f, 140.7f}, 180},
    {"in the fast food lot", {-38.43f, 0.1f, 72.3f}, 180},
    {"at the corporate plaza", {57.23f, 0.1f, 79.61f}, 0},
    {"at the hardware store", {103.5f, 0.1f, 18}, -90},
    {"at the chemical plant", {-120.08f, -3.95f, 90.58f}, 90},
};

const std::vector<Place>& yards = *new std::vector<Place>{
    {"the Thompson yard", {-45.99f, 0, 94.93f}},
    {"the docks", {-58.68f, -2.42f, -71.45f}},
    {"the dealership lot", {36.88f, 0, -10}},
};

const std::vector<Track>& tracks = *new std::vector<Track>{
    {"Downtown loop", {{-18.4f, 0, 3}, {-18.4f, 0, 51}, {31.6f, 0, 51}, {61, 0, 51}, {91.6f, 0, 51}, {91.6f, 0, 11}, {61, 0, 11}, {31.6f, 0, 11}, {31.4f, 0, -15}, {6, 0, -32}, {-18.4f, 0.1f, -46}, {-18.4f, 0, 3}}, 392},
    {"Westville loop", {{-18.4f, 0, 100}, {-19.5f, -4, 130}, {-38, -4, 132}, {-60, -4, 128.2f}, {-85, -3.1f, 123.5f}, {-109, -4, 125.5f}, {-154, -4, 122.5f}, {-154.4f, -4, 92}, {-124, -4, 81}, {-80, -0.5f, 65.5f}, {-34.5f, 0, 51}, {-18.4f, 0, 51}, {-18.4f, 0, 100}}, 388},
    {"Across the city", {{-18.4f, 0, 15}, {-18.4f, 0, 51}, {-18.4f, 0, 90}, {-19.5f, -4, 130}, {-38, -4, 132}, {-60, -4, 128.2f}, {-85, -3.1f, 123.5f}, {-109, -4, 125.5f}, {-154, -4, 122.5f}, {-154.4f, -4, 92}, {-124, -4, 81}, {-80, -0.5f, 65.5f}, {-34.5f, 0, 51}, {31.6f, 0, 51}, {91.6f, 0, 51}, {91.6f, 0, -5}, {91.6f, 3.4f, -55}, {91.6f, 4, -105}, {43, 3.6f, -105}, {-7, 0, -104}, {-18, 0, -85}, {-18.4f, 0.1f, -46}, {-18.4f, 0, 15}}, 910},
};

const std::vector<Car>& cars = *new std::vector<Car>{
    {"shitbox", "Shitbox", 0, 0}, {"veeper", "Veeper", 20, 0}, {"bruiser", "Bruiser", 40, 1},
    {"dinkler", "Dinkler", 50, 2}, {"hounddog", "Hounddog", 70, 3}, {"cheetah", "Cheetah", 110, 5},
};

const std::vector<Runaway>& runaways = *new std::vector<Runaway>{
    {"Eddie Crane", "skipped bail", true}, {"Wanda Pike", "sold cars that were not hers", false}, {"Lenny Holt", "emptied a safe", true},
    {"Opal Reeve", "forged half the checks in town", false}, {"Curtis Boone", "ran from a court date", true}, {"Dale Mercer", "robbed a delivery van", true},
};

const Contact contacts[kinds] = {{"Odette Marsh", "Parcels"}, {"Grant Loomis", "Repossessions"}, {"Rico Vance", "Street races"}, {"Marlene Teague", "Bounties"}};
const char* const kindNames[kinds] = {"Parcel run", "Repossession", "Street race", "Bounty hunt"};
}
