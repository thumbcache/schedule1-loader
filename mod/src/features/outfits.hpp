#pragma once
#include "inventory_core.hpp"
#include "rules.hpp"
#include <array>
#include <string>
#include <vector>

struct Object;

namespace outfits {
enum Part { Feet, Bottom, Waist, Top, Outerwear, Hands, Neck, Eyes, Head, Wrist, PartCount };
constexpr int anyColour = -1, colourCount = 27, ownRoom = 24;

struct Piece {
    int part = Top;
    std::string id;
    int colour = anyColour;
    bool operator==(const Piece&) const = default;
};
struct Preset {
    std::string name;
    std::vector<Piece> pieces;
    bool operator==(const Preset&) const = default;
};

const std::vector<Preset>& readyMade();
const Preset* find(const std::vector<Preset>& in, const std::string& name);
std::string cleanName(const std::string& text);
std::string whyNotName(const std::vector<Preset>& own, const std::string& name, int except = -1);
std::string pack(const Preset& preset);
bool unpack(const std::string& name, const std::string& text, Preset& out);

struct Given { std::string who, stamp, name; };
std::string pack(const Given& given);
bool unpack(const std::string& who, const std::string& text, Given& out);
bool mayGive(const std::vector<Given>& all, const std::string& who, const std::string& stamp);

struct Closet {
    std::array<inv::Slot*, PartCount> worn{};
    inv::Slots pack, bar;
};
enum class State { Worn, Ready, OtherColour, Missing };
struct Change {
    inv::Slot* slot = nullptr;
    inv::Item item;
    int count = 0;
    std::string key{};
};
struct Plan {
    std::vector<State> states;
    std::vector<Change> changes;
    int lacking = 0;
    int missing() const;
    bool possible() const { return !lacking && !changes.empty(); }
};
int colourOf(const std::string& key);
Plan plan(const Preset& preset, const Closet& closet);
Plan gift(const Closet& closet, const std::vector<std::pair<int, inv::Item>>& made);
enum class Result { Done, Undone, Broken };
Result apply(const Plan& plan);

struct Row {
    std::string name, line;
    bool own = false, worn = false, ready = false;
};
struct Panel {
    std::vector<Row> rows;
    std::string note;
    int trying = -1, renaming = -1;
    bool loading = true;
};
enum class Ask { None, Try, Stop, Wear, Keep, Rename, Drop };
struct Answer { Ask ask = Ask::None; int index = 0; std::string name; };
Answer drawPanel(Panel& panel);
void page(std::string& note);

int trialRevision();
bool trial(std::vector<Object*>& clothes);
void endTrial();
bool wornPieces(std::vector<Piece>& out);
void tryPieces(const std::vector<Piece>& pieces);
}
