#pragma once
#include "use_math.hpp"
#include <istream>
#include <set>
#include <string>
#include <vector>

namespace breakage {
using use::V;
struct Piece { std::string mesh; V at, size; float mass = 1; bool stays = false; std::vector<std::string> paints; };
struct Kind { std::string name, sound, inside; int hits = 1; float fit[12] = {}; V size; std::vector<Piece> pieces; };
struct Thing { int kind = -1; V at; float yaw = 0, size = 1; std::string path; V box; int triangles = 0, room = -1, lamp = -1, solid = -1; };

bool parse(std::istream& in, Kind& out);
std::vector<Thing> things(std::istream& in, const std::vector<Kind>& kinds);
std::vector<Thing> indoors(std::istream& in, const std::vector<Kind>& kinds);

struct Pose { V at, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}; };
Pose fitted(const Pose& node, const float (&m)[12]);
V to(const Pose& p, V in);
V from(const Pose& p, V at);
V turnInto(const Pose& p, V way);
Pose inBox(const Thing& t, V kindSize);
std::vector<V> copies(const Thing& t, V kindSize);
std::vector<int> cutOut(const std::vector<V>& points, std::vector<int>& corners, V middle, V size);
bool hit(const Pose& p, V size, V eye, V way, float range, float& away);
bool touches(const Pose& p, V size, V middle, float radius);
V thrown(V piece, V blow, V way, float strength, unsigned roll);
int hitsOf(float strength);

std::string pack(int day, int most, const std::set<int>& broken);
bool read(const std::string& text, int most, int& day, std::set<int>& broken);
constexpr int mostPieces = 60;
}
