#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace garage {
enum class Work { Paint, Finish, Wheels, Tint, Engine, Stash, Ecu, Repair, Count };
constexpr int workCount = (int)Work::Count;

struct Car {
    int level[(int)Work::Repair] = {};
    float damage = 0;
    int seed = 0;
    int at(Work w) const { return w == Work::Repair ? 0 : level[(int)w]; }
    bool plain() const;
};

struct Choice { const char *name, *about; float price; unsigned rgb = 0; };
const std::vector<Choice>& choices(Work work);
const char* nameOf(Work work);

struct Deal {
    int number = 0;
    std::string car;
    Work work = Work::Paint;
    int level = 0;
    float amount = 0, before = 0;
    int minute = 0;
    bool sale = false;
};

struct Book {
    int next = 1;
    std::map<std::string, Car> cars;
    std::vector<Deal> deals;
};

struct Answer { bool ok = false; std::string text; float price = 0; int number = 0; };

float repairPrice(float damage, float worth);
float priceOf(const Car& car, Work work, int level, float worth);
Answer order(Book& book, const std::string& car, Work work, int level, float shown, float worth, float balance, int minute);
std::string billOf(const Deal& deal);
int settle(Book& book, const std::function<bool(const std::string&)>& billed);
bool cancel(Book& book, int number);

bool expire(Book& book, int number, float balance);

struct Owed { std::string bill; float amount = 0; int number = 0; };
std::vector<Owed> resolve(Book& book, float balance, int minute);

constexpr int shelves = 3;
constexpr int shelfOf(float price) { return price < 15000 ? 0 : price < 100000 ? 1 : 2; }

constexpr float scrapShare = 0.3f, scrapMost = 0.8f;
float scrapPrice(float worth, float cheapestPaid, float damage);
struct Scrap { bool hot = false, owned = false, atYard = false, empty = false, seatsFree = false, ours = false; float worth = 0, cheapest = 0, damage = 0; };
Answer mayScrap(const Scrap& scrap);
Answer scrap(Book& book, const std::string& car, const Scrap& state, float shown, float balance, int minute);

int hiddenSlots(int stash, int slots);
bool slotHidden(int stash, int slots, int slot);

struct Drive { float torque = 1, top = 1, brake = 1; };
Drive driveOf(const Car& car, bool damageOn);

float hurt(float speedChange);
bool strike(Car& car, float speedChange);
int wear(float damage);

std::string textOf(const Car& car);
bool readCar(const std::string& text, Car& car);
std::string pack(const Book& book);
bool unpack(const std::string& text, Book& book);
std::string packShared(const std::map<int, Car>& cars, size_t room);
std::map<int, Car> unpackShared(const std::string& text);
}
