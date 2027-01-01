#pragma once
#include "substances.hpp"
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct Object;

namespace drinks {
enum Part { Vodka, Whisky, Rum, Gin, Tequila, OrangeLiqueur, CoffeeLiqueur, Beer, Wine, Cola, Tonic, Soda, Juice, Cranberry, Syrup, Lime, Ice, PartCount };
enum Glass { Shot, Rocks, Highball, Coupe, Pint, Goblet, GlassCount };
enum Method { None, Stir, Shake };

struct PartInfo { const char* name; float proof; unsigned color; float body; };
extern const PartInfo partInfo[PartCount];

struct Bottle {
    const char *id, *name, *about, *model;
    Part part;
    int servings;
    float price, height;
    bool boutique;
    float abv = 0;
    bool drinkable() const { return part <= Wine; }
};
const std::vector<Bottle>& bottles();
const Bottle* bottleOf(const std::string& id);

struct GlassInfo {
    const char *name, *key;
    float room;
    int sips;
    float low, top, full, wide;
    float radius[12];
};
extern const GlassInfo glassInfo[GlassCount];

struct Recipe {
    const char *id, *name, *about, *model;
    Glass glass;
    Method method;
    bool ice;
    float price;
    std::vector<std::pair<Part, float>> parts;
};
const std::vector<Recipe>& recipes();
const std::vector<Recipe>& houseMixes();
const Recipe* cocktailOf(const std::string& id);

struct Mix {
    Glass glass = Highball;
    float amount[PartCount] = {};
    bool ice = false;
    Method method = None;
    float blend = 0, hands = 0;
    int pours = 0;
    float volume() const;
    float room() const;
    float hand() const { return pours ? hands / pours : 1; }
};
struct Result {
    const Recipe* recipe = nullptr;
    bool known = false;
    int quality = 0, proof = 0, sips = 1;
    std::string note;
};
Result judge(const Mix& mix);
int packValue(const Result& r);
struct Served { int sips, quality, proof; };
Served unpackValue(int value);
const char* qualityName(int quality);
const char* proofName(int proof);
float priceOf(const Recipe& recipe, int quality);

struct Pour {
    float level = 0, lost = 0, time = 0, speed = 0, away = 0;
    bool begun = false, finished = false;
};
float tremor(float time, int seed);
void stepPour(Pour& p, float dt, bool held, float offset, float room);
float steadiness(const Pour& p);
float settled(const Pour& p);
int costOf(const Pour& p);

struct Blend { float progress = 0, good = 0; bool even = false; };
void stepBlend(Blend& b, Method method, float pace, float dt);
float evenness(const Blend& b);
void paceBand(Method method, float& low, float& high);

substances::Dose doseOf(const std::string& id, int value);
float abvOf(const std::string& id, int value);
float strengthOf(const Bottle& bottle);
std::string detail(const std::string& id, int value);

void declareItems();
void registerDrinks();
void stockDrinks(bool open);
void forgetShops();
void updateHeld(Object* equippable, const std::string& id, int value);

struct ShelfRow { int bottle = 0, left = 0; };
struct View {
    std::vector<ShelfRow> shelf;
    std::vector<std::string> known;
    unsigned glasses = 0;
    bool room = true, matched = true;
};
struct Order { Mix mix; std::vector<std::pair<int, int>> used; };
void show(View next);
std::shared_ptr<const View> view();
void order(Order next);
std::vector<Order> takeOrders();

void openBar(int bottle);
void closeBar();
bool barOpen();
std::vector<std::string> learned();
void drawBar();
void setBot(int scene);
}
