#include "game.hpp"
#include "cars.hpp"
#include "frame.hpp"
#include "glass.hpp"
#include "quality.hpp"
#include "servers.hpp"
#include "ui.hpp"
#include "style.hpp"
#include "hud_line.hpp"
#include "hook.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "weapons.hpp"
#include "drinks.hpp"
#include "attach_core.hpp"
#include "attach_ammo.hpp"
#include "goods.hpp"
#include <ctime>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

Settings cfg;

namespace game {
bool focusing(Object* camera) { return il::get<float>(camera, "focusMouseX", 0) != 0 || il::get<float>(camera, "focusMouseY", 0) != 0; }

static std::mutex lock;
static Status current;
static std::atomic<bool> video{false}, allowed{false};
static bool ready;
static DWORD lastFrame;

static std::atomic<bool> paused{false};
static Class* cMoney() { return il::cls("ScheduleOne.Money", "MoneyManager"); }
static Class* cPlayer() { return il::cls("ScheduleOne.PlayerScripts", "Player"); }
static Class* cMove() { return il::cls("ScheduleOne.PlayerScripts", "PlayerMovement"); }
static Class* cCamera() { return il::cls("ScheduleOne.PlayerScripts", "PlayerCamera"); }
static Class* cInventory() { return il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"); }
static Class* cInput() { return il::cls("ScheduleOne", "GameInput"); }
static Class* cGun() { return il::cls("ScheduleOne.Equipping", "Equippable_RangedWeapon"); }

static Object* localPlayer() {
    Object* p = nullptr;
    il::getStatic(cPlayer(), "Local", &p);
    return il::alive(p) ? p : nullptr;
}
static Object* transformOf(Object* component) {
    Object* t = il::alive(component) ? il::call(component, "get_transform") : nullptr;
    return il::alive(t) ? t : nullptr;
}
static Vec3 vec(Object* t, const char* getter) { return t ? il::value(il::call(t, getter), Vec3{}) : Vec3{}; }
static Vec3 positionOf(Object* t) { return vec(t, "get_position"); }

bool steer(Vec3*, size_t) { return false; }

static bool canvasHidden;
static bool pauseMenu() {
    Object* pause = il::singleton(il::cls("ScheduleOne.UI", "PauseMenu"));
    bool now = pause && il::value(il::call(pause, "get_IsPaused"), false);
    if (paused && !now) quality::reapply();
    if (!now) video = false;
    bool hide = video;
    if (pause && hide != canvasHidden) {
        bool show = now && !hide;
        il::call(il::get<Object*>(pause, "Canvas", nullptr), "set_enabled", {&show});
        canvasHidden = hide;
    }
    return now;
}

static void menuInput(Object* cameraObject, Object* move) {
    static bool applied;
    if (modules::covers()) {
        bool no = false, yes = true;
        if (!applied) il::call(cameraObject, "AddActiveUIElement", {il::str("LeetMenu")});
        if (!applied || il::value(il::call(cameraObject, "get_CanLook"), false)) {
            il::call(cameraObject, "SetCanLook", {&no});
            il::call(cameraObject, "FreeMouse", {&yes});
        }
        il::call(move, "set_CanMove", {&no});
        il::callStatic(cInput(), "set_IsTyping", {&yes});
        applied = true;
    } else if (applied) {
        bool no = false, yes = true;
        il::call(cameraObject, "RemoveActiveUIElement", {il::str("LeetMenu")});
        il::callStatic(cInput(), "set_IsTyping", {&no});
        if (il::value(il::call(cameraObject, "get_ActiveUIElementCount"), 0) == 0) {
            il::call(cameraObject, "SetCanLook", {&yes});
            il::call(cameraObject, "LockMouse", {&yes});
            il::call(move, "set_CanMove", {&yes});
        }
        applied = false;
    }
}

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}

static void worldSpeed() {
    static float applied = 1;
    float speed = allowed ? servers::timeSpeed() : 1.f;
    if (speed == applied) return;
    if (Object* tm = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"))) {
        il::call(tm, "SetTimeSpeedMultiplier", {&speed});
        applied = speed;
    }
}

static void readStatus(Object* player) {
    Status s;
    s.inWorld = true;
    s.paused = paused;
    s.host = allowed;
    s.lobby = lobbyId() != 0;
    s.position = positionOf(transformOf(player));
    s.health = il::value(il::call(il::get<Object*>(player, "Health", nullptr), "get_CurrentHealth"), 0.f);
    s.wanted = il::value(il::call(il::get<Object*>(player, "CrimeData", nullptr), "get_CurrentPursuitLevel"), 0);
    if (Object* m = il::singleton(cMoney())) {
        s.cash = il::value(il::call(m, "get_cashBalance"), 0.f);
        s.bank = il::value(il::call(m, "get_onlineBalance"), 0.f);
    }
    if (Object* t = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"))) s.time = il::value(il::call(t, "get_CurrentTime"), 0);
    if (Object* l = il::singleton(il::cls("ScheduleOne.Levelling", "LevelManager"))) s.xp = il::value(il::call(l, "get_TotalXP"), 0);
    std::lock_guard g(lock);
    s.verticalFov = current.verticalFov;
    current = s;
}

static void lookAtHud(float seconds) {
    static float next;
    if (seconds < next) return;
    next = seconds + 0.25f;
    auto yes = [](Object* o, const char* name) { return il::alive(o) && il::value(il::call(o, name), false); };
    auto part = [](Object* o, const char* field) { return il::alive(o) ? il::get<Object*>(o, field, nullptr) : nullptr; };
    auto shown = [&](Object* o, const char* field) { return yes(part(o, field), "get_activeInHierarchy"); };
    auto clear = [&](Object* o, const char* field) {
        Object* group = part(o, field);
        return il::alive(group) && il::value(il::call(group, "get_alpha"), 1.f) < 0.02f;
    };
    Object* hud = il::singleton(il::cls("ScheduleOne.UI", "HUD"));
    if (!hud) return ui::gameHud(layout::Unknown);
    Object* compass = il::singleton(il::cls("ScheduleOne.UI.Compass", "CompassManager"));
    Object* crime = part(hud, "CrimeStatusUI");
    unsigned bits = 0;
    bool lines = shown(compass, "_sleepHint") || shown(compass, "_curfewSoonWarning") || shown(compass, "_curfewActiveWarning");
    if (yes(hud, "get_IsTopScreenTextActive") || hudline::any() || (lines && !clear(compass, "_messagesCanvasGroup"))) bits |= layout::Alerts;
    bool wanted = shown(crime, "BodysearchLabel");
    for (auto name : {"InvestigatingMask", "UnderArrestMask", "WantedMask", "WantedDeadMask"}) {
        Object* mask = part(crime, name);
        wanted = wanted || (il::alive(mask) && yes(il::call(mask, "get_gameObject"), "get_activeInHierarchy"));
    }
    if (wanted && !clear(crime, "CrimeStatusGroup")) bits |= layout::Wanted;
    if (shown(crime, "ArrestProgressContainer")) bits |= layout::Cuffing;
    for (auto name : {"DealCompletionPopup", "NewCustomerPopup"})
        if (yes(il::singleton(il::cls("ScheduleOne.UI", name)), "get_IsPlaying")) bits |= layout::Popup;
    if (yes(il::singleton(il::cls("ScheduleOne.UI", "DialogueCanvas")), "get_IsOpen")) bits |= layout::Talking;
    ui::gameHud(bits);
}

static void step() {
    static LARGE_INTEGER frequency, last;
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float dt = std::clamp(float(now.QuadPart - last.QuadPart) / frequency.QuadPart, 0.f, 0.1f);
    float seconds = float(double(now.QuadPart) / frequency.QuadPart);
    last = now;
    lastFrame = GetTickCount();

    static bool wasInWorld;
    Object* player = localPlayer();
    Object* cameraObject = player ? il::singleton(cCamera()) : nullptr;
    Object* move = player ? il::singleton(cMove()) : nullptr;
    quality::tick(cameraObject && move);
    if (!cameraObject || !move) {
        servers::menuTick();
        if (wasInWorld)
            for (auto* m : modules::all())
                if (m->leave) m->leave();
        for (auto* m : modules::all())
            if (m->menu) m->menu();
        allowed = false;
        paused = video = canvasHidden = false;
        std::lock_guard g(lock);
        current = {};
        wasInWorld = false;
        return;
    }
    allowed = il::value(il::callStatic(il::cls("FishNet", "InstanceFinder"), "get_IsServer"), false);
    bool fresh = !wasInWorld;
    if (fresh) {
        wasInWorld = true;
        logf("in world, host: %d", (int)allowed);
    }
    servers::worldTick(player, allowed);
    Object* inventory = il::singleton(cInventory());
    Object* gun = inventory ? il::call(inventory, "get_Equippable") : nullptr;
    if (!il::alive(gun) || !il::isA(gun, cGun())) gun = nullptr;
    Frame frame{player, cameraObject, move, inventory, gun, dt, seconds, allowed, hook::focused(), video || modules::covers(), paused};
    lookAtHud(seconds);
    hudline::tick();
    for (auto* m : modules::all()) {
        if (fresh && m->enter) m->enter(frame);
        if (m->tick) m->tick(frame);
    }
    menuInput(cameraObject, move);
    paused = pauseMenu();
    static DWORD slow;
    if (GetTickCount() - slow > 150) {
        slow = GetTickCount();
        worldSpeed();
        readStatus(player);
    }
}

using UpdateFn = void (*)(Object*, Method*);
static UpdateFn originalLateUpdate;
static void onLateUpdate(Object* self, Method* m) {
    originalLateUpdate(self, m);
    step();
}

void tick() {
    static bool tried;
    if (!tried) {
        tried = true;
        ready = il::init();
        logf("il2cpp: %s", ready ? "ok" : "unavailable");
        if (ready) {
            il::attach();
            frame::install();
        }
    }
    if (!ready) return;
    if (!originalLateUpdate && localPlayer()) {
        static bool attempted;
        if (!attempted) {
            attempted = true;
            originalLateUpdate = (UpdateFn)il::swapMethod(il::method(cCamera(), "LateUpdate", 0), (void*)onLateUpdate);
            logf("frame hook: %s", originalLateUpdate ? "ok" : "failed");
        }
    }
    if (GetTickCount() - lastFrame > 100 || !originalLateUpdate) step();
}

void load() {
    servers::load();
    for (auto* m : modules::all())
        if (m->load) m->load();
    cfg.load();
}

void setVideoOpen(bool open) { video = open; }
bool videoOpen() { return video; }
bool plain() { return true; }

Status status() { std::lock_guard g(lock); return current; }

void addCash(float amount) {
    bool yes = true;
    il::call(il::singleton(cMoney()), "ChangeCashBalance", {&amount, &yes, &yes});
}

void addXp(int amount) { il::call(il::singleton(il::cls("ScheduleOne.Levelling", "LevelManager")), "AddXP", {&amount}); }

void teleport(Vec3 position) {
    bool feet = true;
    il::call(il::singleton(cMove()), "Teleport", {&position, &feet});
}

}

Settings::Settings() {
    static const char* ids[ToggleCount] = {
        "bloom", "sharpen", "grade", "vignette", "high_detail",
        "occlusion", "light_shafts", "reflections", "soft_shadows", "haze", "bounce", "far_blur",
        "contact", "lamp_glow", "auto_exposure", "time_grade", "grain", "aberration", "smooth_edges"};
    for (int i = 0; i < ToggleCount; i++) t[i].id = ids[i];
}

static std::filesystem::path configPath() { return gameDir() + L"leet-menu.ini"; }

void Settings::load() {
    std::ifstream f(configPath());
    std::string line;
    std::map<std::string, std::string> kv;
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        kv[k] = v;
    }
    auto num = [&](const std::string& k, auto& out) {
        auto it = kv.find(k);
        if (it != kv.end()) out = (std::decay_t<decltype(out.load())>)std::atof(it->second.c_str());
    };
    for (int i = Bloom; i <= SmoothEdges; i++) num(std::string("on.") + t[i].id, t[i].on);
    num("bloom", bloom), num("sharpen", sharpen), num("contrast", contrast), num("saturation", saturation), num("warmth", warmth);
    num("exposure", exposure), num("vignette", vignette);
    num("occlusion", occlusion), num("shafts", shafts), num("night", night), num("filmic", filmic), num("haze", haze), num("bounce", bounce), num("far_blur", farBlur), num("pack", pack);
    quality::load(kv);
}

void Settings::save() {
    static std::mutex writing;
    std::lock_guard only(writing);
    std::ofstream f(configPath());
    for (int i = Bloom; i <= SmoothEdges; i++) f << "on." << t[i].id << '=' << t[i].on << '\n';
    f << "bloom=" << bloom << "\nsharpen=" << sharpen << "\ncontrast=" << contrast << "\nsaturation=" << saturation << "\nwarmth=" << warmth
      << "\nexposure=" << exposure << "\nvignette=" << vignette
      << "\nocclusion=" << occlusion << "\nshafts=" << shafts << "\nnight=" << night << "\nfilmic=" << filmic << "\nhaze=" << haze << "\nbounce=" << bounce << "\nfar_blur=" << farBlur << "\npack=" << pack << '\n';
    quality::save(f);
}
