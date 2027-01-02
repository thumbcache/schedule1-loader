#pragma once
#include "game.hpp"
#include "glass_cut.hpp"
#include "il2cpp.hpp"
#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace panes {
enum Flag { Open = 1, Double = 2, Breakable = 4 };
enum State { Whole, Cracked, Broken, Boarded };

struct Pane {
    uint8_t flags = 0, owner = 0;
    Vec3 normal;
    float depth = 0;
    std::vector<Vec3> rim, skin;
    std::vector<Vec2> uv;
    std::vector<uint16_t> tris;
};
struct Step { uint16_t name, index; };
struct Ref {
    std::vector<Step> path;
    uint8_t slot = 0, materials = 0;
    bool moves = false;
    Vec3 at;
};
struct Group {
    Vec3 centre;
    float radius = 0;
    std::vector<Ref> refs;
    std::vector<Pane> panes;
};
struct Mould {
    std::string mesh;
    int vertices = 0;
    std::vector<uint8_t> slots;
    std::vector<Pane> panes;
};
struct Data {
    std::vector<std::string> names;
    std::vector<Group> groups;
    std::vector<Mould> moulds;
    uint32_t print = 0;
};
const Data& data();
void letThrough(const std::vector<std::pair<int, int>>& panes);
bool parse(const std::vector<char>& file, Data& out);

float dot(Vec3 a, Vec3 b);
Vec3 cross(Vec3 a, Vec3 b);
float length(Vec3 v);
Vec3 unit(Vec3 v);
Quat times(Quat a, Quat b);
Vec3 turned(Quat q, Vec3 v);
Vec3 unturned(Quat q, Vec3 v);

struct Flat {
    Vec3 origin, u, v, n;
    float depth = 0;
    cut::Shape rim;
    std::vector<Vec2> uv;
    std::vector<Vec3> skin;
    std::vector<uint16_t> tris;
    Vec3 at(cut::P p, float out = 0) const;
    float lift(cut::P p) const;
    cut::P flatten(Vec3 p) const;
};
Flat flatten(const Pane& pane, Vec3 scale);

struct Pose {
    Vec3 at;
    Quat turn;
    Vec3 out(Vec3 p) const { return at + turned(turn, p); }
    Vec3 in(Vec3 p) const { return unturned(turn, p - at); }
};

struct Hole { cut::P at; uint8_t x = 0, y = 0; bool shot = false; };
static constexpr size_t mostHoles = 8;
struct Site {
    uint8_t behind = 0;
    const Pane* pane = nullptr;
    Flat flat;
    int owner = 0;
    cut::Make make = cut::Make::Plain;
    State state = Whole;
    std::vector<Hole> holes;
    cut::P hit;
    float strain = 0;
    int since = 0;
    uint8_t kind = 0, cover = 0;
    int8_t shop = -1;
    bool door = false, shut = false;
    DWORD guessed = 0, foreign = 0, asked = 0, bumped = 0;
};
bool meets(const Flat& flat, const Pose& pose, bool both, Vec3 start, Vec3 way, float range, float& farness, cut::P& at);
bool strain(Site& site, cut::P at, float strength, bool shot = false);
float toughness(const Site& site);
Quat facing(Vec3 u, Vec3 v, Vec3 n);
bool sameHoles(const std::vector<Hole>& a, const std::vector<Hole>& b);
float bulletStrength(float damage);
float swingStrength(float damage, bool blunt);
float fistStrength(float power);
float bumpStrength(float mass, float speed);
struct Mark { bool thing = false; int id = 0, pane = 0; uint8_t x = 0, y = 0; char state = 0; };
std::string packMark(const Mark& mark);
bool readMark(const std::string& text, size_t& at, Mark& mark);
std::string packNumber(int value, int digits);
int readNumber(const std::string& text, size_t at, int digits);
void squeeze(const cut::Shape& rim, cut::P at, uint8_t& x, uint8_t& y);
cut::P unsqueeze(const cut::Shape& rim, uint8_t x, uint8_t y);

struct Part {
    il::Held transform, renderer, material;
    int slot = 0;
    bool moves = false;
};
struct Body {
    int group = -1, id = -1;
    il::Held thing;
    std::vector<Part> parts;
    std::vector<Site> sites;
    std::vector<il::Held> overlays;
    DWORD built = 0;
    bool failed = false, hidden = false, stale = false, room = false;
    ~Body();
};

struct Sheet;
Class* engineClass(const char* name);
Object* transformOf(Object* component);
Object* component(Object* transform, const char* type);
Pose poseOf(Object* transform);
void destroy(Object* o);

Body* scenery(int group);
bool unbuilt(int group);
Body* thing(Object* thing, int id);
bool present(Body& b, int part);
Pose frameOf(Body& b, int owner);
void redraw(Body& b);
void mend(Body& b);
void forget();
std::vector<std::unique_ptr<Body>>& bodies();
uint32_t seedOf(const Body& b, int site);
Object* hang(Object* parent, const Sheet& sheet, const std::vector<Object*>& materials);

inline bool boarded(const Site& site) { return site.state == Boarded; }
inline bool holeOpen(const Site& site) { return site.state == Broken; }
bool boarded(int group, int pane);
bool holeOpen(int group, int pane);
struct Seen { int group = -1, pane = -1; State state = Whole; Vec3 middle, normal; bool moves = false; };
bool paneNear(Vec3 at, float reach, Seen& seen);
struct Target { bool any = false, car = false; int group = -1; Vec3 at, out; };
Target aimed(float range);
bool smash(Vec3 at);

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);

enum Look { Clear, Tinted, Hollow, Scratch, Edge, Frost, Dust, Slat, Metal, Linen, Wine = Linen + 5, Moss = Wine + 5, Shade = Moss + 5, LookCount };
uint8_t behindOf(const Flat& flat, int group);
struct Sheet {
    std::vector<Vec3> points, normals;
    std::vector<Vec2> uv;
    std::vector<std::vector<int>> faces;
    void triangle(int part, Vec3 a, Vec3 b, Vec3 c, Vec3 n);
    void plate(int part, int edge, const std::vector<Vec3>& front, Vec3 n, float thick);
};
void drawSite(Sheet& sheet, const Site& site, const Pose& pose, uint32_t seed, bool hidden);

struct Clump {
    Vec3 at, speed, spin;
    Quat turn;
    float wait = 0, floor = -1e30f, size = 0;
    bool asked = false, whole = true;
};
struct Shard {
    Vec3 at, speed, spin, face, off, want{0, 1, 0};
    Quat turn;
    float floor = -1e30f, size = 0, reach = 0, lift = 0.004f;
    int clump = -1;
    uint8_t bounces = 0;
    bool chip = false, asked = false, down = false, still = false;
};
struct Landing { Vec3 at; float size = 0; int count = 0; };
struct Swarm {
    Sheet base;
    std::vector<int> of;
    std::vector<Shard> shards;
    std::vector<Clump> clumps;
    Vec3 origin, wall, wallFace;
    float floor = -1e30f, reach = 1;
    bool walled = false;
    int still = 0;
    bool resting() const { return still == (int)shards.size(); }
    void step(float dt, Landing& landed);
    void pose(Vec3* points, Vec3* normals) const;
    Sheet posed() const;
};
struct Blow { cut::P at; Vec3 push; float force = 3; uint32_t seed = 0; int wanted = 40; bool open = true; };
Swarm swarmOf(const Site& site, const Pose& pose, const Blow& blow);

Object* meshOf(const Sheet& sheet);
Object* pointsOf(const std::vector<Vec3>& points);
bool fill(Object* mesh, const Sheet& sheet);

Object* look(int which);
Object* ownCopy(int which);
void fade(Object* material, int which, float alpha);

void burst(const Site& site, const Pose& pose, const Blow& blow);
void fly(float dt, const Pose& eye);
void clearShards();
int liveShards();

enum class Noise { Hole, Crack, Small, Big, Fall, Crunch, Knock, Splinter, Thump, Rip, Count };
void play(Noise noise, Vec3 at, float loud, float size = 1);
bool blocked(Vec3 a, Vec3 b);
std::vector<Object*> around(Vec3 at, Vec3 half, Quat turn, int mask);
void quiet();
void warm();
}
