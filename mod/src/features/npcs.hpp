#pragma once
#include "game.hpp"
#include <functional>
#include <string>
#include <vector>

struct Object;

namespace npcs {
using Id = uint32_t;

enum class Look { Any, Casual, Worker, Office, Party, Street, Tough, Crew1, Crew2, Crew3, Masked1, Masked2, Masked3, Guard1, Guard2, Guard3, Swat, Courier, Medic, Cash, Count };
enum class Sex { Any, Male, Female };
enum class End { Killed, KnockedOut, Removed };

struct Spec {
    std::string name;
    Vec3 place;
    float yaw = 0;
    Look look = Look::Any;
    Sex sex = Sex::Any;
    uint32_t seed = 0;
    float health = 0;
};

struct Choice {
    std::string text;
    std::function<void()> picked;
};

bool ready();
Id spawn(const Spec& spec);
void remove(Id id);

bool exists(Id id);
bool arrived(Id id);
Vec3 placeOf(Id id);
Object* object(Id id);

bool talk(Id id, const std::string& line, const std::vector<Choice>& choices = {});
void silence(Id id);
bool say(Id id, const std::string& line, float seconds = 4);

enum class Kind { Game, Passer, Busy };
Kind kindOf(Object* npc);
bool holdUp(Object* npc, float seconds);
bool sendOff(Object* npc, Vec3 to);
std::vector<Object*> wearing(Look look);
bool doorway(Vec3 around, float least, float most, Vec3& at);

bool addChoice(Object* npc, const std::string& text);
bool choicePicked(Object* npc);
void dropChoices();

bool wait(Id id);
bool walk(Id id, Vec3 to, bool run = false);
bool follow(Id id, Object* target = nullptr);
bool flee(Id id);
bool fight(Id id, Object* target = nullptr);
bool leave(Id id);
bool act(Id id, const std::string& what, Vec3 at, float yaw);

void whenOver(Id id, std::function<void(End)> done);

struct Sale { std::string name; int price = 0; };
Sale saleFor(float factor);
bool sellOne(const Sale& sale, float factor);
}
