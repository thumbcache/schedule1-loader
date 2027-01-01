#pragma once
#include "character.hpp"
#include "npcs.hpp"

namespace npcs {
enum class Do { Inside, Stroll, Stand, Phone, Smoke, Sit };
struct Stop { int from; Do what; Vec3 at; };
struct Wear { const char* id; character::Tint tint; };
struct Topic { const char *ask, *answer; };

struct Style {
    character::Tint skin, hair;
    float height, heavy;
    const char *face, *cut, *beard;
    float lines, tired;
    std::vector<Wear> clothes;
};

struct Named {
    const char *id, *name;
    Sex sex;
    Look look;
    bool buys;
    Style style;
    std::vector<Stop> day;
    const char *first, *night, *rain, *friendly;
    std::vector<const char*> hello;
    std::vector<Topic> topics;
    const char *wants, *thanks, *enough;
};

const std::vector<Named>& cast();
}
