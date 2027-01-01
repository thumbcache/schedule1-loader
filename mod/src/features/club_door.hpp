#pragma once
#include "club_prompt.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include <atomic>

namespace nights {
struct Travel {
    std::atomic<float> left{0};
    Vec3 to;
    void go(Vec3 where);
    void tick(float dt);
    bool busy() const { return left > 0; }
    void curtain() const;
};
struct Prompt {
    il::Held root, interact;
    std::string name, text;
    Vec3 at, size;
    float reach = 0, looked = 0;
    Press press;
    Often refusals, covered;
    bool make(const char* name, Vec3 at, Vec3 size, float reach);
    void say(const std::string& line);
    bool used(const Frame& f, bool here = true);
    void refused(const std::string& why);
    void show(bool on);
    void remove();
};
void drawPrompt();
struct Music {
    il::Held clip, voice;
    bool searched = false, playing = false;
    void play(bool on, const char* name, Vec3 at, float loud, float closest, float furthest);
    void remove();
};
Vec3 feet(const Frame& f);
void placeNow(const Frame& f, Vec3 at);
bool talking(const Frame& f);
}
