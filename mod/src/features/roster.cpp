#include "roster.hpp"
#include "game.hpp"
#include "hook.hpp"
#include "il2cpp.hpp"
#include "party.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <utility>

namespace roster {
Options options;
static constexpr const char* statusKey = "leet.status";
static constexpr float tagReach = 60;

struct Soul {
    std::string code, name;
    unsigned colour = 0xFFFFFF;
    Status status;
    bool me = false, host = false, told = false, clear = false;
    il::Held poi, poiUi, label;
    std::string poiText;
    int poiShow = -1;
    Heard heard;
    Vec3 mark;
};

static std::mutex lock;
static View& shared = *new View;
static std::map<std::string, Soul>& souls = *new std::map<std::string, Soul>;
static std::atomic<bool> showing{false}, dirty{false}, markAsked{false}, phoneTap{false}, mayHold{false}, swallowed{false};
static Hold hold;
static Status mine;
static std::string sent;
static double sentAt, inWorldSince;
static bool inWorld, demoOn, markChanged;
static il::Held toggle;

static double now() { return GetTickCount64() / 1000.0; }
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static bool flag(Object* o, const char* getter) { return il::alive(o) && il::value(il::call(o, getter), false); }
static float length(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-players.ini"; }
static std::vector<std::pair<const char*, std::atomic<bool>*>> switches() {
    return {{"list", &options.list}, {"tags", &options.tags}, {"map", &options.map}, {"marks", &options.marks}, {"news", &options.news}};
}
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);) {
        for (auto [name, value] : switches())
            if (line.rfind(std::string(name) + "=", 0) == 0) *value = line.back() == '1';
        for (auto [name, key] : {std::pair{"listkey=", &options.listKey}, {"markkey=", &options.markKey}})
            if (line.rfind(name, 0) == 0) *key = std::clamp(std::atoi(line.c_str() + 8), 0, 254);
    }
}
static void save() {
    std::ofstream f(file());
    for (auto [name, value] : switches()) f << name << '=' << *value << '\n';
    f << "listkey=" << options.listKey << "\nmarkkey=" << options.markKey << '\n';
}

static Object* phoneMenu() { return il::singleton(il::cls("ScheduleOne.UI", "GameplayMenu")); }

using PressedFn = bool (*)(Object*, Method*);
static PressedFn originalPressed;
static bool onPressed(Object* self, Method* m) {
    bool pressed = originalPressed(self, m);
    if (!self || self != toggle.object) return pressed;
    if (phoneTap) return true;
    if (!pressed || !options.list || !mayHold || options.listKey != VK_TAB || !(GetAsyncKeyState(VK_TAB) & 0x8000) || (GetAsyncKeyState(VK_MENU) & 0x8000)) return pressed;
    swallowed = true;
    return false;
}

static void hookPhone() {
    static bool tried;
    if (tried) return;
    tried = true;
    Method* m = il::method(il::cls("UnityEngine.InputSystem", "InputAction"), "WasPressedThisFrame", 0);
    bool ok = m && il::detour(il::code(m), (void*)onPressed, (void**)&originalPressed);
    logf("players: phone key hook %s", ok ? "ok" : "failed");
}

static void findToggle() {
    static double tried;
    if (il::alive(toggle.object) || toggle.object || now() - tried < 2) return;
    tried = now();
    Object* reference = phoneMenu() ? il::get<Object*>(phoneMenu(), "_toggleAction", nullptr) : nullptr;
    Object* action = il::alive(reference) ? il::call(reference, "get_action") : nullptr;
    if (!action) return;
    toggle.set(action);
    logf("players: phone key found");
}

static void holdTick(const Frame& f) {
    static bool was;
    static double pressedAt;
    phoneTap = false;
    bool typing = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), false);
    bool free = options.list && f.focused && !f.paused && !f.covered && !typing && !flag(phoneMenu(), "get_IsOpen");
    int key = options.listKey;
    bool held = key && f.focused && (GetAsyncKeyState(key) & 0x8000);
    mayHold = free && originalPressed;
    if (swallowed.exchange(false)) hold.begin(now(), true);
    else if (held && !was) pressedAt = free ? now() : 0;
    else if (held && free && !hold.down && pressedAt > 0 && now() - pressedAt > 0.1) hold.begin(pressedAt, false), pressedAt = 0;
    if (!held) pressedAt = 0;
    was = held;
    if (hold.step(held, free, now())) phoneTap = true;
    showing = hold.shown;
}

static std::vector<Object*> players() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    auto out = il::list(all);
    std::erase_if(out, [](Object* p) { return !il::alive(p); });
    return out;
}
static std::string codeOf(Object* p) { return il::text(il::call(p, "get_PlayerCode")); }

static int solidMask() {
    static int mask;
    if (mask) return mask;
    mask = ~((1 << 2) | (1 << 5));
    for (const char* name : {"Player", "NPC", "Invisible", "Vehicle"})
        if (int layer = il::value(il::callStatic(unity("LayerMask"), "NameToLayer", {il::str(name)}), -1); layer >= 0) mask &= ~(1 << layer);
    return mask;
}
struct Hit { Vec3 at, normal; unsigned face; float distance; float uv[2]; int collider; };
static bool ray(Vec3 from, Vec3 way, float reach, Hit& hit) {
    int mask = solidMask(), ignore = 1;
    return il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &way, &hit, &reach, &mask, &ignore}, "Vector3"), false);
}
static bool clearTo(Vec3 from, Vec3 to) {
    Vec3 way = to - from;
    float reach = length(way);
    Hit hit{};
    return reach < 1 || !ray(from, way * (1 / reach), reach - 0.4f, hit);
}

static int pingNow(bool host) {
    if (host) return 0;
    Object* time = il::callStatic(il::cls("FishNet", "InstanceFinder"), "get_TimeManager");
    return il::alive(time) ? (int)std::min<long long>(il::value(il::call(time, "get_RoundTripTime"), 0LL), 9999) : -1;
}

static Doing doingOf(const Frame& f, float health) {
    if (health <= 0 || il::get<bool>(f.player, "<IsUnconscious>k__BackingField", false)) return Doing::Down;
    if (il::get<bool>(f.player, "<IsArrested>k__BackingField", false)) return Doing::Arrested;
    if (flag(f.player, "get_IsSleeping")) return Doing::Asleep;
    if (f.paused || f.covered) return Doing::Menu;
    if (flag(f.player, "get_IsInVehicle")) return Doing::Driving;
    return il::get<bool>(f.player, "<IsSkating>k__BackingField", false) ? Doing::Skating : Doing::OnFoot;
}

static void readMine(const Frame& f) {
    Object *body = il::get<Object*>(f.player, "Health", nullptr), *crime = il::get<Object*>(f.player, "CrimeData", nullptr);
    float health = il::alive(body) ? il::value(il::call(body, "get_CurrentHealth"), 100.f) : 100;
    mine.health = std::clamp((int)std::ceil(health / 5) * 5, 0, 100);
    mine.stars = il::alive(crime) ? std::clamp(il::value(il::call(crime, "get_CurrentPursuitLevel"), 0), 0, 4) : 0;
    mine.ping = steadyPing(mine.ping, pingNow(f.host));
    mine.doing = doingOf(f, health);
}

static void logLine(bool host) {
    static int last = -1;
    static double at = -100;
    int strength = bars(mine.ping);
    if (host || strength == last || now() - at < 15) return;
    last = strength, at = now();
    party::log(mine.ping < 0 ? "no answer time from the host" : "answer time to the host " + std::to_string(mine.ping) + " ms");
}

static Class* matchmaking() { return il::cls("Steamworks", "SteamMatchmaking"); }
static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}

static void tellFriends(uint64_t lobby) {
    std::string text = pack(mine);
    if (!lobby || text == sent || now() - sentAt < (markChanged ? 0.3 : 2.0)) return;
    il::callStatic(matchmaking(), "SetLobbyMemberData", {&lobby, il::str(statusKey), il::str(text)});
    sent = text, sentAt = now(), markChanged = false;
}

static void hear(uint64_t lobby, Soul& s) {
    uint64_t id = std::strtoull(s.code.c_str(), nullptr, 10);
    std::string text = lobby && id ? il::text(il::callStatic(matchmaking(), "GetLobbyMemberData", {&lobby, &id, il::str(statusKey)})) : "";
    Status next;
    s.told = unpack(text, next);
    if (!s.told) return;
    s.status = next;
    if (freshMark(s.heard, next.mark.turn, now())) s.mark = {next.mark.x, next.mark.y, next.mark.z};
}

static void dropPoi(Soul& s) {
    Object* poi = s.poi.object;
    if (il::alive(poi) && s.poiShow >= 0) {
        il::write(poi, "MainTextVisibility", s.poiShow);
        il::call(poi, "SetMainText", {il::str(s.name)});
    }
    s.poi.set(nullptr), s.poiUi.set(nullptr), s.poiText.clear(), s.poiShow = -1;
}
static void dropLabel(Soul& s) {
    if (il::alive(s.label.object)) {
        float always = 0;
        il::call(s.label.object, "ShowText", {il::str(s.name), &always});
    }
    s.label.set(nullptr);
}

static void nameOnMap(Object* player, Soul& s) {
    Object* poi = il::get<Object*>(player, "PoI", nullptr);
    if (!options.map || !il::alive(poi)) return dropPoi(s);
    Object* ui = il::call(poi, "get_UI");
    if (!il::alive(ui)) return;
    std::string text = s.name + (s.told && s.status.doing != Doing::OnFoot && s.status.doing != Doing::Menu ? " (" + doingText(s.status.doing) + ")" : "");
    if (poi == s.poi.object && ui == s.poiUi.object && text == s.poiText) return;
    if (poi != s.poi.object) s.poi.set(poi), s.poiShow = il::get<int>(poi, "MainTextVisibility", 1);
    s.poiUi.set(ui), s.poiText = text;
    il::write(poi, "MainTextVisibility", 1);
    il::call(poi, "SetMainText", {il::str(text)});
    Object* words = il::get<Object*>(poi, "mainLabel", nullptr);
    if (!il::alive(words)) return;
    struct { float r, g, b, a; } tint{(s.colour >> 16 & 255) / 255.f, (s.colour >> 8 & 255) / 255.f, (s.colour & 255) / 255.f, 1};
    bool on = true;
    il::call(il::call(words, "get_gameObject"), "SetActive", {&on});
    il::call(words, "set_color", {&tint});
    static bool told;
    if (!told) told = true, logf("players: a friend is named on the map");
}

static void ownLabel(Object* player, Soul& s) {
    Object* label = il::get<Object*>(player, "NameLabel", nullptr);
    if (!options.tags) return dropLabel(s);
    if (!il::alive(label)) return;
    if (label != s.label.object) s.label.set(label);
    if (!il::text(il::call(label, "get_ShownText")).empty()) il::call(label, "HideText");
}

static void forget(Soul& s) { s.poi.set(nullptr), s.poiUi.set(nullptr), s.label.set(nullptr); }

static void news(const std::string& line) {
    if (options.news && now() - inWorldSince > 8) weapons::say(line);
}

static void meet(const std::vector<Object*>& all, const Frame& f) {
    std::vector<std::string> codes;
    for (Object* p : all) codes.push_back(codeOf(p));
    for (auto it = souls.begin(); it != souls.end();) {
        if (std::find(codes.begin(), codes.end(), it->first) != codes.end()) { ++it; continue; }
        if (!it->second.me && !it->second.name.empty()) news(it->second.name + " left.");
        forget(it->second), it = souls.erase(it);
    }
    auto colours = coloursFor(codes);
    std::string host = servers::shared("owner");
    for (size_t i = 0; i < all.size(); i++) {
        if (codes[i].empty()) continue;
        auto [at, fresh] = souls.try_emplace(codes[i]);
        Soul& s = at->second;
        bool unnamed = s.name.empty();
        s.code = codes[i], s.name = il::text(il::call(all[i], "get_PlayerName")), s.colour = colours[i];
        s.me = all[i] == f.player, s.host = s.me ? f.host : codes[i] == host;
        if (unnamed && !s.name.empty() && !s.me) news(s.name + " joined.");
    }
}

static std::string placeOf(Object* player, Vec3 at) {
    static const char* const regions[] = {"Northtown", "Westville", "Downtown", "Docks", "Suburbia", "Uptown"};
    Object* home = il::call(player, "get_CurrentProperty");
    if (il::alive(home)) return il::text(il::call(home, "get_PropertyName"));
    Object* map = il::singleton(il::cls("ScheduleOne.Map", "Map"));
    int region = map ? il::value(il::call(map, "GetRegionFromPosition", {&at}), -1) : -1;
    return region >= 0 && region < 6 ? regions[region] : "";
}

static Vec3 headOf(Object* player) { return il::value(il::call(player, "get_EyePosition"), Vec3{}); }

static void writeBoard(const std::vector<Object*>& all, Vec3 eye) {
    party::View lobby = party::view();
    std::vector<Row> rows;
    for (Object* p : all) {
        auto it = souls.find(codeOf(p));
        if (it == souls.end() || it->second.name.empty()) continue;
        Soul& s = it->second;
        Vec3 at = headOf(p);
        const Status& st = s.me ? mine : s.status;
        bool known = s.me || s.told;
        Row r{s.code, s.name, "In the world", placeOf(p, at), s.colour, known ? st.health : -1, known ? st.ping : -1, known ? st.stars : 0, length(at - eye), s.me, s.host, true};
        if (known) r.doing = st.stars ? "Wanted, " + std::to_string(st.stars) + (st.stars > 1 ? " stars" : " star") : doingText(st.doing);
        rows.push_back(std::move(r));
    }
    int here = (int)rows.size();
    for (auto& other : lobby.rows) {
        std::string code = std::to_string(other.id);
        if (souls.count(code)) continue;
        Row r;
        r.code = code, r.name = other.name, r.doing = other.state;
        rows.push_back(std::move(r));
    }
    sortRows(rows);
    Object* clock = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    int day = clock ? il::value(il::call(clock, "get_ElapsedDays"), 0) + 1 : 1, time = clock ? il::value(il::call(clock, "get_CurrentTime"), 0) : 0;
    std::string title = lobby.inLobby ? servers::shared("leet.server") : "Playing alone";
    std::lock_guard g(lock);
    shared.rows = std::move(rows);
    shared.title = title.empty() ? "Players" : title;
    shared.count = lobby.inLobby ? std::to_string(here) + " of " + std::to_string(std::max(lobby.limit, here)) + " players" : "1 player";
    shared.time = "Day " + std::to_string(day) + ", " + clockText(time);
}

static bool project(Object* lens, Vec3 at, Vec3& out) {
    bool ok = false;
    out = il::value(il::call(lens, "WorldToViewportPoint", {&at}, nullptr, &ok), Vec3{});
    return ok;
}

static void writeScreen(const std::vector<Object*>& all, const Frame& f, Vec3 eye, bool look) {
    std::vector<Tag> tags;
    std::vector<Spot> spots;
    Object* lens = il::alive(f.camera) ? il::get<Object*>(f.camera, "Camera", nullptr) : nullptr;
    if (il::alive(lens) && !f.paused && !f.covered)
        for (Object* p : all) {
            auto it = std::find_if(souls.begin(), souls.end(), [&](auto& s) { return s.second.poi.object ? s.second.poi.object == il::get<Object*>(p, "PoI", nullptr) : s.first == codeOf(p); });
            if (it == souls.end()) continue;
            Soul& s = it->second;
            Vec3 seen;
            if (double age = now() - s.heard.at; options.marks && age < markTime && project(lens, s.mark + Vec3{0, 0.4f, 0}, seen))
                spots.push_back({s.me ? "Your mark" : s.name, s.colour, edgeOf(seen.x, 1 - seen.y, seen.z, 0.05f, 0.09f), length(s.mark - eye), (float)std::min(1.0, (markTime - age) / 2)});
            if (s.me || !options.tags || s.name.empty()) continue;
            Vec3 head = headOf(p);
            float away = length(head - eye);
            if (away > tagReach) continue;
            if (look) s.clear = clearTo(eye, head);
            if (!s.clear || !project(lens, head + Vec3{0, 0.42f, 0}, seen) || seen.z < 0.3f || seen.x < 0 || seen.x > 1 || seen.y < 0 || seen.y > 1) continue;
            tags.push_back({s.name, s.colour, seen.x, 1 - seen.y, away, tagStrength(away, tagReach), s.told ? s.status.health : -1, s.told && s.status.doing == Doing::Down});
        }
    std::lock_guard g(lock);
    shared.tags = std::move(tags), shared.spots = std::move(spots);
}

static void placeMark(const Frame& f, Vec3 eye) {
    if (!markAsked.exchange(false) || !options.marks || f.covered || f.paused || flag(phoneMenu(), "get_IsOpen")) return;
    if (il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), false)) return;
    Vec3 way = il::value(il::call(transformOf(f.camera), "get_forward"), Vec3{0, 0, 1});
    Hit hit{};
    if (!ray(eye, way, 300, hit)) return;
    mine.mark = {mine.mark.turn % 1000000 + 1, hit.at.x, hit.at.y, hit.at.z};
    markChanged = true;
    for (auto& [code, s] : souls)
        if (s.me) s.heard = {mine.mark.turn, now()}, s.mark = hit.at;
}

static void enter(const Frame&) {
    for (auto& [code, s] : souls) forget(s);
    souls.clear();
    mine = {}, mine.mark.turn = (int)(GetTickCount64() / 1000 % 900000) + 1;
    sent.clear(), hold = {}, sentAt = 0, inWorldSince = now(), inWorld = true, markChanged = false;
    hookPhone();
}

static void leave() {
    if (uint64_t lobby = lobbyId()) il::callStatic(matchmaking(), "SetLobbyMemberData", {&lobby, il::str(statusKey), il::str("")});
    for (auto& [code, s] : souls) forget(s);
    souls.clear(), toggle.set(nullptr);
    inWorld = false, showing = false, mayHold = false, phoneTap = false, swallowed = false, markAsked = false, hold = {};
    std::lock_guard g(lock);
    shared = {};
}

static void tick(const Frame& f) {
    static double slow, quick, listed;
    if (dirty.exchange(false)) save();
    if (!inWorld || !il::alive(f.player) || !il::alive(f.camera)) return;
    findToggle(), holdTick(f);
    auto all = players();
    Vec3 eye = il::value(il::call(transformOf(f.camera), "get_position"), Vec3{});
    if (now() - slow > 0.5) {
        slow = now();
        uint64_t lobby = lobbyId();
        meet(all, f), readMine(f), logLine(f.host);
        for (Object* p : all)
            if (auto it = souls.find(codeOf(p)); it != souls.end() && !it->second.me) hear(lobby, it->second), nameOnMap(p, it->second), ownLabel(p, it->second);
    }
    placeMark(f, eye);
    tellFriends(lobbyId());
    if (showing && now() - listed > 0.25) listed = now(), writeBoard(all, eye);
    if (!showing) listed = 0;
    bool look = now() - quick > 0.2;
    if (look) quick = now();
    writeScreen(all, f, eye, look);
}

static bool key(int vk) {
    if (!options.marks || !vk || vk != options.markKey) return false;
    markAsked = true;
    return false;
}

static void draw() {
    static float shown;
    shown += ((showing ? 1.f : 0.f) - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 18);
    if (!showing && shown < 0.02f) shown = 0;
    View v;
    {
        std::lock_guard g(lock);
        v = shared;
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    overlay(v);
    if (shown > 0 && !v.rows.empty()) board(v, shown);
}

static void settings() {
    auto state = [] {
        int bits = 0, i = 0;
        for (auto [name, value] : switches()) bits |= *value << i++;
        return std::tuple{bits, options.listKey.load(), options.markKey.load()};
    };
    auto before = state();
    optionRows();
    if (state() != before) dirty = true;
}

static void demo() {
    char text[16] = "";
    GetEnvironmentVariableA("LEET_PLAYERS", text, sizeof text);
    if (!*text || demoOn) return;
    demoOn = true;
    View v;
    v.title = "Friday night crew", v.count = "4 of 8 players", v.time = "Day 23, 9:40 pm";
    auto colours = coloursFor({"1", "2", "3", "4", "5"});
    v.rows = {{"1", "Alex", "Driving", "Docks", colours[0], 100, 0, 0, 0, true, true, true}, {"2", "Mason", "Wanted, 3 stars", "Downtown", colours[1], 45, 64, 3, 312, false, false, true},
              {"3", "Quinn with a very long name", "On foot", "Docks Warehouse", colours[2], 80, 188, 0, 24, false, false, true}, {"4", "Riley", "Down", "Westville", colours[3], 0, 420, 0, 1260, false, false, true},
              {"5", "Sam", "Loading", "", colours[4]}};
    v.tags = {{"Mason", colours[1], 0.36f, 0.42f, 9, 1, 45, false}, {"Quinn with a very long name", colours[2], 0.62f, 0.5f, 24, 1, 80, false}, {"Riley", colours[3], 0.75f, 0.63f, 48, 0.8f, 0, true}};
    v.spots = {{"Alex", colours[0], edgeOf(0.5f, 0.7f, 5, 0.05f, 0.09f), 38, 1}, {"Mason", colours[1], edgeOf(1.4f, 0.4f, 5, 0.05f, 0.09f), 210, 1}};
    if (std::string(text) == "list") v.tags.clear(), v.spots.clear(), showing = true;
    std::lock_guard g(lock);
    shared = std::move(v);
}
}

extern const Module rosterModule;
const Module rosterModule{.name = "Players", .load = roster::load, .save = roster::save, .enter = roster::enter, .tick = roster::tick, .leave = roster::leave, .draw = roster::draw, .settings = roster::settings, .key = roster::key, .demo = roster::demo};
