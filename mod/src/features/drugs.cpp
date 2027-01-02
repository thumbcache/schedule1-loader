#include "drugs.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "module.hpp"
#include "style.hpp"
#include "substances.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>

namespace substances {
static std::mutex lock;
static std::map<std::string, Dose> doses;

void describe(const std::string& id, const Dose& dose) {
    std::lock_guard g(lock);
    auto [it, fresh] = doses.try_emplace(id, dose);
    if (fresh) it->second.item = id;
}

const Dose* doseOf(const std::string& id) {
    std::lock_guard g(lock);
    auto it = doses.find(id);
    return it == doses.end() ? nullptr : &it->second;
}
}

namespace drugs {
static const std::string root = "leet_lsd_";
static std::atomic<bool> strainsWanted{true}, newWanted{true};
static bool host;
static float sinceScan;
static std::set<void*> seen;

static const std::vector<Art>& arts() {
    static const std::vector<Art> all = {
        {"sun", "a sunburst", "Sunburst Tabs", "Daybreak Tabs"},
        {"eye", "an open eye", "Third Eye Tabs", "Watcher Tabs"},
        {"spiral", "a spiral", "Spiral Tabs", "Whirlpool Tabs"},
        {"moon", "a moon and stars", "Moonlight Tabs", "Midnight Tabs"},
        {"bolt", "a lightning bolt", "Lightning Tabs", "Thunder Tabs"},
        {"wave", "a rolling wave", "Wave Tabs", "High Tide Tabs"},
        {"heart", "a winged heart", "Heartwing Tabs", "Lovebird Tabs"},
        {"cap", "a spotted mushroom", "Toadstool Tabs", "Fairy Ring Tabs"},
    };
    return all;
}

const Art& art(int index) { return arts()[std::clamp(index, 0, artCount() - 1)]; }
int artCount() { return (int)arts().size(); }

static int artOf(const std::string& mixer) {
    static const std::map<std::string, int> all = {
        {"banana", 0}, {"chili", 0}, {"battery", 1}, {"iodine", 1}, {"gasoline", 2}, {"motoroil", 2}, {"paracetamol", 3}, {"mouthwash", 3},
        {"cuke", 4}, {"energydrink", 4}, {"viagor", 5}, {"horsesemen", 5}, {"donut", 6}, {"addy", 6}, {"megabean", 7}, {"flumedicine", 7},
    };
    auto it = all.find(mixer);
    return it == all.end() ? 0 : it->second;
}

std::string prefixOf(const Look& look) {
    if (look.family == Family::Plain) return "";
    if (const Kind* k = kindOf(look.family)) return k->root + variant(look).id + "_";
    return root + (look.family == Family::Vial ? "vial" : art(look.art).id) + "_";
}

Look lookOf(const std::string& id) {
    if (id.rfind(root, 0)) return otherLook(id);
    std::string kind = id.substr(root.size(), id.find('_', root.size()) - root.size());
    if (kind == "vial") return {Family::Vial, -1};
    for (int i = 0; i < artCount(); i++)
        if (kind == art(i).id) return {Family::Blotter, i};
    return {};
}

Look mixed(const std::string& product, const std::string& mixer) {
    Look now = lookOf(product);
    Family from = now.family;
    if (keepsLook(from)) return now;
    if (kindOf(from)) return {from, variantOf(from, artOf(mixer))};
    if (from != Family::Plain) return {Family::Blotter, artOf(mixer)};
    if (strain(product) && mixer == "mouthwash") return {Family::Vial, -1};
    return {};
}

std::string idOf(Object* definition) { return il::alive(definition) ? il::text(il::call(definition, "get_ID")) : ""; }
bool allowed() { return host || weapons::contentOpen(); }
bool strainsOn() { return strainsWanted; }
bool newDrugsOn() { return !host || newWanted; }

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-drugs.ini"; }
static void loadOptions() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);) {
        if (line == "strains=0") strainsWanted = false;
        if (line == "newdrugs=0") newWanted = false;
    }
}
static void saveOptions() { std::ofstream(file()) << "strains=" << strainsWanted.load() << "\nnewdrugs=" << newWanted.load() << '\n'; }

static substances::Dose doseFor(const std::string& id, int type) {
    using substances::Kind, substances::Way;
    Look look = lookOf(id);
    if (look.family == Family::Pill) return {Kind::Mdma, Way::Swallow, 0.75f, 1, id};
    if (look.family == Family::Ketamine) return {Kind::Ketamine, Way::Snort, 0.7f, 1, id};
    if (look.family == Family::Hash) return {Kind::Hash, Way::Joint, 0.6f, 1, id};
    if (look.family == Family::Dmt) return {Kind::Dmt, Way::Vape, 0.95f, 1, id};
    if (look.family == Family::Edible) return {Kind::Edible, Way::Eat, 0.65f, 1, id};
    if (look.family == Family::Vape) return {Kind::Vape, Way::Vape, 0.55f, 1, id};
    if (look.family == Family::Coke) return {Kind::Cocaine, Way::Snort, 0.8f, 1, id};
    if (look.family == Family::Heroin) return {Kind::Heroin, look.art ? Way::Snort : Way::Pipe, look.art == 2 ? 0.9f : 0.75f, 1, id};
    if (look.family == Family::Crack) return {Kind::Cocaine, Way::Pipe, 1, 1, id};
    if (look.family == Family::Vial) return {Kind::Lsd, Way::Blotter, 0.95f, 1, id};
    if (look.family == Family::Blotter) return {Kind::Lsd, Way::Blotter, 0.75f, 1, id};
    if (type == 1) return {Kind::Meth, Way::Pipe, 0.75f, 1, id};
    if (type == 2) return {Kind::Cocaine, Way::Snort, 0.7f, 1, id};
    if (type == 4) return {Kind::Mushroom, Way::Eat, strain(id) ? 0.75f : 0.6f, 1, id};
    return {Kind::Weed, Way::Joint, 0.4f, 1, id};
}

static std::string aboutOf(const std::string& id) {
    Look look = lookOf(id);
    if (const Kind* k = kindOf(look.family)) return k->about + variant(look).name + ". " + k->feel;
    if (look.family == Family::Vial) return "Dropper bottle of liquid acid. Mix it with any ingredient to lay it onto printed blotter paper. The ingredient decides the picture.";
    if (look.family == Family::Blotter) return std::string("Perforated blotter paper printed with ") + art(look.art).name + ". It takes a while to come on and a long while to leave.";
    return strain(id) ? "A strain that only grows when a mushroom bed gets more than one additive. Mix it with mouth wash to make liquid acid." : "";
}

static void learn(Object* definition) {
    std::string id = idOf(definition);
    int type = il::value(il::call(definition, "get_DrugType"), -1);
    if (id.empty() || type < 0) return;
    substances::describe(id, doseFor(id, type));
    if (std::string about = aboutOf(id); !about.empty()) weapons::setAbout(definition, about);
    std::string icon = iconOf(lookOf(id));
    Object* sprite = icon.empty() ? nullptr : models::sprite(icon);
    if (sprite) il::call(definition, "SetIcon", {sprite});
}

static void scan() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Product", "ProductManager"));
    if (!manager) return;
    for (Object* d : il::list(il::get<Object*>(manager, "AllProducts", nullptr)))
        if (void* native = il::nativePtr(d); native && seen.insert(native).second) learn(d);
}

static void menu() {
    hookLooks();
    hookModels();
    hookMixing();
    hookHarvest();
}

static void enter(const Frame& f) {
    menu();
    host = f.host;
    sinceScan = 9;
    seen.clear();
}

static void tick(const Frame& f) {
    host = f.host;
    resetMixing();
    if ((sinceScan += f.dt) < 1) return;
    sinceScan = 0;
    scan();
}

static void leave() {
    host = false;
    weapons::setAbout(nullptr, "");
    seen.clear();
    resetMixing();
}

static void settings() {
    bool value = strainsWanted;
    if (ui::gameTick("Mushroom strains", value)) strainsWanted = value, saveOptions();
    ui::hintText("Two or three different additives in one mushroom bed grow a special strain.");
    value = newWanted;
    if (ui::gameTick("New drugs", value)) newWanted = value, saveOptions();
    ui::hintText("Mix these at the mixing station. Mix the result again to change its look. With friends, the host's setting applies to finished mixes.");
    ui::hintText("Pills: energizing meth and Addy. Ketamine: sedating cocaine and Paracetamol.");
    ui::hintText("Any cocaine with a Donut turns pink, Energy Drink blue, Cuke green, Iodine purple, Chili red, Motor Oil black.");
    ui::hintText("Any cocaine with Gasoline makes black tar heroin, Flu Medicine brown, Viagor white. With a Battery it makes crack.");
    ui::hintText("DMT: a special mushroom strain and Battery. Hash: foggy weed and Motor Oil.");
    ui::hintText("Gummies: calorie-dense weed and Banana. Brownies: the same weed and Mega Bean.");
    ui::hintText("Vapes: bright-eyed weed and Mouth Wash.");
}
}

extern const Module drugsModule;
const Module drugsModule{.name = "drugs", .load = drugs::loadOptions, .save = drugs::saveOptions, .menu = drugs::menu, .enter = drugs::enter, .tick = drugs::tick, .leave = drugs::leave, .settings = drugs::settings};
