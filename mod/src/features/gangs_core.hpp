#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace gangs {
inline constexpr int crews = 3, sides = crews + 1, regionCount = 6;
inline constexpr float takes = 55, slips = 40, unfought = 45, most = 100;
inline constexpr int potDays = 3, potLeast = 20, peaceHours = 48;

struct Point { float x = 0, y = 0, z = 0; };
struct Street { const char* name; int region; std::vector<Point> spots; };
struct Crew { const char *name, *shortName; unsigned colour; int home; const char *warn, *angry, *raid, *thief; };

extern const std::vector<Street>& streets;
extern const Crew crewList[crews];
extern const char* const regionNames[regionCount];
extern const int regionPay[regionCount];

struct Hold {
    float share[sides] = {};
    int owner = -1, quiet = 0, today = 0;
    float pot = 0;
    bool stolen = false;
};
struct Gang {
    float men = 10, heat = 0;
    int peace = 0, rest = 0;
};
struct Goods { std::string id, packaging; int quality = 0, count = 0; };
struct Loss {
    std::string dealer, name;
    float cash = 0;
    std::vector<Goods> goods;
    bool any() const { return cash >= 1 || !goods.empty(); }
};
enum class Kind { Challenge, Robbery, Takeover };
struct Incident {
    int id = 0;
    Kind kind = Kind::Challenge;
    int gang = 0, street = 0, people = 3, hours = 0;
    bool busy = false;
    Loss loss;
};
struct News { int id = 0; std::string title, line; };
struct Pay { int id = 0, amount = 0; uint64_t who = 0; };

struct Board {
    int next = 1, hour = -1, day = -1, calm = 0, safe = 0, won = 0, lost = 0;
    bool begun = false;
    std::vector<Hold> holds;
    Gang gangs[crews];
    std::vector<Incident> incidents;
    std::vector<News> news;
    std::vector<Pay> pays;
    Board();
};

struct World {
    int hour = 0, rank = 0;
    bool awake = true, free = true, cartel = false, playable = true;
    bool open[regionCount] = {true, true, true, true, true, true};
    bool dealer[regionCount] = {};
    float rate = 1;
};
using Dice = std::function<float()>;

bool ready(const World& w);
bool advance(Board& b, const World& w, const Dice& dice);
int wantsRobbery(const Board& b, const World& w, const Dice& dice);
bool robbed(Board& b, const World& w, int street, const Loss& loss);
void deal(Board& b, int street, bool own);
bool collect(Board& b, int street, uint64_t who);
bool canTake(const Board& b, const bool* open, int street);
bool takeOver(Board& b, const World& w, int street);
int priceOfPeace(const Board& b, int gang);
void buyPeace(Board& b, int gang);
bool peaceful(const Board& b, int gang);

enum class Result { Won, Lost, Left };
Loss settle(Board& b, int gang, int street, int incident, Result r, int down);
void provoke(Board& b, int gang, float heat);
Incident* incidentOf(Board& b, int id);

int streetAt(Point at, float most);
int ownerOf(const Board& b, int street);
int heldBy(const Board& b, int side);
int payOf(int street);
int dailyPay(const Board& b);
float neutral(const Hold& h);
std::string owned(const Board& b, int street);
std::string about(const Board& b, const Incident& i);
std::string lossText(const Loss& l);
void tell(Board& b, const std::string& title, const std::string& line);

std::string pack(const Board& b);
bool unpack(const std::string& text, Board& out);
}
