#include "cars.hpp"
#include "garage.hpp"
#include <algorithm>
#include <map>
#include <utility>

namespace garage {
static constexpr const char* listLabel = "VEHICLE_CHOICE";
struct Turn { const char *label, *text; };
static constexpr Turn turns[shelves + 1] = {{"leet_back", "Show me the normal cars"}, {"leet_cheap", "Anything else that is cheap?"}, {"leet_more", "Anything more special?"}, {"leet_top", "Show me the expensive ones"}};

static std::map<std::string, il::Held> stands;
static il::Held salesman, whole, theirs, ours[shelves];
static bool host;
static int page;

static bool selling(const cars::Design& design) { return rulesNow().dealer && cars::offered(host) && !cars::parts(design).empty(); }

static Object* standFor(const cars::Design& design) {
    il::Held& stand = stands[design.id];
    Object* base = cars::prefab(design);
    if (!base) return nullptr;
    if (!stand.object) stand.set(il::create(il::classOf(base)));
    if (!stand.object) return nullptr;
    il::setRef(stand.object, "_localizedName", il::get<Object*>(base, "_localizedName", nullptr));
    il::setRef(stand.object, "vehicleCode", il::str(design.id));
    il::write(stand.object, "vehiclePrice", design.price);
    return stand.object;
}

using PrefabFn = Object* (*)(Object*, Object*, Method*);
static PrefabFn originalPrefab;

static Object* onPrefab(Object* self, Object* code, Method* m) {
    const cars::Design* design = code ? cars::find(il::text(code)) : nullptr;
    return design ? standFor(*design) : originalPrefab(self, code, m);
}

using NameFn = Object* (*)(Object*, Method*);
static NameFn originalName;

static Object* onName(Object* self, Method* m) {
    const cars::Design* design = self ? cars::find(il::text(il::get<Object*>(self, "vehicleCode", nullptr))) : nullptr;
    return design ? il::str(design->name) : originalName(self, m);
}

static Object* listLike(Object* list) {
    Object* made = il::create(il::classOf(list));
    bool ok = false;
    if (made) il::call(made, ".ctor", {}, nullptr, &ok);
    return ok ? made : nullptr;
}

static bool addListing(Object* list, Object* sample, const cars::Design& design) {
    Object* listing = il::create(il::classOf(sample));
    if (!listing || !il::setRef(listing, "vehicleCode", il::str(design.id))) return false;
    bool ok = false;
    il::call(list, "Add", {listing}, nullptr, &ok);
    return ok;
}

static bool fill(Object* jeremy) {
    il::Uncollected still;
    Object* list = il::get<Object*>(jeremy, "Listings", nullptr);
    auto known = il::list(list);
    if (known.empty() || !known[0]) return false;
    Object *copy = listLike(list), *all = listLike(list), *extra[shelves] = {};
    for (Object*& one : extra)
        if (!(one = listLike(list))) return false;
    if (!copy || !all) return false;
    for (Object* one : known) il::call(copy, "Add", {one}), il::call(all, "Add", {one});
    int added = 0;
    for (auto& design : cars::designs)
        if (selling(design) && standFor(design)) added += addListing(extra[shelfOf(design.price)], known[0], design) && addListing(all, known[0], design);
    salesman.set(jeremy), whole.set(all), theirs.set(copy);
    for (int i = 0; i < shelves; i++) ours[i].set(extra[i]);
    logf("garage: the dealer has %d cars of the game and %d of ours", (int)known.size(), added);
    return added > 0;
}

static bool ready(Object* jeremy) {
    if (!il::alive(jeremy) || !rulesNow().dealer || !cars::offered(host)) return false;
    if (salesman.object != jeremy) return fill(jeremy);
    return std::any_of(std::begin(ours), std::end(ours), [](il::Held& one) { return !il::list(one.object).empty(); });
}

static void rename(Object* choices) {
    for (Object* choice : il::list(choices)) {
        const cars::Design* design = choice ? cars::find(il::text(il::get<Object*>(choice, "ChoiceLabel", nullptr))) : nullptr;
        std::string text = design ? il::text(il::get<Object*>(choice, "ChoiceText", nullptr)) : "";
        size_t price = text.find(" <color=");
        if (price != std::string::npos) il::setRef(choice, "ChoiceText", il::str(design->name + text.substr(price)));
    }
}

static void turnPage(Object* self, Object* choices, const char* text, const char* label) {
    Object* choice = il::create(il::cls("ScheduleOne.Dialogue", "DialogueChoiceData"));
    bool fresh = true, ok = false;
    if (choice) il::call(choice, ".ctor", {il::str(text), il::str(label), &fresh}, nullptr, &ok);
    if (!ok) return;
    il::call(self, "CreateRuntimeLink", {il::str(listLabel), il::get<Object*>(choice, "Guid", nullptr), il::str(listLabel)}, "String,String,String", &ok);
    if (ok) il::call(choices, "Add", {choice});
}

using ListFn = void (*)(Object*, Object*, Object**, Method*);
static ListFn originalList;

static void onList(Object* self, Object* label, Object** choices, Method* m) {
    Object* jeremy = il::get<Object*>(self, "Salesman", nullptr);
    if (il::text(label) != listLabel || !ready(jeremy)) {
        if (jeremy && jeremy == salesman.object) il::setRef(jeremy, "Listings", theirs.object);
        return originalList(self, label, choices, m);
    }
    int now = std::clamp(std::exchange(page, 0), 0, shelves), next = now;
    do next = (next + 1) % (shelves + 1);
    while (next && il::list(ours[next - 1].object).empty());
    il::setRef(jeremy, "Listings", now ? ours[now - 1].object : theirs.object);
    originalList(self, label, choices, m);
    il::setRef(jeremy, "Listings", whole.object);
    if (!choices || !*choices) return;
    rename(*choices);
    turnPage(self, *choices, turns[next].text, turns[next].label);
}

using PickFn = void (*)(Object*, Object*, Method*);
static PickFn originalPick;

static void onPick(Object* self, Object* label, Method* m) {
    std::string text = il::text(label);
    page = 0;
    for (int i = 1; i <= shelves; i++)
        if (text == turns[i].label) page = i;
    if (text == "BUY_ONLINE" || text == "BUY_CASH") {
        std::string code = il::text(il::get<Object*>(il::get<Object*>(self, "_selectedVehicle", nullptr), "vehicleCode", nullptr));
        if (cars::find(code)) logf("garage: %s bought at the dealer, %s", code.c_str(), text.c_str());
    }
    originalPick(self, label, m);
}

void hookDealer() {
    static bool tried;
    if (tried) return;
    tried = true;
    Class* talk = il::cls("ScheduleOne.Dialogue", "DialogueHandler_VehicleSalesman");
    Class* listing = il::nested(il::cls("ScheduleOne.NPCs.CharacterClasses", "Jeremy"), "DealershipListing");
    bool prefab = il::detour(il::code(il::method(il::cls("ScheduleOne.Vehicles", "VehicleManager"), "GetVehiclePrefab", 1)), (void*)onPrefab, (void**)&originalPrefab);
    bool name = prefab && il::detour(il::code(il::method(listing, "get_VehicleName", 0)), (void*)onName, (void**)&originalName);
    bool pick = name && il::detour(il::code(il::method(talk, "ChoiceCallback", 1)), (void*)onPick, (void**)&originalPick);
    bool list = pick && il::detour(il::code(il::method(talk, "ModifyChoiceList", 2)), (void*)onList, (void**)&originalList);
    logf("garage: dealer hooks %s %s %s %s", prefab ? "ok" : "failed", name ? "ok" : "failed", pick ? "ok" : "failed", list ? "ok" : "failed");
}

void dealerEnter(bool isHost) { dealerLeave(), host = isHost; }

void dealerLeave() {
    for (auto* held : {&salesman, &whole, &theirs}) held->set(nullptr);
    for (auto& held : ours) held.set(nullptr);
    page = 0;
}
}
