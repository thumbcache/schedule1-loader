#pragma once
#include "attach_stage.hpp"
#include "il2cpp.hpp"
#include "market_core.hpp"
#include "module.hpp"
#include <memory>

struct Object;

namespace market {
struct Fact { std::string name, value; };
struct Details {
    std::string more;
    std::vector<Fact> facts;
    std::vector<std::string> inside;
};
struct Shown { std::string id, name, about, icon; Kind kind; int left; float price; Details details; };
struct Parcel { std::string name, status; bool done; };
struct View {
    std::vector<Shown> stock;
    std::vector<Parcel> parcels;
    int days = 0;
    float balance = 0;
    bool ready = false, good = true;
    std::string note;
};
std::shared_ptr<const View> view();
void order(const std::string& id, float price);

struct Screen { bool open = false, known = false; float x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
Screen screen();
bool measure(Object* home, const Frame& f, Screen& s);
void* makeIcon(Object* home, const char* file, const char* name, il::Held& out);
bool iconPressed(void* which);
void forgetIcon(void* which);
void phoneTick(const Frame& f);
void phoneLeave();
void closeApp();
void inspect(const std::string& id, const attach::stage::Pose& pose);
Details detailsOf(const Good& good);
void lookTick(const Frame& f);
void lookLeave();
void draw();

bool yardFull();
bool dropCar(const std::string& code);
void carsTick(Board& board, bool host, bool open, int day, float dt);
Board forFriends(const Board& board);
bool isHotCar(const Board& board, Object* car, bool host);
void stealCar(Board& board, Object* car, int day);
bool hotCar(Object* car);
void carsLeave();

void share(const Board& board);
bool receive(Board& board);
struct Ask { uint64_t who = 0; std::string id; float price = 0; };
void ask(const std::string& id, float price);
std::vector<Ask> asked();
void reply(uint64_t who, const std::string& text);
bool answer(std::string& text);
uint64_t me();
void clearShare();

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
