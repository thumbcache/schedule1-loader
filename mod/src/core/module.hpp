#pragma once
#include "common.hpp"
#include <vector>

struct Object;

struct Frame {
    Object* player = nullptr;
    Object* camera = nullptr;
    Object* move = nullptr;
    Object* inventory = nullptr;
    Object* gun = nullptr;
    float dt = 0, seconds = 0;
    bool host = false, focused = false, covered = false, paused = false;
};

struct Module {
    const char* name;
    void (*load)() = nullptr;
    void (*save)() = nullptr;
    void (*menu)() = nullptr;
    void (*enter)(const Frame&) = nullptr;
    void (*tick)(const Frame&) = nullptr;
    void (*leave)() = nullptr;
    void (*draw)() = nullptr;
    void (*settings)() = nullptr;
    bool (*covers)() = nullptr;
    void (*close)() = nullptr;
    bool (*key)(int vk) = nullptr;
    void (*demo)() = nullptr;
};

namespace modules {
const std::vector<const Module*>& all();
bool covers();
bool closeTop();
bool key(int vk);
}
