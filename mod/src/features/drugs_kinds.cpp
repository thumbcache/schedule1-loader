#include "drugs.hpp"
#include "il2cpp.hpp"
#include "weapons.hpp"
#include <algorithm>

namespace drugs {
struct Rule { int type; const char *effect, *mixer; Family family; int art = 0; };

static const std::vector<Kind>& kinds() {
    static const std::vector<Kind> all = {
        {Family::Pill, "leet_mdma_", "pill_", "Party pills pressed as ", "Kicks in slowly, then everybody is a friend.", {
            {"heart", "pink hearts", "Pink Hearts", "Sweethearts"}, {"star", "yellow stars", "Yellow Stars", "Superstars"},
            {"gem", "blue diamonds", "Blue Diamonds", "Sapphires"}, {"smile", "orange smileys", "Smileys", "Happy Faces"},
            {"skull", "purple skulls", "Purple Skulls", "Grim Grins"}, {"ghost", "green ghosts", "Green Ghosts", "Night Spooks"},
            {"daisy", "red daisies", "Red Daisies", "Flower Power"}, {"crown", "green crowns", "Royal Crowns", "Kingmakers"}}},
        {Family::Ketamine, "leet_ket_", "ketamine_", "Lump of ketamine, ", "The floor feels far away.", {
            {"snow", "snow white", "Snow Shards", "White Drift"}, {"ice", "ice blue", "Ice Shards", "Blue Drift"},
            {"rose", "rose pink", "Rose Shards", "Pink Drift"}, {"mint", "mint green", "Mint Shards", "Green Drift"}}},
        {Family::Hash, "leet_hash_", "hash_", "Pressed hash, ", "Slow, heavy and warm.", {
            {"blonde", "blonde", "Blonde Hash", "Desert Gold"}, {"brown", "nut brown", "Brown Hash", "Old Saddle"},
            {"black", "black", "Black Hash", "Midnight Press"}, {"red", "red brown", "Red Hash", "Brick Road"}}},
        {Family::Dmt, "leet_dmt_", "dmt_", "Waxy flakes of DMT, ", "A few minutes that feel like a year.", {
            {"amber", "amber", "Amber Flakes", "Sunken Amber"}, {"honey", "honey yellow", "Honey Flakes", "Golden Gate"},
            {"ember", "ember red", "Ember Flakes", "Last Ember"}, {"cream", "cream white", "Cream Flakes", "Pale Door"}}},
        {Family::Edible, "leet_edible_", "edible_", "Homemade edibles: ", "Wait before you take a second one.", {
            {"gummybear", "red gummy bears", "Gummy Bears", "Red Bears"}, {"gummyring", "sugared peach rings", "Peach Rings", "Sugar Rings"},
            {"gummyleaf", "green gummy leaves", "Gummy Leaves", "Green Leaves"}, {"gummydrop", "sugared grape drops", "Grape Drops", "Sugar Drops"},
            {"brownie", "chocolate brownies", "Space Brownies", "House Brownies"}, {"nutbrownie", "nut brownies", "Nut Brownies", "Lunar Brownies"},
            {"icedbrownie", "iced brownies with sprinkles", "Party Brownies", "Pink Brownies"}, {"blondbrownie", "blond brownies with chocolate chips", "Blondies", "Chip Blondies"}}},
        {Family::Vape, "leet_vape_", "vape_", "Vape pen with a full cartridge, ", "Hardly any smell at all.", {
            {"black", "black", "Black Pen", "Night Pen"}, {"silver", "silver", "Silver Pen", "Chrome Pen"},
            {"gold", "gold", "Gold Pen", "Lucky Pen"}, {"rose", "rose", "Rose Pen", "Blush Pen"},
            {"blue", "blue", "Blue Pen", "Ocean Pen"}, {"green", "green", "Green Pen", "Forest Pen"},
            {"violet", "violet", "Violet Pen", "Velvet Pen"}, {"white", "white", "White Pen", "Cloud Pen"}}},
        {Family::Coke, "leet_coke_", "coke_", "Cocaine dyed and pressed again, ", "Fast, loud and over too soon.", {
            {"pink", "pink", "Pink Cocaine", "Flamingo"}, {"blue", "blue", "Blue Cocaine", "Blue Monday"},
            {"green", "mint green", "Green Cocaine", "Fresh Mint"}, {"purple", "purple", "Purple Cocaine", "Ultraviolet"},
            {"red", "red", "Red Cocaine", "Red Alert"}, {"black", "black", "Black Cocaine", "Coal Dust"}}},
        {Family::Heroin, "leet_heroin_", "heroin_", "Heroin, ", "Warm, slow and heavy. Too much stops your breathing, so keep naloxone close.", {
            {"tar", "black tar", "Black Tar Heroin", "Roof Tar"}, {"brown", "brown powder", "Brown Heroin", "Brown Sugar"}, {"white", "white powder", "White Heroin", "White Lotus"}}},
        {Family::Crack, "leet_crack_", "crack_", "Cocaine cooked into ", "Hits at once and is gone in minutes.", {{"rock", "pale yellow rocks", "Crack Rocks", "Hard Candy"}}},
    };
    return all;
}

static const std::vector<Rule>& rules() {
    static const std::vector<Rule> all = {
        {1, "energizing", "addy", Family::Pill},
        {2, "sedating", "paracetamol", Family::Ketamine},
        {0, "foggy", "motoroil", Family::Hash},
        {4, nullptr, "battery", Family::Dmt},
        {0, "caloriedense", "banana", Family::Edible, 0},
        {0, "caloriedense", "megabean", Family::Edible, 4},
        {0, "brighteyed", "mouthwash", Family::Vape},
        {2, "", "donut", Family::Coke, 0}, {2, "", "energydrink", Family::Coke, 1}, {2, "", "cuke", Family::Coke, 2},
        {2, "", "iodine", Family::Coke, 3}, {2, "", "chili", Family::Coke, 4}, {2, "", "motoroil", Family::Coke, 5},
        {2, "", "gasoline", Family::Heroin, 0}, {2, "", "flumedicine", Family::Heroin, 1}, {2, "", "viagor", Family::Heroin, 2},
        {2, "", "battery", Family::Crack},
    };
    return all;
}

const Kind* kindOf(Family family) {
    for (auto& k : kinds())
        if (k.family == family) return &k;
    return nullptr;
}

const Art& variant(const Look& look) {
    const Kind* k = kindOf(look.family);
    return k ? k->arts[std::clamp(look.art, 0, (int)k->arts.size() - 1)] : art(look.art);
}

int variantOf(Family family, int pair) {
    const Kind* k = kindOf(family);
    return k ? pair * (int)k->arts.size() / artCount() : pair;
}

Look otherLook(const std::string& id) {
    for (auto& k : kinds()) {
        if (id.rfind(k.root, 0)) continue;
        for (int i = 0; i < (int)k.arts.size(); i++)
            if (!id.compare(k.root.size(), std::string(k.arts[i].id).size() + 1, std::string(k.arts[i].id) + "_")) return {k.family, i};
    }
    return {};
}

static bool hasEffect(Object* definition, const std::string& wanted) {
    for (Object* e : il::list(il::get<Object*>(definition, "Properties", nullptr)))
        if (il::alive(e) && il::text(il::get<Object*>(e, "ID", nullptr)) == wanted) return true;
    return false;
}

static Object* knownOutput(const std::string& product, const std::string& mixer) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Product", "ProductManager"));
    Object* recipe = manager ? il::call(manager, "GetRecipe", {il::str(product), il::str(mixer)}, "String,String") : nullptr;
    Object* output = il::alive(recipe) ? il::get<Object*>(recipe, "Product", nullptr) : nullptr;
    return output ? il::get<Object*>(output, "Item", nullptr) : nullptr;
}

Look entered(const std::string& product, const std::string& mixer, bool always) {
    if (std::none_of(rules().begin(), rules().end(), [&](const Rule& r) { return mixer == r.mixer; })) return {};
    Object* definition = weapons::findDefinition(product);
    int type = definition ? il::value(il::call(definition, "get_DrugType"), -1) : -1;
    auto rule = std::find_if(rules().begin(), rules().end(), [&](const Rule& r) { return mixer == r.mixer && type == r.type; });
    if (!definition || rule == rules().end() || !(!rule->effect ? strain(product) : !*rule->effect || hasEffect(definition, rule->effect))) return {};
    if (Object* output = knownOutput(product, mixer); il::alive(output)) return lookOf(idOf(output));
    return always || newDrugsOn() ? Look{rule->family, rule->art} : Look{};
}
}
