#pragma once
#include <cstdint>
#include <functional>
#include <istream>
#include <map>
#include <ostream>
#include <string>
#include <vector>

namespace market {
enum class Kind { Part, Ammo, Gun, Crate, Car };
constexpr int periodDays = 3, orderKeep = 12, hotDays = 5;
constexpr const char* yardName = "the car yard";

struct Good {
    std::string id, name, about;
    Kind kind = Kind::Part;
    float price = 0;
    int chance = 100, most = 1, stack = 1;
};
struct Offer { const Good* good; int left; float price; };
struct Pile { std::string id; int count = 1; };
enum class State { Paying, Paid, Done };
struct Order {
    int number = 0;
    uint64_t who = 0;
    std::string good;
    int count = 1;
    float paid = 0, before = 0;
    int placed = 0, ready = 0;
    State state = State::Paying;
    std::string drop;
    std::vector<Pile> rest;
};
struct Hot { std::string guid; int colour = 0, since = 0; };
struct Board {
    unsigned seed = 0;
    int period = -1, next = 1;
    std::map<std::string, int> sold;
    std::vector<Order> orders;
    std::vector<Hot> hot;
};
struct Answer { bool ok = false; std::string text; float price = 0; int number = 0; };

const std::vector<Good>& goods();
const Good* goodOf(const std::string& id);
int periodOf(int day);
int daysLeft(int day);
bool roll(Board& board, int day);
std::vector<Offer> offers(const Board& board);
std::vector<Pile> contents(const Good& good, int count, unsigned luck);
Answer buy(Board& board, uint64_t who, const std::string& id, int count, float shown, float balance, int minute);
std::string billOf(const Order& order);
int settle(Board& board, const std::function<bool(const std::string&)>& billed);
int resolve(Board& board, float balance, int minute);
bool cancel(Board& board, int number);
bool deliver(Order& order, const std::string& drop);
std::vector<Order*> due(Board& board, int minute);
void tidy(Board& board);
std::string carOf(const Good& good);
void heat(Board& board, const std::string& guid, int colour, int day);
bool cool(Board& board, const std::string& guid, int colour, int day);
bool isHot(const Board& board, const std::string& guid);
std::string numbered(int object);
Board renamed(const Board& board, const std::map<std::string, std::string>& names);

std::string pack(const Board& board);
bool unpack(const std::string& text, Board& board);

struct Saved { std::string kept, fresh; unsigned long long stamp = 0; };
using Book = std::map<std::string, Saved>;
Book parse(std::istream& in);
void format(const Book& book, std::ostream& out);
const std::string& current(const Saved& saved, unsigned long long worldTime);
}
