#pragma once
#include "camera_math.hpp"
#include "loot_core.hpp"
#include "robbery.hpp"

namespace panes { struct Body; }

namespace robbery::loot {
std::vector<Place> places(const std::vector<Person>& people);
bool witnessed(Spot at);
void feel(Place& car, camera::V eye, camera::V way);
void doors(const Ledger& l, Spot me);
void face(int key, int side);
int driverAimedAt(const Frame& f, const std::vector<Place>& places);
void answer(int car, const std::string& line, bool flees);
bool takeKeys(int car);
bool crouched(const Frame& f);
Object* doorOf(int home);
Object* carBy(int key);
bool brokenPane(int key, Spot me, panes::Body*& body, int& site);
void holdDoor(int home);
void clear();
void rows(bool& cars, bool& homes);
}
