#pragma once
#include "camera_cast.hpp"
#include "module.hpp"
#include "toll_rescue.hpp"
#include <atomic>

namespace toll {
struct Options {
    std::atomic<int> mode{Rules::Full};
    std::atomic<float> strength{100}, weave{100};
    std::atomic<bool> fits{true};
};
extern Options opt;

struct Friend {
    uint64_t id = 0;
    std::string name;
    V at;
    float away = 99;
    bool here = false;
    Report report;
};

namespace share {
std::vector<Friend>& tick(const Frame& f, const Report& mine);
uint64_t self();
long long number();
void clear();
}

namespace items {
inline constexpr const char *naloxone = "leet_naloxone", *kit = "leet_first_aid_kit";
int count(const std::string& id);
std::string held();
bool useUp(const std::string& id);
}

namespace walk {
void tick(const Frame& f, const Loads& loads, bool allowed);
void kick(const Frame& f, float strength);
void steer(const Frame& f, Stage stage);
void begin();
void leave();
}

namespace wake {
void remember(const Frame& f);
void rouse(const Frame& f, bool alone);
void forget();
}

struct View {
    std::string title, under, tip, helpTip;
    float strength = 0;
    bool sick = false, cure = false, helpHold = false, deadly = false;
    std::string cureText;
    float progress = 0;
    std::string friends;
};
void show(View view);
void draw();
bool peopleNear(const Frame& f, V at);
}
