#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace seasons {
enum class Season { Spring, Summer, Autumn, Winter, Count };
enum class Kind { None, Lawn, Blades, Leaf, Pine, Road, Walk, Roof, Dirt };
constexpr int lasts = 7;
Season seasonOf(int day);
const char* nameOf(Season s);
const char* newsOf(Season s);

Kind kindOf(const std::string& material);
Kind layerKind(const std::string& layer);
struct Tint { float r = 1, g = 1, b = 1, a = 1; };
struct Slots { const char *picture, *tint; };
std::vector<Slots> slotsOf(Kind kind, const std::string& material);

struct Dye { const char* name; Tint to; };
std::vector<Dye> dyesOf(Kind k, Season s);
bool changes(Kind k, Season s);
float coverOf(Kind k);
Tint tintFor(Kind k, Season s, Tint was);
void repaint(std::vector<uint8_t>& rgba, int wide, int high, Kind k, Season s, Tint was);

float rainWeight(Season s, float rain, float storm);
float snowfall(int day, float hour, float cloudy, float foggy, float rainy);

struct V3 { float x = 0, y = 0, z = 0; };
constexpr int flakes = 2400, leaves = 90, cells = 24;
constexpr float span = 36, tall = 18, cell = span / cells;
struct Roofs {
    float high[cells * cells];
    int where[cells * cells][2];
    Roofs();
    bool stale(int i, V3 eye, int& gx, int& gz) const;
    void set(int i, int gx, int gz, float y);
    bool under(V3 p) const;
};
void fall(std::vector<V3>& points, const Roofs& roofs, V3 eye, V3 right, V3 up, float time, float amount, bool leaf);
}
