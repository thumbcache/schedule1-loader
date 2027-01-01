#pragma once
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace inv {
using Item = std::shared_ptr<void>;

struct Slot {
    virtual ~Slot() = default;
    virtual Item held() const = 0;
    virtual int count() const = 0;
    virtual int limit(const Item& item) const = 0;
    virtual bool canGive() const = 0;
    virtual bool canTake() const = 0;
    virtual bool allows(const Item& item) const = 0;
    virtual bool stacks(const Item& item) const = 0;
    virtual Item copy(const Item& item, int amount) const = 0;
    virtual void put(const Item& item) = 0;
    virtual void change(int by) = 0;
    virtual void clear() = 0;
    virtual std::string key() const = 0;
    virtual std::string order() const = 0;
    virtual std::string id() const = 0;
};
using Slots = std::vector<Slot*>;

enum class Outcome { Done, Nothing, Refused, Full, Failed };
struct Moved { Outcome outcome = Outcome::Nothing; int amount = 0; };

Moved transfer(Slot& from, Slot& to, int amount);
int room(const Item& item, const Slots& to);
int place(const Item& item, int amount, const Slots& to);
Moved quick(Slot& from, int amount, const Slots& to);
void sort(const Slots& slots);
using Spawn = std::function<std::string(const Item&)>;
std::string dropFrom(Slot& from, int amount, const Spawn& spawn);
std::string receive(const Item& item, int amount, const Slots& to);
int total(const Slots& slots, const std::string& id);

enum Area { Back, Bar, Wear, Box, AreaCount };
enum class Verb { Move, Quick, Sort, TakeAll, Drop, TakeCash, PutCash };
struct Ref { int area = -1, index = -1; bool operator==(const Ref&) const = default; };
struct Action { Verb verb = Verb::Move; Ref from, to; int amount = 0; std::string key; };
struct Sets { Slots area[AreaCount]; };
std::string perform(const Action& action, Sets& sets, const Spawn& spawn = {});

static constexpr float cashPerSlot = 1000;
std::vector<float> spreadCash(float amount, const std::vector<float>& held);

struct Part { std::string id; int amount = 1; };
struct Recipe { std::string id; int amount = 1; float seconds = 10; std::vector<Part> parts; };
struct Job { std::string id; int left = 1; float elapsed = 0, retry = 0; std::string waiting{}; };
std::vector<Recipe> readRecipes(const std::string& text, std::vector<std::string>* problems = nullptr);
const Recipe* recipeOf(const std::vector<Recipe>& all, const std::string& id);
int possible(const Recipe& recipe, const Slots& from);
enum class Craft { Done, Missing, Full, Failed };
Craft craft(const Recipe& recipe, const Item& output, const Slots& from, const Slots& to);
bool advance(std::vector<Job>& queue, float dt, const std::function<std::string(const std::string&)>& finish);

struct Stored {
    int number = 0;
    std::string player, stamp, hotbar, when;
    std::vector<std::pair<int, std::string>> items;
    std::vector<std::pair<std::string, int>> queue;
    std::vector<std::string> drops{};
    std::string ages{};
};
std::string encode(const Stored& stored);
std::optional<Stored> decode(const std::string& text);
int choose(const std::vector<Stored>& files, const std::string& stamp, const std::string& hotbar);
std::string safeName(const std::string& text);
std::string stampOf(const std::string& timeFile);

static constexpr int dropCap = 64;
struct Drop {
    unsigned id = 0;
    float at[3] = {}, yaw = 0, speed[3] = {};
    std::string item;
    float age = 0, notice = 0;
    bool kept = false;
};
std::string encodeDrop(const Drop& drop);
std::optional<Drop> decodeDrop(const std::string& text);
struct Ask { unsigned seq = 0; bool take = false; Drop drop; };
std::string encodeAsk(const Ask& ask);
std::optional<Ask> decodeAsk(const std::string& text);
struct Answer { unsigned seq = 0; bool ok = false; std::string item; };
std::string encodeAnswer(const Answer& answer);
std::optional<Answer> decodeAnswer(const std::string& text);

struct Ground {
    std::vector<Drop> all;
    std::map<unsigned long long, unsigned> served;
    unsigned next = 1;
    bool full() const { return (int)all.size() >= dropCap; }
    Drop* find(unsigned id);
    unsigned add(Drop drop);
    std::optional<Drop> remove(unsigned id);
    std::optional<Answer> serve(unsigned long long who, const std::string& text, const std::function<bool(const std::string&)>& valid);
};
}
