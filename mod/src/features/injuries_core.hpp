#pragma once
#include "use_math.hpp"
#include <string>
#include <vector>

namespace injuries {
using use::Q;
using use::V;

enum Kind { Bruise, Bleeding, Arm, Leg, Ribs, KindCount };
enum Treatment { Bandage, Splint, Painkillers, Kit, TreatmentCount };

struct Wound {
    float left = 0;
    bool treated = false;
    bool on() const { return left > 0; }
};
struct Body {
    Wound wounds[KindCount];
    float pills = 0;
    bool any() const;
    bool hurts() const;
};

struct Course { const char *key, *name; float minutes, faster, from, most; };
extern const Course courses[KindCount];

constexpr float leastSpeed = 3.5f;
float severityOf(float speed);
float damageOf(float speed, float strength);
float chanceOf(Kind kind, float severity, float strength);
unsigned hurt(Body& body, float severity, float strength, const float (&rolls)[KindCount]);

void heal(Body& body, float minutes);

struct Plan {
    bool useful = false, limb = false;
    std::string reason;
};
Plan planOf(const Body& body, Treatment treatment);
float treat(Body& body, Treatment treatment);

struct Effects {
    float speed = 1, limp = 0, shake = 0, reload = 1, stamina = 1, drain = 0;
    bool noSprint = false, winded = false;
};
Effects effectsOf(const Body& body);
constexpr float leastHealth = 15;
float bleed(float health, float drain, float minutes);

struct Breath {
    float air = 1;
    bool out = false;
    bool step(bool sprinting, bool weak, float dt);
};

struct Swing { float yaw = 0, pitch = 0; };
Swing shakeAt(float time, float amount, bool aiming);
Swing limpAt(float stride, float amount);
float limpPace(float stride, float amount);

std::string write(const Body& body, int minute);
bool read(const std::string& text, Body& body, int& minute);
std::string remaining(const Wound& wound, Kind kind);

struct Box { V centre; Q facing; V half; };
struct Person { V feet, speed; float height = 1.85f, radius = 0.35f; };
struct Strike { bool hit = false; float speed = 0; V way, at; };

class Contact {
public:
    Strike see(const Box& box, const Person& person, float dt);
    void forget() { *this = {}; }
    V speed() const;

private:
    struct Sample { float age; V at; };
    std::vector<Sample> trail;
    Box last;
    V before, peak;
    float peakAge = 0;
    bool known = false, inside = false;
    void follow(const Box& box, float dt);
};
}
