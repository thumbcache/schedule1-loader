#include "cars.hpp"
#include "garage.hpp"
#include "module.hpp"
#include "style.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace cars {
namespace fs = std::filesystem;
static constexpr const char* lobbyKey = "leet.cars";
static constexpr size_t lobbyRoom = 7600, fileRoom = 2000;

static std::atomic<bool> enabled{true};
static std::atomic<bool> dirty{false};

static fs::path optionFile() { return fs::path(gameDir()) / L"leet-cars.ini"; }

static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        float v = (float)std::atof(line.c_str() + eq + 1);
        if (key == "enabled") enabled = v > 0.5f;
        if (key == "height") trim = std::clamp(v, -4.f, 4.f);
    }
}

static void save() {
    std::ofstream f(optionFile());
    f << "enabled=" << enabled << '\n';
    f << "height=" << trim.load() << '\n';
}

struct Fresh { il::Held vehicle; const Design* design; DWORD since; };

static std::map<std::string, char> owned;
static std::map<int, char> shared;
static std::map<Object*, std::shared_ptr<Skin>> worn;
static std::vector<Fresh> fresh;
static fs::path worldFile;
static std::string published;
static bool hooked, hosting;

std::string styleOf(Object* vehicle) {
    auto it = worn.find(vehicle);
    return it != worn.end() && it->second && designOf(*it->second) ? designOf(*it->second)->id : "";
}

const Skin* skinOf(Object* vehicle) {
    auto it = worn.find(vehicle);
    return it != worn.end() ? it->second.get() : nullptr;
}

bool offered(bool host) { return enabled && (host ? hooked : published.rfind("1;", 0) == 0); }

std::vector<Surface> surfacesOf(Object* vehicle) {
    auto it = worn.find(vehicle);
    return surfaces(vehicle, it == worn.end() ? nullptr : it->second.get());
}

static Class* cManager() { return il::cls("ScheduleOne.Vehicles", "VehicleManager"); }

static std::string guidOf(Object* vehicle) {
    int off = il::offset(il::classOf(vehicle), "<GUID>k__BackingField");
    if (off <= 0) return {};
    const uint8_t* raw = (const uint8_t*)vehicle + off;
    char text[33] = {};
    bool any = false;
    for (int i = 0; i < 16; i++) snprintf(text + i * 2, 3, "%02x", raw[i]), any |= raw[i] != 0;
    return any ? text : "";
}

static std::string safeName(const std::string& path) {
    uint32_t hash = 2166136261u;
    for (unsigned char c : path) hash = (hash ^ c) * 16777619u;
    std::string tail;
    for (size_t i = path.find_last_of("\\/") + 1; i < path.size() && tail.size() < 40; i++)
        if (isalnum((unsigned char)path[i]) || path[i] == '_') tail += path[i];
    char out[16];
    snprintf(out, sizeof out, "-%08x", hash);
    return tail + out;
}

static bool hexOnly(const std::string& s) {
    return s.size() == 32 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return isdigit(c) || (c >= 'a' && c <= 'f'); });
}

static void readWorld() {
    Object* loader = il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager"));
    std::string folder = loader ? il::text(il::call(loader, "get_LoadedGameFolderPath")) : "";
    if (folder.empty()) return;
    std::error_code e;
    fs::create_directories(fs::path(gameDir()) / L"leet-cars", e);
    worldFile = fs::path(gameDir()) / L"leet-cars" / (safeName(folder) + ".txt");
    std::ifstream f(worldFile);
    for (std::string line; std::getline(f, line) && owned.size() < fileRoom;) {
        std::istringstream row(line);
        std::string guid, id;
        row >> guid >> id;
        if (const Design* d = find(id); d && hexOnly(guid)) owned.emplace(guid, letterOf(d));
    }
    logf("cars: %d saved cars in %s", (int)owned.size(), worldFile.filename().string().c_str());
}

static void writeWorld() {
    if (worldFile.empty()) return;
    fs::path part = worldFile;
    part += L".tmp";
    {
        std::ofstream f(part, std::ios::trunc);
        for (auto& [guid, letter] : owned)
            if (const Design* d = byLetter(letter)) f << guid << ' ' << d->id << '\n';
        if (!f.good()) {
            logf("cars: could not write the car list");
            return;
        }
    }
    if (!MoveFileExW(part.c_str(), worldFile.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) logf("cars: could not replace the car list");
}

using SpawnFn = Object* (*)(Object*, Object*, Vec3*, Quat*, bool, Method*);
static SpawnFn originalSpawn;

static Object* onSpawn(Object* self, Object* code, Vec3* at, Quat* facing, bool mine, Method* m) {
    const Design* d = find(il::text(code));
    if (!d) return originalSpawn(self, code, at, facing, mine, m);
    Object* vehicle = originalSpawn(self, il::str(d->base), at, facing, mine, m);
    logf("cars: %s spawned as %s, %s", d->id, d->base, vehicle ? "ok" : "failed");
    if (vehicle && fresh.size() < 32) {
        fresh.push_back({{}, d, GetTickCount()});
        fresh.back().vehicle.set(vehicle);
    }
    return vehicle;
}

using MarkFn = void (*)(Object*, Method*);
static MarkFn originalMark;

static bool colourKnown(int shade) {
    Object* colours = il::singleton(il::cls("ScheduleOne.Vehicles.Modification", "VehicleColors"));
    for (Object* c : il::list(colours ? il::get<Object*>(colours, "colorLibrary", nullptr) : nullptr))
        if (c && il::get<int>(c, "color", -1) == shade) return true;
    return false;
}

static void onMark(Object* self, Method* m) {
    Object* poi = il::get<Object*>(self, "POI", nullptr);
    if (!il::alive(poi)) return;
    bool mine = il::get<bool>(self, "<IsPlayerOwned>k__BackingField", false);
    if (!mine || (il::get<Object*>(self, "_localizedName", nullptr) && colourKnown(il::get<int>(self, "<OwnedColor>k__BackingField", -1)))) return originalMark(self, m);
    std::string code = il::text(il::get<Object*>(self, "vehicleCode", nullptr));
    bool on = true;
    il::call(poi, "SetMainText", {il::str("Owned Vehicle")});
    il::call(poi, "set_enabled", {&on});
    logf("cars: %s has a paint without a name, its map label is kept short", code.c_str());
}

using PaintFn = void (*)(Object*, Object*, Method*);
static PaintFn originalPaint;

static void onPaint(Object* self, Object* vehicle, Method* m) {
    if (vehicle && !colourKnown(il::get<int>(vehicle, "<OwnedColor>k__BackingField", -1))) return logf("cars: this car has no paint of the shop, the paint menu stays shut");
    originalPaint(self, vehicle, m);
}

static void hookMark() {
    static bool tried;
    if (tried) return;
    tried = true;
    Method* paint = il::method(il::cls("ScheduleOne.UI", "VehicleModMenu"), "Open", 1);
    logf("cars: paint menu hook %s", il::detour(il::code(paint), (void*)onPaint, (void**)&originalPaint) ? "ok" : "failed");
    Method* mark = il::method(il::cls("ScheduleOne.Vehicles", "LandVehicle"), "RefreshPoI", 0);
    logf("cars: map label hook %s", il::detour(il::code(mark), (void*)onMark, (void**)&originalMark) ? "ok" : "failed");
}

static void hookSpawn() {
    static bool tried;
    if (tried) return;
    tried = true;
    Method* spawn = il::method(cManager(), "SpawnAndReturnVehicle", 4);
    hooked = il::detour(il::code(spawn), (void*)onSpawn, (void**)&originalSpawn);
    logf("cars: spawn hook %s", hooked ? "ok" : "failed");
}

static void adopt() {
    bool changed = false;
    std::erase_if(fresh, [&](Fresh& f) {
        bool alive = il::alive(f.vehicle.object);
        std::string guid = alive ? guidOf(f.vehicle.object) : "";
        if (alive && guid.empty() && GetTickCount() - f.since < 10000) return false;
        if (!guid.empty()) owned[guid] = letterOf(f.design), changed = true;
        f.vehicle.set(nullptr);
        return true;
    });
    if (changed) writeWorld();
}

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static Class* cLobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }

static int networkId(Object* vehicle) { return il::value(il::call(vehicle, "get_ObjectId"), -1); }

static void publish(const std::vector<Object*>& vehicles) {
    uint64_t lobby = lobbyId();
    static uint64_t last;
    if (lobby != last) last = lobby, published.clear();
    if (!lobby) return;
    std::string text = "1;";
    for (Object* v : vehicles) {
        auto it = owned.find(guidOf(v));
        int id = it == owned.end() ? -1 : networkId(v);
        if (id < 0) continue;
        std::string one = std::to_string(id) + it->second + ";";
        if (text.size() + one.size() > lobbyRoom) break;
        text += one;
    }
    if (text == published) return;
    bool sent = il::value(il::callStatic(cLobbies(), "SetLobbyData", {&lobby, il::str(lobbyKey), il::str(text)}), false);
    if (sent) published = text;
    logf("cars: shared %d bytes with the lobby, %s", (int)text.size(), sent ? "ok" : "failed");
}

static std::map<int, char> parseShared(const std::string& text) {
    std::map<int, char> out;
    if (text.size() > lobbyRoom + 64 || text.rfind("1;", 0) != 0) return out;
    std::istringstream row(text.substr(2));
    for (std::string one; std::getline(row, one, ';') && out.size() < 1500;) {
        if (one.size() < 2 || one.size() > 8) continue;
        char letter = one.back();
        one.pop_back();
        if (!byLetter(letter) || !std::all_of(one.begin(), one.end(), [](unsigned char c) { return isdigit(c); })) continue;
        out[std::atoi(one.c_str())] = letter;
    }
    return out;
}

static void receive() {
    uint64_t lobby = lobbyId();
    std::string text = lobby ? il::text(il::callStatic(cLobbies(), "GetLobbyData", {&lobby, il::str(lobbyKey)})) : "";
    if (text == published) return;
    published = text;
    shared = parseShared(text);
    logf("cars: the host has %d of our cars", (int)shared.size());
}

static const Design* wanted(Object* vehicle, bool host) {
    char letter = 0;
    if (host) {
        auto it = owned.find(guidOf(vehicle));
        if (it != owned.end()) letter = it->second;
    } else if (!shared.empty()) {
        auto it = shared.find(networkId(vehicle));
        if (it != shared.end()) letter = it->second;
    }
    const Design* d = byLetter(letter);
    if (!d || il::text(il::get<Object*>(vehicle, "vehicleCode", nullptr)) != d->base) return nullptr;
    return d;
}

static bool trunkShut(Object* vehicle) {
    Object* trunk = il::get<Object*>(vehicle, "Trunk", nullptr);
    return !il::alive(trunk) || !il::value(il::call(trunk, "get_IsOpen"), false);
}

static bool waiting;

static void match(const std::vector<Object*>& vehicles, bool host) {
    static std::map<const Design*, int> failures;
    int budget = 1;
    waiting = false;
    std::erase_if(worn, [](auto& w) { return !il::alive(w.first); });
    for (Object* v : vehicles) {
        const Design* want = enabled ? wanted(v, host) : nullptr;
        auto it = worn.find(v);
        const Design* has = it == worn.end() ? nullptr : designOf(*it->second);
        if (want == has) {
            if (has) label(*it->second);
            continue;
        }
        if (!trunkShut(v)) continue;
        if (has) {
            garage::release(v);
            undress(*it->second);
            worn.erase(it);
        }
        if (!want || failures[want] >= 5) continue;
        if (budget <= 0 || !prepare(*want)) {
            waiting = true;
            continue;
        }
        budget--;
        garage::release(v);
        if (auto skin = wear(v, *want)) {
            worn[v] = skin;
            logf("cars: %s on %s", want->id, want->base);
        } else if (++failures[want] == 5) {
            logf("cars: %s could not be built, the normal car stays", want->id);
        }
    }
}

static void menu() {
    hookMark();
    hookSpawn();
}

static void enter(const Frame& f) {
    menu();
    hosting = f.host;
    shared.clear();
    published.clear();
    owned.clear();
    worldFile.clear();
    if (hosting) readWorld();
}

static void leave() {
    for (auto& f : fresh) f.vehicle.set(nullptr);
    fresh.clear();
    worn.clear();
    owned.clear();
    shared.clear();
    published.clear();
    worldFile.clear();
}

static void tick(const Frame& f) {
    static DWORD scanned;
    if (dirty.exchange(false)) save();
    if (f.host != hosting) enter(f);
    if (f.host && worldFile.empty()) {
        static DWORD tried;
        if (GetTickCount() - tried > 3000) tried = GetTickCount(), readWorld();
    }
    if (!fresh.empty()) adopt();
    if (GetTickCount() - scanned > (waiting ? 15u : 700u)) {
        scanned = GetTickCount();
        Object* manager = il::singleton(cManager());
        std::vector<Object*> vehicles;
        for (Object* v : il::list(manager ? il::get<Object*>(manager, "AllVehicles", nullptr) : nullptr))
            if (il::alive(v)) vehicles.push_back(v);
        if (!f.host) receive();
        match(vehicles, f.host);
        if (f.host) publish(vehicles);
    }
    for (auto& [vehicle, skin] : worn) follow(*skin);
}

static void settings() {
    bool on = enabled;
    if (ui::gameTick("Custom cars", on)) enabled = on, dirty = true;
    ui::hintText("Off shows the normal game car underneath. Your cars are kept.");
    static bool moved;
    moved |= ui::gameSlider("Car height", trim, -4, 4, "%+.0f cm");
    if (moved && !ImGui::IsMouseDown(0)) dirty = true, moved = false;
}
}

extern const Module carsModule = {.name = "cars", .load = cars::load, .menu = cars::menu, .enter = cars::enter, .tick = cars::tick, .leave = cars::leave, .settings = cars::settings};
