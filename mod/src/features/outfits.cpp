#include "outfits.hpp"
#include "character.hpp"
#include "inventory_slot.hpp"
#include "module.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <mutex>

namespace outfits {
namespace fs = std::filesystem;
struct Order { Ask ask; std::string name; };

static std::mutex lock;
static std::vector<Preset> own;
static character::Lines strange;
static Panel panel;
static std::vector<Order> orders;
static std::string wanted;
static bool ownDirty;
static std::atomic<DWORD> seenAt{0};
static std::atomic<bool> gaveHere{false}, demoOnly{false};

static Preset trying;
static int trialNumber;
static float refreshIn = -1, sinceLook, giftWait, sinceGift, settling;
static std::vector<inv::Item>& sewn = *new std::vector<inv::Item>;

static fs::path ownFile() { return fs::path(gameDir()) / L"leet-outfits.ini"; }
static fs::path givenFile() { return fs::path(gameDir()) / L"leet-outfits-given.ini"; }
static Class* clothingClass() { return il::cls("ScheduleOne.Clothing", "ClothingDefinition"); }

static std::vector<Preset> everything() {
    std::vector<Preset> all = own;
    all.insert(all.end(), readyMade().begin(), readyMade().end());
    return all;
}

static void rebuild() {
    std::vector<Row> rows;
    for (auto& p : everything()) {
        auto old = std::find_if(panel.rows.begin(), panel.rows.end(), [&](const Row& r) { return r.name == p.name; });
        rows.push_back(old != panel.rows.end() ? *old : Row{.name = p.name, .line = "", .own = rows.size() < own.size()});
    }
    panel.rows = rows;
    panel.trying = panel.renaming = -1;
    for (int i = 0; i < (int)rows.size(); i++)
        if (rows[i].name == trying.name) panel.trying = i;
}

static void load() {
    std::lock_guard g(lock);
    for (auto& [name, text] : character::readLines(ownFile()))
        if (Preset p; own.size() < ownRoom && unpack(name, text, p) && whyNotName(own, p.name).empty()) own.push_back(p);
        else strange.push_back({name, text});
    rebuild();
}

static void tell(const std::string& text) {
    std::lock_guard g(lock);
    panel.note = text;
}

static Object* localPlayer() {
    Object* me = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &me);
    return il::alive(me) ? me : nullptr;
}

struct Wardrobe {
    std::vector<std::unique_ptr<inv::GameSlot>> slots;
    Closet closet;
    inv::Slot* add(Object* slot) { return slot ? slots.emplace_back(std::make_unique<inv::GameSlot>(slot)).get() : nullptr; }
};

static bool openWardrobe(Wardrobe& w) {
    Object* me = localPlayer();
    Object* clothes = me ? il::get<Object*>(me, "Clothing", nullptr) : nullptr;
    Object* inventory = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"));
    std::vector<Object*> pack;
    if (!il::alive(clothes) || !inventory || !inv::backpack(pack, true)) return false;
    for (int i = 0; i < PartCount; i++)
        if (!(w.closet.worn[i] = w.add(il::call(clothes, "GetClothingSlot", {&i})))) return false;
    for (Object* s : il::list(il::get<Object*>(inventory, "hotbarSlots", nullptr)))
        if (inv::Slot* slot = w.add(s)) w.closet.bar.push_back(slot);
    for (Object* s : pack)
        if (inv::Slot* slot = w.add(s)) w.closet.pack.push_back(slot);
    return true;
}

static Object* garment(const std::string& id, int part) {
    Object* def = inv::definitionById(id);
    return def && il::isA(def, clothingClass()) && il::get<int>(def, "Slot", -1) == part ? def : nullptr;
}

static Object* sew(const Piece& p) {
    const char* donor = weapons::contentOpen() ? nullptr : weapons::donorOf(p.id);
    Object* def = garment(donor ? donor : p.id, p.part);
    int one = 1;
    Object* item = def ? il::call(def, "GetDefaultInstance", {&one}) : nullptr;
    if (item && p.colour >= 0 && il::get<bool>(def, "Colorable", false)) il::write(item, "Color", p.colour);
    return item;
}

static std::string nameOf(const Piece& p) {
    Object* def = garment(p.id, p.part);
    std::string name = def ? il::text(il::call(def, "get_Name")) : "";
    return name.empty() ? "an unknown piece" : name;
}

static std::string listed(const Preset& p, const Plan& plan, State state) {
    std::string out;
    for (size_t i = 0; i < p.pieces.size(); i++)
        if (plan.states[i] == state) out += (out.empty() ? "" : ", ") + nameOf(p.pieces[i]);
    return out;
}

static void describe(Row& row, const Preset& p, const Closet& closet) {
    Plan plan = outfits::plan(p, closet);
    int all = (int)p.pieces.size(), missing = plan.missing();
    row.ready = plan.possible();
    row.worn = !missing && plan.changes.empty() && !plan.lacking;
    row.line = row.worn ? "You are wearing this." : !missing ? "You own all " + std::to_string(all) + " pieces." : "You own " + std::to_string(all - missing) + " of " + std::to_string(all) + ". Missing: " + listed(p, plan, State::Missing) + ".";
    if (plan.lacking) row.line = "Needs " + std::to_string(plan.lacking) + " more free " + (plan.lacking == 1 ? "place" : "places") + " in your backpack.";
    if (std::string other = listed(p, plan, State::OtherColour); !other.empty()) row.line += " Other colour: " + other + ".";
}

static void lookAtRows() {
    std::vector<Preset> all;
    {
        std::lock_guard g(lock);
        all = everything();
    }
    Wardrobe w;
    if (!openWardrobe(w)) return;
    std::vector<Row> rows;
    for (auto& p : all) describe(rows.emplace_back(Row{.name = p.name, .line = ""}), p, w.closet);
    std::lock_guard g(lock);
    panel.loading = false;
    for (size_t i = 0; i < rows.size() && i < panel.rows.size(); i++)
        if (Row& r = panel.rows[i]; r.name == rows[i].name) r.line = rows[i].line, r.ready = rows[i].ready, r.worn = rows[i].worn;
}

static bool presetOf(const std::string& name, Preset& out) {
    std::lock_guard g(lock);
    auto all = everything();
    const Preset* p = find(all, name);
    if (p) out = *p;
    return p;
}

static void putOn(const std::string& name) {
    Preset p;
    Wardrobe w;
    if (!presetOf(name, p)) return;
    if (std::string why = inv::whyNotNow(); !why.empty()) return tell(why);
    if (settling > 0) return tell("Wait a moment before you change again.");
    if (!openWardrobe(w)) return tell("Your clothes are not ready yet. Try again in a moment.");
    Plan plan = outfits::plan(p, w.closet);
    if (plan.lacking) return tell("Your backpack has no room for what you are wearing. Nothing was changed.");
    if (!plan.possible()) return tell(plan.missing() ? "You do not own any other piece of this outfit." : "You are already wearing this.");
    Result result = apply(plan);
    settling = 1;
    if (result != Result::Undone) inv::carriedChanged();
    logf("outfits: put on %s, %d changes, %s", p.name.c_str(), (int)plan.changes.size(), result == Result::Done ? "ok" : result == Result::Undone ? "put back" : "could not be put back completely");
    endTrial();
    refreshIn = 0.25f;
    int missing = plan.missing();
    tell(result == Result::Done ? missing ? "Put on what you own. " + std::to_string(missing) + (missing == 1 ? " piece is" : " pieces are") + " missing." : "Outfit put on." : result == Result::Undone ? "The game did not accept the change. Everything is where it was." : "Something went wrong. Check your backpack before you save.");
}

static void keepWorn(const std::string& name) {
    Wardrobe w;
    Preset p{name, {}};
    if (!openWardrobe(w)) return tell("Your clothes are not ready yet. Try again in a moment.");
    for (int i = 0; i < PartCount; i++)
        if (inv::Slot* s = w.closet.worn[i]; s->count()) p.pieces.push_back({i, s->id(), colourOf(s->key())});
    if (p.pieces.empty()) return tell("You are not wearing anything to keep.");
    std::lock_guard g(lock);
    std::string why = own.size() >= ownRoom ? "There is room for 24 outfits. Delete one first." : whyNotName(own, name);
    panel.note = why.empty() ? "Outfit kept." : why;
    if (!why.empty()) return;
    own.push_back(p);
    ownDirty = true;
    rebuild();
}

static void tryOn(const std::string& name) {
    Preset p;
    if (!presetOf(name, p)) return;
    std::lock_guard g(lock);
    trying = p, trialNumber++;
    rebuild();
}

void endTrial() {
    if (trying.name.empty()) return;
    sewn.clear();
    std::lock_guard g(lock);
    trying = {}, trialNumber++;
    panel.trying = -1;
}

bool wornPieces(std::vector<Piece>& out) {
    Wardrobe w;
    if (!openWardrobe(w)) return false;
    for (int i = 0; i < PartCount; i++)
        if (inv::Slot* s = w.closet.worn[i]; s->count()) out.push_back({i, s->id(), colourOf(s->key())});
    return true;
}

void tryPieces(const std::vector<Piece>& pieces) {
    std::lock_guard g(lock);
    trying = {"shop", pieces}, trialNumber++;
}

int trialRevision() { return trialNumber; }
bool trial(std::vector<Object*>& clothes) {
    sewn.clear();
    for (auto& p : trying.pieces)
        if (Object* item = sew(p)) sewn.push_back(inv::keep(item)), clothes.push_back(item);
    return !trying.name.empty();
}

static void saveOwn() {
    character::Lines lines;
    {
        std::lock_guard g(lock);
        if (!ownDirty) return;
        ownDirty = false;
        for (auto& p : own) lines.push_back({p.name, pack(p)});
        lines.insert(lines.end(), strange.begin(), strange.end());
    }
    if (!character::writeLines(ownFile(), lines)) tell("The outfits file could not be written.");
}

static void obey() {
    std::vector<Order> now;
    {
        std::lock_guard g(lock);
        now.swap(orders);
    }
    for (auto& o : now) {
        if (o.ask == Ask::Wear) putOn(o.name);
        if (o.ask == Ask::Keep) keepWorn(o.name);
        if (o.ask == Ask::Try) tryOn(o.name);
        if (o.ask == Ask::Stop) endTrial();
        sinceLook = 9;
    }
    saveOwn();
}

static void change(const Answer& a) {
    bool mine = a.index >= 0 && a.index < (int)own.size();
    if (mine && a.index == panel.trying) orders.push_back({Ask::Stop, ""});
    if (a.ask == Ask::Drop && mine) own.erase(own.begin() + a.index), ownDirty = true, rebuild();
    if (a.ask != Ask::Rename || !mine) return;
    std::string why = whyNotName(own, a.name, a.index);
    if (!why.empty()) return void(panel.note = why);
    panel.rows[a.index].name = own[a.index].name = a.name;
    ownDirty = true;
    rebuild();
}

void page(std::string& note) {
    std::lock_guard g(lock);
    seenAt = GetTickCount();
    Answer a = drawPanel(panel);
    a.name = cleanName(a.name);
    if (a.ask == Ask::Keep && a.name.empty()) panel.note = whyNotName(own, "");
    else if (a.ask == Ask::Rename || a.ask == Ask::Drop) change(a);
    else if (a.ask != Ask::None && !demoOnly) orders.push_back({a.ask, a.ask == Ask::Keep ? a.name : panel.rows[a.index].name});
    if (!panel.note.empty()) note = panel.note, panel.note.clear();
}

std::vector<std::string> names() {
    std::lock_guard g(lock);
    std::vector<std::string> out;
    for (auto& p : readyMade()) out.push_back(p.name);
    for (auto& p : own) out.push_back(p.name);
    return out;
}

bool wear(const std::string& name) {
    Preset p;
    if (gaveHere || !presetOf(name, p)) return false;
    std::lock_guard g(lock);
    wanted = name;
    return true;
}

static std::string whoAmI(Object* player) {
    int seed = il::value(il::callStatic(il::cls("ScheduleOne.DevUtilities", "GameManager"), "get_Seed"), 0);
    std::string code = il::text(il::call(player, "get_PlayerCode"));
    return seed && !code.empty() ? "world-" + std::to_string(seed) + "/" + code : "";
}

static std::string saveStamp() {
    Object* loader = il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager"));
    std::string folder = loader ? il::text(il::call(loader, "get_LoadedGameFolderPath")) : "";
    if (folder.empty()) return "";
    fs::path file = fs::path((const char8_t*)folder.c_str()) / L"Time.json";
    std::error_code e;
    auto when = fs::last_write_time(file, e);
    std::string stamp = e ? "" : inv::stampOf(inv::readText(file.wstring()));
    return stamp.empty() ? "" : stamp + "@" + std::to_string((long long)when.time_since_epoch().count());
}

static bool flag(const char* space, const char* type, const char* getter) {
    Object* o = il::singleton(il::cls(space, type));
    return o && il::value(il::call(o, getter), false);
}

static bool settled(Object* player) {
    if (il::value(il::callStatic(il::cls("ScheduleOne.DevUtilities", "GameManager"), "get_IS_TUTORIAL"), true)) return false;
    if (!il::get<bool>(player, "<_hasCompletedIntro>k__BackingField", false)) return false;
    return !flag("ScheduleOne.Cutscenes", "IntroManager", "get_IsPlaying") && !flag("ScheduleOne.CharacterCreator", "CharacterCreator", "get_IsOpen") && !flag("ScheduleOne.Persistence", "SaveManager", "get_IsSaving");
}

static void giftOver(const char* why) {
    logf("outfits: starting outfit %s", why);
    gaveHere = true;
    std::lock_guard g(lock);
    wanted.clear();
}

static std::vector<Given> readGiven() {
    std::vector<Given> out;
    for (auto& [who, text] : character::readLines(givenFile()))
        if (Given g; unpack(who, text, g)) out.push_back(g);
    return out;
}

static bool writeGiven(const std::vector<Given>& all) {
    character::Lines lines;
    for (auto& g : all) lines.push_back({g.who, pack(g)});
    return character::writeLines(givenFile(), lines);
}

static bool hasOurs(const Preset& p) {
    return std::any_of(p.pieces.begin(), p.pieces.end(), [](const Piece& piece) { return weapons::donorOf(piece.id) != nullptr; });
}

static void give(const Preset& p, const std::string& who, const std::string& stamp) {
    Wardrobe w;
    if (!inv::whyNotNow().empty() || !openWardrobe(w)) return;
    std::vector<std::pair<int, inv::Item>> made;
    for (auto& piece : p.pieces)
        if (Object* item = sew(piece)) made.push_back({piece.part, inv::keep(item)});
    Plan plan = gift(w.closet, made);
    if (!plan.possible()) return giftOver(plan.lacking ? "not given, there is no room for the old clothes" : "not given, nothing in it can be worn");
    auto before = readGiven(), after = before;
    std::erase_if(after, [&](const Given& g) { return g.who == who; });
    after.insert(after.begin(), {who, stamp, p.name});
    if (!writeGiven(after)) return giftOver("not given, the record could not be written");
    settling = 1;
    if (Result result = apply(plan); result != Result::Done) {
        if (result == Result::Undone) writeGiven(before);
        return giftOver("not given, the game did not accept it");
    }
    inv::carriedChanged();
    refreshIn = 0.25f;
    giftOver(("given: " + p.name + ", " + std::to_string(made.size()) + " of " + std::to_string(p.pieces.size()) + " pieces").c_str());
}

static void gifting(const Frame& f) {
    std::string name;
    Preset p;
    {
        std::lock_guard g(lock);
        name = wanted;
    }
    sinceGift += f.dt;
    if (name.empty() || sinceGift < 0.5f) return;
    giftWait += sinceGift;
    sinceGift = 0;
    std::string who = whoAmI(f.player);
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    if (who.empty() || !time || !settled(f.player)) return void(giftWait = 0);
    if (giftWait < 1.5f) return;
    if (il::value(il::call(time, "get_ElapsedDays"), 1) > 0) return giftOver("not given, this world is not new");
    std::string stamp = f.host ? saveStamp() : "";
    if (!mayGive(readGiven(), who, stamp)) return giftOver("not given again");
    if (!presetOf(name, p)) return giftOver("not given, it was deleted");
    if (hasOurs(p) && !weapons::contentOpen() && giftWait < 40) return;
    give(p, who, stamp);
}

static void enter(const Frame&) {
    gaveHere = false;
    sewn.clear(), settling = 0;
    trying = {}, trialNumber++;
    refreshIn = -1, sinceLook = 9, giftWait = sinceGift = 0;
    std::lock_guard g(lock);
    panel.loading = true;
    orders.clear();
}

static void tick(const Frame& f) {
    if (!f.player) return;
    settling = f.host ? 0 : std::max(0.f, settling - f.dt);
    obey();
    gifting(f);
    if (refreshIn > 0 && (refreshIn -= f.dt) <= 0) trialNumber++;
    sinceLook += f.dt;
    if (GetTickCount() - seenAt > 400 || sinceLook < 0.7f) return;
    sinceLook = 0;
    lookAtRows();
}

static void leave() {
    endTrial();
    gaveHere = false;
    std::lock_guard g(lock);
    wanted.clear();
    orders.clear();
}

static void demo() {
    static bool begun;
    if (begun) return;
    begun = true;
    char text[16] = "";
    GetEnvironmentVariableA("LEET_CHARACTER", text, sizeof text);
    if (!*text) return;
    std::lock_guard g(lock);
    demoOnly = true, panel.loading = false;
    own = {{"Friday", readyMade()[9].pieces}, {"Work days", readyMade()[3].pieces}};
    rebuild();
    for (size_t i = 0; i < panel.rows.size(); i++) panel.rows[i].line = i % 3 ? "You own 3 of 5. Missing: Blazer, Dress Shoes." : "You own all 5 pieces.", panel.rows[i].ready = true;
    panel.rows[2].line = "You are wearing this.", panel.rows[2].worn = true, panel.rows[2].ready = false;
    panel.rows[5].line = "Needs 2 more free places in your backpack.", panel.rows[5].ready = false;
    panel.trying = 0;
}
}

extern const Module outfitsModule;
const Module outfitsModule{.name = "outfits", .load = outfits::load, .enter = outfits::enter, .tick = outfits::tick, .leave = outfits::leave, .demo = outfits::demo};
