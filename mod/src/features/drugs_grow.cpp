#include "drugs.hpp"
#include "farm.hpp"
#include "il2cpp.hpp"
#include "weapons.hpp"
#include <algorithm>

namespace drugs {
struct Strain {
    const char *id, *name;
    bool fertilizer, pgr, speed;
    std::vector<const char*> effects;
    unsigned cap, stem, spots;
};

static const std::vector<Strain>& strains() {
    static const std::vector<Strain> all = {
        {"leet_shroom_golden", "Golden Cap", true, false, true, {"calming", "refreshing"}, 0xD9A23B, 0xF1E3C0, 0xFFF3CF},
        {"leet_shroom_blue", "Blue Veil", true, true, false, {"calming", "foggy"}, 0x3F6FA8, 0xC9D8E6, 0},
        {"leet_shroom_night", "Night Bell", false, true, true, {"sneaky", "sedating"}, 0x2C2438, 0x8D7F9C, 0},
        {"leet_shroom_moon", "Moon Crown", true, true, true, {"calming", "thoughtprovoking"}, 0xE9E6F2, 0xFFFFFF, 0x9A86D8},
    };
    return all;
}

bool strain(const std::string& id) {
    return std::any_of(strains().begin(), strains().end(), [&](const Strain& s) { return id == s.id; });
}

static const Strain* strainOf(Object* colony) {
    Object* bed = il::get<Object*>(colony, "_parentBed", nullptr);
    Object* added = il::alive(bed) ? il::get<Object*>(bed, "<AppliedAdditives>k__BackingField", nullptr) : nullptr;
    bool fertilizer = false, pgr = false, speed = false;
    for (Object* a : il::list(added)) {
        std::string id = idOf(a);
        fertilizer |= id == "fertilizer", pgr |= id == "pgr", speed |= id == "speedgrow";
    }
    for (auto& s : strains())
        if (s.fertilizer == fertilizer && s.pgr == pgr && s.speed == speed) return &s;
    return nullptr;
}

static Object* appearance(const Strain& s) {
    struct Paint { unsigned char r, g, b, a; };
    auto paint = [](unsigned rgb) { return Paint{(unsigned char)(rgb >> 16), (unsigned char)(rgb >> 8), (unsigned char)rgb, 255}; };
    Paint cap = paint(s.cap), stem = paint(s.stem), spots = paint(s.spots);
    bool spotted = s.spots != 0, ok = false;
    Object* made = il::create(il::cls("ScheduleOne.Product", "ShroomAppearanceSettings"));
    il::call(made, ".ctor", {&cap, &stem, &spotted, &spots}, nullptr, &ok);
    return ok ? made : nullptr;
}

static Object* effectsOf(Object* manager, const Strain& s) {
    Object* like = il::get<Object*>(manager, "_productNames", nullptr);
    Object* list = like ? il::create(il::classOf(like)) : nullptr;
    bool ok = false;
    il::call(list, ".ctor", {}, nullptr, &ok);
    if (!ok) return nullptr;
    for (const char* e : s.effects) il::call(list, "Add", {il::str(e)});
    return list;
}

static Object* definitionOf(const Strain& s, bool grown) {
    Object* found = weapons::findDefinition(s.id);
    if (found || !grown) return found;
    static DWORD tried;
    if (tried && GetTickCount() - tried < 2000) return nullptr;
    tried = GetTickCount();
    Object* manager = il::singleton(il::cls("ScheduleOne.Product", "ProductManager"));
    Object *effects = manager ? effectsOf(manager, s) : nullptr, *look = effects ? appearance(s) : nullptr;
    if (!look) return nullptr;
    int shrooms = 4;
    il::call(manager, "CreateShroom_Server", {il::str(s.name), il::str(s.id), &shrooms, effects, look});
    Object* made = weapons::findDefinition(s.id);
    logf("drugs: strain %s %s", s.id, made ? "ok" : "failed");
    if (made) weapons::say(std::string("You grew a new strain: ") + s.name + ". Mixed with mouth wash it makes liquid acid.");
    return made;
}

Object* grow(const std::string& id) {
    for (auto& s : strains())
        if (id == s.id) return definitionOf(s, true);
    return nullptr;
}

Object* farmed(int crop) {
    struct Product { const char *id, *name; std::vector<const char*> effects; unsigned first, second; };
    static const std::vector<Product> all = {
        {"leet_coke_pink_farm", "Snowleaf Pink", {"energizing", "calming"}, 0xF2A6C4, 0xFFE3EE},
        {"leet_heroin_tar_farm", "Nightbell Tar", {"sedating", "calming"}, 0x1B1410, 0x3A2A20},
        {"leet_ket_snow_farm", "Mistroot Ketamine", {"sedating", "foggy"}, 0xF2F5F7, 0xD5E2E8},
        {"leet_dmt_amber_farm", "Suncap DMT", {"thoughtprovoking", "foggy"}, 0xD98A2B, 0xF3C77A},
    };
    if (crop < 0 || crop >= (int)all.size()) return nullptr;
    const Product& p = all[crop];
    if (Object* found = weapons::findDefinition(p.id)) return found;
    Object* manager = il::singleton(il::cls("ScheduleOne.Product", "ProductManager"));
    Strain like{p.id, p.name, false, false, false, p.effects, p.first, p.second, 0};
    Object* effects = manager ? effectsOf(manager, like) : nullptr;
    if (!effects) return nullptr;
    bool shroom = crop == 3;
    Object* look = nullptr;
    if (shroom) look = appearance(like);
    else {
        struct Paint { unsigned char r, g, b, a; };
        auto paint = [](unsigned rgb) { return Paint{(unsigned char)(rgb >> 16), (unsigned char)(rgb >> 8), (unsigned char)rgb, 255}; };
        Paint first = paint(p.first), second = paint(p.second);
        bool ok = false;
        look = il::create(il::cls("ScheduleOne.Product", "CocaineAppearanceSettings"));
        il::call(look, ".ctor", {&first, &second}, nullptr, &ok);
        if (!ok) look = nullptr;
    }
    if (!look) return nullptr;
    int type = shroom ? 4 : 2;
    il::call(manager, shroom ? "CreateShroom_Server" : "CreateCocaine_Server", {il::str(p.name), il::str(p.id), &type, effects, look});
    Object* made = weapons::findDefinition(p.id);
    logf("drugs: farm product %s %s", p.id, made ? "ok" : "failed");
    return made;
}

using HarvestFn = Object* (*)(Object*, int, Method*);
static HarvestFn originalHarvest;
static Object* onHarvest(Object* self, int quantity, Method* m) {
    Object* plain = originalHarvest(self, quantity, m);
    const Strain* s = plain && strainsOn() && allowed() ? strainOf(self) : nullptr;
    Object* definition = s ? definitionOf(*s, il::value(il::call(self, "get_IsFullyGrown"), false)) : nullptr;
    Object* made = definition ? il::call(definition, "GetDefaultInstance", {&quantity}) : nullptr;
    if (!il::isA(made, il::classOf(plain))) return plain;
    int quality = il::get<int>(plain, "Quality", 2);
    il::call(made, "SetQuality", {&quality});
    return made;
}

void hookHarvest() {
    static bool tried;
    if (tried) return;
    tried = true;
    Method* m = il::method(il::cls("ScheduleOne.Growing", "ShroomColony"), "GetHarvestedShroom", 1);
    bool ok = m && il::detour(il::code(m), (void*)onHarvest, (void**)&originalHarvest);
    logf("drugs: harvest hook %s", ok ? "ok" : "failed");
}
}
