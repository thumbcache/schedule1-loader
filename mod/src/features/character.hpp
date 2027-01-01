#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <vector>

struct Object;
struct Frame;

namespace character {
struct Tint {
    float r = 1, g = 1, b = 1, a = 1;
    bool operator==(const Tint&) const = default;
};

using Marks = std::map<std::string, float>;

struct Extras {
    float height = 1, build = 0, definition = 0, shoulders = 0, arms = 0, chest = 0, legs = 0;
    Marks marks;
    bool operator==(const Extras&) const = default;
    bool plain() const { return *this == Extras{}; }
};

struct Look {
    int gender = 1;
    float weight = 0.4f;
    Tint skin{0.784f, 0.655f, 0.545f}, hairColor{0.31f, 0.22f, 0.153f}, eyes;
    std::string hair = "spiky", face = "neutralface", beard;
    float pupil = 0.65f, upperLid = 0.5f, lowerLid = 0.4f;
    float browScale = 1, browThickness = 1, browHeight = 0, browAngle = 0;
    Marks marks;
    Extras extras;
    bool operator==(const Look&) const = default;
};

struct Choice { const char *id, *name; };
extern const std::vector<Choice> hairs, faces, beards, faceTattoos, bodyTattoos, faceDetails, faceMarks, bodyMarks;
bool ownMark(const std::string& id);
bool faceMark(const std::string& id);
bool known(const std::vector<Choice>& from, const std::string& id);
int faceLayers(const Look& look);
int bodyLayers(const Look& look);
constexpr int faceRoom = 6, bodyRoom = 3;

void clamp(Extras& e);
void clamp(Look& look);
std::string packExtras(const Extras& e);
Extras unpackExtras(const std::string& text);
std::string pack(const Look& look);
bool unpack(const std::string& text, Look& out);

using Lines = std::vector<std::pair<std::string, std::string>>;
Lines readLines(const std::filesystem::path& path);
bool writeLines(const std::filesystem::path& path, const Lines& lines);

struct Saved { std::string name; Look look; };
std::vector<Saved> loadLooks();
bool saveLooks(const std::vector<Saved>& all);
Extras loadExtras(const std::string& key);
bool saveExtras(const std::string& key, const Extras& e);

Look readLook(Object* appearance, const Extras& extras);
Object* writeLook(Object* appearance, const Look& look);
bool ownLook(Object* player, Look& out);
void applyBody(Object* avatar, const Extras& extras, bool firstPerson = false);
void forgetBodies();

struct View { float turn = 0, zoom = 0; bool clothes = true; };
bool studioOpen(Object* player, Object* camera);
void studioTick(Object* player, Object* camera, const Look& look, int revision, const View& view, float dt);
void studioClose(Object* camera, bool interrupted = false);
bool studioLost();
bool studioActive();

void shareExtras(const Extras& mine);
Extras sharedBy(const std::string& playerId);

void declareClothes();
void registerClothes(bool all);
void stockClothes(bool open);
void forgetClothingShop();

struct Shown {
    Look look;
    View view;
    std::vector<Saved> saved;
    std::string note;
    bool canUndo = false, canRedo = false, placeholder = false;
};
enum class Ask { None, Save, Cancel, Undo, Redo, Reset, Keep, Load, Drop, Rename };
struct Answer {
    Ask ask = Ask::None;
    int index = 0;
    std::string name;
    bool changed = false, settled = false;
};
Answer drawEditor(Shown& shown);
}
