#pragma once
#include <string>
#include <vector>

namespace carsound {
struct Loop { std::string voice, file; float rpm; };
std::vector<Loop> readLoops(const std::string& text);

struct Engine {
    const char *id, *voice;
    float idle, redline;
    int gears;
    float loud, pops, turbo;
};
const Engine& engineOf(const std::string& id);

enum class Map { Factory, Sport, Bangs, Race };

struct Input {
    float speed = 0, top = 120, throttle = 0, dt = 0;
    bool running = false;
    Map map = Map::Factory;
    int stage = 0;
};

struct Shot { float loud = 0, pitch = 1; bool release = false, start = false; };

struct State {
    float rpm = 0, load = 0, cut = 0, was = 0, lastSpeed = 0, boost = 0;
    int gear = 0;
    int bangs = 0;
    float nextBang = 0, rest = 0, shiftRest = 0, crank = 0, flare = 0, flutter = 0, drift = 0;
    bool ran = false;
    unsigned seed = 1;
};

float gearTop(const Engine& engine, int gear, float top);
std::vector<Shot> step(State& state, const Engine& engine, const Input& input);

struct Mix { int low = -1, high = -1; float lowLoud = 0, highLoud = 0, lowPitch = 1, highPitch = 1, pull = 1; };
Mix mixOf(const std::vector<Loop>& loops, const State& state, const Engine& engine);

float windOf(float speed);
struct Tyres { float squeal = 0, squealPitch = 1, scrub = 0, road = 0, roadPitch = 1, wet = 0, wetPitch = 1; };
Tyres tyresOf(float speed, float slide, int sliding, float rain);
}
