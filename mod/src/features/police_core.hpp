#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace crime {
enum class Deed { Robbery, Burglary, Heist, GangFight, Raid, Dealing, Count };
extern const char* const deedNames[(int)Deed::Count];

struct Spot { float x = 0, y = 0, z = 0; };
using Dice = std::function<int(int)>;
float flat(Spot a, Spot b);

struct Call {
    int id = 0;
    std::string who;
    Deed deed = Deed::Robbery;
    Spot at;
    int stars = 1;
    float left = 0;
    bool seen = false;
};
bool file(std::vector<Call>& calls, Call call);
std::vector<Call> due(std::vector<Call>& calls, float dt);
int officers(int stars, bool seen, int bounty);
int blocks(int stars, bool seen, int bounty);
int worth(Deed deed, int stars);

inline constexpr int bountyMost = 10000, detectiveFrom = 200, undercoverFrom = 600, heavyFrom = 1500;
struct Debt { int amount = 0, day = 0; };
struct Payment {
    int number = 0;
    std::string who;
    int price = 0;
    float before = 0;
};
struct Book {
    int next = 1;
    std::map<std::string, Debt> debts;
    std::vector<Payment> paying;
};
int owed(const Book& book, const std::string& who);
void add(Book& book, const std::string& who, int amount, int day);
bool cool(Book& book, int day);
void served(Book& book, const std::string& who);
int startPayment(Book& book, const std::string& who, int amount, float balance);
std::string billOf(int number);
bool settle(Book& book, const std::function<bool(const std::string&)>& billed);
void cancel(Book& book, int number);
void resolve(Book& book, float balance);
std::string pack(const Book& book);
bool unpack(const std::string& text, Book& book);
const char* standing(int bounty);

struct Watch { int level = 0, top = 0; };
int rise(Watch& watch, int level);

struct Search {
    std::string who;
    Spot at;
    float left = 150, noticed = 0;
};
bool suspicious(Search& search, Spot player, bool seen, float dt);

enum class Turn { None, Come, Go, Proven };
struct Case {
    std::string who;
    Deed deed = Deed::Robbery;
    Spot at;
    int stars = 1;
    float wait = 60, left = 300, proof = 0;
    bool here = false;
};
inline constexpr float knowsWithin = 16;
Turn step(Case& c, bool standing, bool seesCulprit, float dt);

enum Sign { SignPay = 1, SignSource = 2, SignRadio = 4, SignStiff = 8 };
struct Visitor {
    bool police = false;
    unsigned signs = 0;
    float factor = 0.8f;
    std::string mutter, greeting, answer;
};
Visitor visitor(bool police, const Dice& dice);
bool sendPolice(int bounty, int honestInARow, const Dice& dice);
int count(unsigned signs);

struct Order {
    int serial = 0;
    std::string who;
    int level = 1;
    Deed deed = Deed::Robbery;
    Spot at;
};
struct News {
    int serial = 0;
    std::string who, text;
};
struct Shared {
    std::map<std::string, int> debts;
    std::vector<Order> orders;
    std::vector<News> news;
};
std::string pack(const Shared& shared);
Shared read(const std::string& text);

struct Request {
    enum What { None, Tell, Raise, Pay } what = None;
    Call call;
    int amount = 0;
};
std::string pack(const Request& request);
Request ask(const std::string& text);
}
