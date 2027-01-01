#pragma once
#include "guests_poses.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "npcs.hpp"
#include <atomic>

namespace guests {
struct Options {
    std::atomic<bool> on{true};
    std::atomic<int> amount{1};
};
extern Options options;

struct Rig {
    static constexpr int count = moves::BoneCount;
    il::Held npc, avatar, root, agent, bone[count];
    Stance shown;
    float weight = 0, sole = moves::sizes.sole, looked = 0;
    bool whole = false, held = false;
    bool take(Object* body);
    void forget();
    bool measured(float dt);
    void hold(bool on);
    void stand(Vec3 at, float yaw, float dt);
    void wear(const Stance& want, bool on, float dt);
    void swing(const Stagger& s);
};
Vec3 placeOf(Object* transform);

struct Face {
    std::string feeling;
    bool glass = false, joint = false;
    int eyes = 0;
};
void express(const Rig& rig, Face& shown, const Face& want);
enum class Sound { Annoyed, Angry, Hurt, Snore, Surprised, Thanks };
void voice(Object* npc, Sound sound);
void aware(Object* npc, bool on);
float healthOf(Object* npc);

void wheelNow(Now& now);
void wheelPlace(int place, Vec3& at, float& yaw);
void wheelWatch(Evening& e, const Frame& f, Vec3 me);
void wheelReset();
void wheelLeave(const Evening& e);

void look(const Frame& f, const Evening& e, Vec3 me, Now& now);
void peopleTick(const Frame& f, Evening& e, const Now& now, Vec3 me);
void peopleFrame(const Frame& f, Evening& e);
void clearPeople();
bool peopleHere();
}
