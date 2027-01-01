#include "character.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "outfits.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <atomic>
#include <mutex>

namespace character {
static std::mutex lock;
static Shown shown;
static Look steady, first;
static std::vector<Look> past, future;
static int revision;
static bool demoOnly;
static std::atomic<bool> open{false}, openAsked{false}, inWorld{false};
static std::atomic<int> leaveAsk{0};
static std::atomic<bool> savesDirty{false};
static DWORD warned;

static Extras mine;
static std::string worldKey;
static bool loaded;
static float sincePoll, openWait;

static void begin(const Look& look) {
    std::lock_guard g(lock);
    shown.look = steady = first = look;
    shown.view = {};
    shown.note.clear();
    past.clear(), future.clear();
    revision++;
    warned = 0;
}

static void put(const Look& look) {
    shown.look = steady = look;
    revision++;
}

static void step(std::vector<Look>& from, std::vector<Look>& to) {
    if (from.empty()) return;
    to.push_back(shown.look);
    Look next = from.back();
    from.pop_back();
    put(next);
}

static void settle() {
    if (shown.look == steady) return;
    past.push_back(steady);
    if (past.size() > 60) past.erase(past.begin());
    future.clear();
    steady = shown.look;
}

static void replace(const Look& look) {
    shown.look = look;
    settle();
    revision++;
}

static void keepLook(const std::string& name) {
    auto same = std::find_if(shown.saved.begin(), shown.saved.end(), [&](const Saved& s) { return s.name == name; });
    if (same != shown.saved.end()) same->look = shown.look;
    else if (shown.saved.size() < 24) shown.saved.push_back({name, shown.look});
    else return void(shown.note = "There is room for 24 looks. Delete one first.");
    shown.note = "Look kept.";
    savesDirty = true;
}

static void rename(int index, std::string name) {
    name = outfits::cleanName(name);
    bool taken = std::any_of(shown.saved.begin(), shown.saved.end(), [&](const Saved& s) { return &s != &shown.saved[index] && s.name == name; });
    if (name.empty() || taken) return void(shown.note = name.empty() ? "Type a name first." : "Another look already has this name.");
    shown.saved[index].name = name;
    shown.note = "Look renamed.";
    savesDirty = true;
}

static void leaving() {
    bool unsaved = !(shown.look == first);
    if (unsaved && (!warned || GetTickCount() - warned > 5000)) {
        warned = GetTickCount();
        shown.note = "Not saved yet. Press Cancel again to leave without saving.";
    } else leaveAsk = 2;
}

static void answer(const Answer& a) {
    if (a.changed) revision++;
    if (a.settled) settle();
    bool valid = a.index >= 0 && a.index < (int)shown.saved.size();
    switch (a.ask) {
        case Ask::Save: leaveAsk = 1; break;
        case Ask::Cancel: leaving(); break;
        case Ask::Undo: step(past, future); break;
        case Ask::Redo: step(future, past); break;
        case Ask::Reset: replace(first); break;
        case Ask::Keep: keepLook(a.name); break;
        case Ask::Load: if (valid) replace(shown.saved[a.index].look); break;
        case Ask::Drop: if (valid) shown.saved.erase(shown.saved.begin() + a.index), savesDirty = true; break;
        case Ask::Rename: if (valid) rename(a.index, a.name); break;
        case Ask::None: break;
    }
}

static void draw() {
    if (!open) return;
    std::lock_guard g(lock);
    shown.canUndo = !past.empty(), shown.canRedo = !future.empty();
    answer(drawEditor(shown));
    if (demoOnly) leaveAsk = 0;
}

static bool covers() { return open; }
static void close() {
    std::lock_guard g(lock);
    leaving();
    if (demoOnly) open = false;
}

static void settings() {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10 * ui::G);
    if (ui::gameButton("Edit my character", {220 * ui::G, 32 * ui::G}, 0x707070, 0x4D4D4D, 15) && inWorld) openAsked = true;
    ui::hintText("Body, skin, face, hair, tattoos and scars. Friends without this mod see a normal character.");
}

static void load() {
    std::lock_guard g(lock);
    shown.saved = loadLooks();
    declareClothes();
}

static void menu() {
    static DWORD last;
    if (GetTickCount() - last < 100) return;
    last = GetTickCount();
    registerClothes(false);
}

static Object* currentOf(Object* player) { return il::call(player, "get_CurrentAppearance"); }

bool ownLook(Object* player, Look& out) {
    Object* now = loaded ? currentOf(player) : nullptr;
    if (now) out = readLook(now, mine);
    return now != nullptr;
}

static void loadMine(Object* player) {
    int seed = il::value(il::callStatic(il::cls("ScheduleOne.DevUtilities", "GameManager"), "get_Seed"), 0);
    std::string code = il::text(il::call(player, "get_PlayerCode"));
    if (!seed || code.empty() || !currentOf(player)) return;
    worldKey = "world-" + std::to_string(seed) + "/" + code;
    mine = loadExtras(worldKey);
    loaded = true;
    logf("character: extras for this world %s", mine.plain() ? "are plain" : "loaded");
}

static void applyEveryone(Object* player) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    for (Object* p : il::list(all)) {
        if (!il::alive(p)) continue;
        bool me = il::nativePtr(p) == il::nativePtr(player);
        applyBody(il::get<Object*>(p, "Avatar", nullptr), me ? mine : sharedBy(il::text(il::call(p, "get_PlayerCode"))));
    }
    Object* view = il::singleton(il::cls("ScheduleOne.PlayerScripts", "ViewmodelAvatar"));
    if (view) applyBody(il::get<Object*>(view, "Avatar", nullptr), mine, true);
}

static bool apply(Object* player) {
    Look look;
    {
        std::lock_guard g(lock);
        look = shown.look;
    }
    Object* next = writeLook(currentOf(player), look);
    bool ok = false;
    if (next) il::call(player, "SetAppearance_Server", {next}, nullptr, &ok);
    if (!ok) return logf("character: the look could not be applied"), false;
    mine = look.extras;
    logf("character: look applied, extras %s", saveExtras(worldKey, mine) ? "saved" : "not saved");
    shareExtras(mine);
    applyEveryone(player);
    return true;
}

static void openNow(const Frame& f) {
    Object* now = loaded ? currentOf(f.player) : nullptr;
    if (!now) return weapons::say("Your character is not ready yet. Try again in a moment.");
    Object* free = il::callStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "get_LocalPlayerState");
    if (!free || !il::value(il::call(free, "get_IsActive"), false)) return weapons::say("You can not change your character right now.");
    Look look = readLook(now, mine);
    begin(look);
    if (studioOpen(f.player, f.camera)) open = true;
    else weapons::say("The character room could not be opened.");
}

static void opening(const Frame& f) {
    if (openAsked.exchange(false)) {
        openWait = 0.35f;
        Object* menu = il::singleton(il::cls("ScheduleOne.UI", "PauseMenu"));
        if (menu && il::value(il::call(menu, "get_IsPaused"), false)) il::call(menu, "Resume");
    }
    if (openWait <= 0) return;
    openWait -= f.dt;
    if (openWait <= 0 && !open) openNow(f);
}

static void editing(const Frame& f) {
    if (studioLost()) {
        leaveAsk = 0, open = false;
        outfits::endTrial();
        studioClose(f.camera, true);
        return logf("character: editor closed because the game opened something else");
    }
    Look look;
    View view;
    int now;
    {
        std::lock_guard g(lock);
        look = shown.look, view = shown.view, now = revision;
    }
    studioTick(f.player, f.camera, look, now, view, f.dt);
    int ask = leaveAsk.exchange(0);
    if (!ask) return;
    if (ask == 1 && !apply(f.player)) {
        std::lock_guard g(lock);
        shown.note = "The game did not accept this look. Nothing was changed.";
        return;
    }
    open = false;
    outfits::endTrial();
    studioClose(f.camera);
}

static void enter(const Frame&) {
    registerClothes(true);
    loaded = false, mine = {}, worldKey.clear();
    openAsked = false, openWait = 0, leaveAsk = 0, sincePoll = 0;
    inWorld = true;
}

static void tick(const Frame& f) {
    if (!f.player) return;
    opening(f);
    if (open) editing(f);
    if (savesDirty.exchange(false)) {
        std::lock_guard g(lock);
        if (!saveLooks(shown.saved)) shown.note = "The looks file could not be written.";
    }
    sincePoll += f.dt;
    if (sincePoll < 0.25f) return;
    sincePoll = 0;
    registerClothes(true);
    stockClothes(weapons::contentOpen());
    if (!loaded) loadMine(f.player);
    if (!loaded) return;
    shareExtras(mine);
    applyEveryone(f.player);
}

static void leave() {
    inWorld = false, open = false;
    studioClose(nullptr);
    forgetClothingShop();
    forgetBodies();
}

static void demo() {
    static bool begun;
    if (begun) return;
    begun = true;
    char text[16] = "";
    GetEnvironmentVariableA("LEET_CHARACTER", text, sizeof text);
    if (!*text) return;
    Look look;
    look.extras.build = 0.35f, look.extras.definition = 0.4f;
    look.marks = {{"freckles", 0.4f}, {"leftarmheart", 1}};
    begin(look);
    std::lock_guard g(lock);
    Look other = look;
    other.hair = "afro", other.skin = {0.35f, 0.22f, 0.15f};
    shown.saved = {{"Everyday", look}, {"Night out", other}};
    shown.placeholder = demoOnly = true;
    open = true;
}
}

extern const Module characterModule;
const Module characterModule{.name = "character", .load = character::load, .menu = character::menu, .enter = character::enter, .tick = character::tick, .leave = character::leave, .draw = character::draw, .settings = character::settings, .covers = character::covers, .close = character::close, .demo = character::demo};
