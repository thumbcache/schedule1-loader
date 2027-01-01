#include "club.hpp"
#include "drinks.hpp"
#include "fights.hpp"
#include "fights_vault.hpp"
#include "gangs.hpp"
#include "npcs.hpp"
#include "police.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "substances.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <utility>

namespace club {
Options options;
static constexpr float cameNear = 60, wentAway = 90;

static nights::Vault vault{L"leet-club.ini", "club"};
static nights::Travel travel;
static nights::Prompt street, inner;
static nights::Music music;
static Night& night = *new Night;
static std::mutex lock;
static std::pair<std::string, std::string>& note = *new std::pair<std::string, std::string>;
static float noteTime;
static std::atomic<bool> dirty{false};
static bool inWorld, inside, nearby;
static float shut, report, thirst;
static int ordered = -1;

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-club-options.ini"; }
static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        if (line == "on=0") options.on = false;
        if (line == "music=0") options.music = false;
        if (line == "moving=0") options.moving = false;
    }
}
static void save() { std::ofstream(optionFile()) << "on=" << options.on << "\nmusic=" << options.music << "\nmoving=" << options.moving << '\n'; }

static float dice() {
    static std::mt19937 rng(std::random_device{}());
    return float(rng() >> 8) / 16777216.f;
}

static void tell(const std::string& title, const std::string& line, float seconds = 5) {
    std::lock_guard g(lock);
    note = {title, line}, noteTime = seconds;
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    night = {};
    vault.open(key, worldTime, [](const std::string& text) { return unpack(text, night); });
}

void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    Frame f;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &f.player);
    if (inWorld && il::alive(f.player) && within(nights::feet(f))) {
        nights::placeNow(f, streetAt);
        inside = false;
        tell("Saving", "You stepped outside so the save is not stuck in the club");
        logf("club: moved outside for the save");
    }
    vault.before(key, stamp, worldTime, pack(night));
}
void afterSave(const std::string& key, unsigned long long worldTime) { vault.after(key, worldTime); }

static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static int timeNow() { return il::value(il::call(clock(), "get_CurrentTime"), 1200); }
static int dayNow() { return il::value(il::call(clock(), "get_ElapsedDays"), 0); }

static void putOut(const std::string& title, const std::string& line) {
    if (travel.busy()) return;
    travel.go(streetAt);
    tell(title, line);
    logf("club: outside, %s", title.c_str());
}

static void enterClub(bool open) {
    if (travel.busy() || nights::saving()) return street.refused("busy or saving");
    Door d = knock(night, open && peopleHere(), gangs::cashNow(), crime::stars());
    tell(d.ok ? "The Undertow" : d.text, d.ok ? d.text : "", 3.5f);
    if (!d.ok) return street.refused(d.text);
    if (d.pay) game::addCash(-(float)d.pay);
    entered(night), troubled();
    travel.go(entryAt);
    logf("club: let in, %d paid", d.pay);
}

static void doors(const Frame& f, bool open, bool ready) {
    if (!ready) return street.remove(), inner.remove();
    if (!il::alive(street.interact.object)) {
        bool ok = street.make("leet club door", {-43.35f, -2.8f, 157}, {0.5f, 2.2f, 2.4f}, 3.f);
        ok &= inner.make("leet club way out", {-44.6f, -2.8f, 157}, {0.5f, 2.2f, 2.2f}, 3.f);
        logf("club: doors %s", ok ? "ok" : "failed");
    }
    street.say(!open ? "The Undertow, open 8 pm to 4 am" : night.entries ? "Go in" : "Go in, $" + std::to_string(cover));
    inner.say("Leave the club");
    if (street.used(f, !inside)) enterClub(open);
    if (inner.used(f, inside) && !travel.busy()) travel.go(streetAt);
}

static void caught(Catch how, int buyer) {
    if (how == Catch::None) return buyerSays(buyer, "Nice. I was never here.");
    if (how == Catch::Warned) return bouncerSays("I saw that. Once more and you are out."), tell("You were seen", "The next time they throw you out");
    logf("club: caught, %d", (int)how);
    if (how == Catch::Out) return bouncerSays("That's it. Out."), putOut("Thrown out", "Come back tomorrow night");
    if (buyer == night.spy) buyerSays(buyer, "Police! Nobody move!");
    putOut("The police were called", "You slip out of the door. Run");
    report = 2.2f;
}

static void sell(const Frame& f, const Asked& a) {
    float factor = factorOf(night, a.buyer);
    if (!wants(night, a.buyer) || !npcs::sellOne({a.goods, a.price}, factor)) return buyerSays(a.buyer, "Where did it go? Forget it.");
    bool looks = false;
    float away = bouncerAway(nights::feet(f), looks);
    Sold s = sold(night, a.buyer, a.price, away, looks, dice);
    logf("club: sold one for %d, bouncer %.0f m away", a.price, away);
    caught(s.how, a.buyer);
}

static void pour(const Frame& f) {
    if (ordered < 0 || (thirst -= f.dt) > 0 || nights::talking(f) || nights::saving()) return;
    const Drink& d = drinkOf(std::exchange(ordered, -1));
    if (gangs::cashNow() < (float)d.price) return barSays("That is not enough money.");
    drinks::Result r;
    r.sips = d.sips, r.quality = 60, r.proof = d.proof;
    if (!substances::consume(drinks::doseOf(d.item, drinks::packValue(r)))) return barSays("Finish the last one first.");
    game::addCash(-(float)d.price);
    barSays("There you go.");
    static bool told;
    if (!told) told = true, logf("club: first drink served");
}

static void requests(const Frame& f) {
    Asked a = asked();
    if (!inside || nights::saving()) return;
    if (a.drink >= 0) ordered = a.drink, thirst = 0.5f;
    if (a.buyer >= 0) sell(f, a);
}

static void callPolice(const Frame& f) {
    if (report <= 0 || (report -= f.dt) > 0) return;
    if (!crime::options.enabled) return;
    crime::take({0, crime::codeOf(f.player), crime::Deed::Dealing, crime::spot(streetAt), 2, 0, true});
}

static void watch(bool open, bool ready, float dt) {
    if (!inside || travel.busy()) return void(shut = 0);
    if (troubled()) return night.barred = true, putOut("Thrown out", "No fighting in the club");
    if (open && ready && crime::stars() > 0) return putOut("Get out", "Nobody wants the police in here");
    shut = open && ready ? 0 : shut + dt;
    if (shut > 2) putOut("Closing time", "The lights are on and everybody goes home");
}

static void enter(const Frame& f) {
    if (!f.host) vault.close();
    if (!vault.loaded) night = {};
    inWorld = true, inside = nearby = false;
    shut = report = thirst = 0, ordered = -1, travel.left = 0;
}

static void leave() {
    inWorld = inside = false;
    vault.close();
    clearPeople(), clearSet(), music.remove(), street.remove(), inner.remove();
    night = {}, travel.left = 0;
    std::lock_guard g(lock);
    noteTime = 0;
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!inWorld || !il::alive(f.player)) return;
    if (!nights::saving()) travel.tick(f.dt);
    Vec3 at = nights::feet(f);
    inside = within(at);
    float away = std::hypot(at.x - floorAt.x, at.z - floorAt.z);
    nearby = away < (nearby ? wentAway : cameNear);
    int now = timeNow();
    bool open = options.on && f.host && vault.ready() && openAt(now);
    if (open) newNight(night, nightOf(dayNow(), now), crime::bounty(), dice);
    bool ready = setTick(f.host && options.on && (nearby || inside), f.seconds);
    peopleTick(f, night, open && ready && (nearby || inside));
    music.play(open && ready && options.music, "PartyBus_Muffled_Full_Track", floorAt + Vec3{-5.5f, 1.6f, 0}, 0.55f, inside ? 7.f : 5.f, 45);
    doors(f, open, ready);
    requests(f), pour(f), callPolice(f);
    cool(night, f.dt);
    watch(open, ready, f.dt);
}

static void draw() {
    std::pair<std::string, std::string> words;
    float left = 0;
    {
        std::lock_guard g(lock);
        words = note, left = noteTime = std::max(0.f, noteTime - ImGui::GetIO().DeltaTime);
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    nights::drawPrompt();
    travel.curtain();
    if (left > 0 && !words.first.empty()) fights::banner(words.first, words.second, std::min(1.f, left * 2));
}

static void settings() {
    bool on = options.on, music_ = options.music, moving = options.moving;
    if (ui::gameTick("Nightclub", on)) options.on = on, dirty = true;
    if (on && ui::gameTick("Club music", music_)) options.music = music_, dirty = true;
    if (on && ui::gameTick("Moving club lights", moving)) options.moving = moving, dirty = true;
    ui::hintText("The Undertow in Northtown, 8 pm to 4 am. Guests pay more than the street, but keep an eye on the bouncer. Only the host can go in for now.");
}
}

extern const Module clubModule;
const Module clubModule = {.name = "Nightclub", .load = club::load, .save = club::save, .enter = club::enter, .tick = club::tick, .leave = club::leave, .draw = club::draw, .settings = club::settings};
