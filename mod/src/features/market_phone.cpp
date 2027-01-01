#include "game.hpp"
#include "il2cpp.hpp"
#include "inventory.hpp"
#include "market.hpp"
#include "models.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <utility>

namespace market {
static std::mutex guard;
static Screen now;
static std::map<void*, bool> pressedIcons;
static il::Held icon;
static void* button;
static void* homeSeen;
static bool demoOn;

Screen screen() {
    std::lock_guard g(guard);
    return now;
}
static void set(const Screen& s) {
    std::lock_guard g(guard);
    now = s;
}
void closeApp() {
    std::lock_guard g(guard);
    now.open = false;
}

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* phoneOf(const char* name) { return il::singleton(il::cls("ScheduleOne.UI.Phone", name)); }
static Object* find(Object* t, const char* path) {
    Object* found = il::alive(t) ? il::call(t, "Find", {il::str(path)}) : nullptr;
    return il::alive(found) ? found : nullptr;
}
static Object* part(Object* t, const char* space, const char* name) {
    Class* type = il::cls(space, name);
    Object* found = t && type ? il::call(t, "GetComponent", {il::typeOf(type)}, "Type") : nullptr;
    return il::alive(found) ? found : nullptr;
}

using PressFn = void (*)(Object*, Method*);
static PressFn originalPress;
static void onPress(Object* self, Method* m) {
    if (auto it = pressedIcons.find(il::nativePtr(self)); it != pressedIcons.end()) it->second = true;
    originalPress(self, m);
}

static bool hooked() {
    static bool tried, ok;
    if (tried) return ok;
    tried = true;
    ok = il::detour(il::code(il::method(il::cls("UnityEngine.UI", "Button"), "Press", 0)), (void*)onPress, (void**)&originalPress);
    logf("market: phone button hook %s", ok ? "ok" : "failed, no app on the phone");
    return ok;
}

bool iconPressed(void* which) {
    auto it = pressedIcons.find(which);
    return it != pressedIcons.end() && std::exchange(it->second, false);
}
void forgetIcon(void* which) { pressedIcons.erase(which); }

void* makeIcon(Object* home, const char* file, const char* name, il::Held& out) {
    if (!hooked()) return nullptr;
    Object *prefab = il::get<Object*>(home, "appIconPrefab", nullptr), *row = il::get<Object*>(home, "appIconContainer", nullptr);
    Object* made = il::alive(prefab) && il::alive(row) ? il::callStatic(unity("Object"), "Instantiate", {prefab, row}, "Object,Transform") : nullptr;
    if (!il::alive(made)) return nullptr;
    out.set(made);
    Object* t = il::call(made, "get_transform");
    bool off = false;
    if (Object* badge = find(t, "Notifications")) il::call(il::call(badge, "get_gameObject"), "SetActive", {&off});
    Object *picture = part(find(t, "Mask/Image"), "UnityEngine.UI", "Image"), *art = models::sprite(file);
    if (picture && art) il::call(picture, "set_sprite", {art});
    Object* label = find(t, "Label");
    Object* text = part(label, "UnityEngine.UI", "Text");
    if (!text) text = part(label, "TMPro", "TextMeshProUGUI");
    if (text) il::call(text, "set_text", {il::str(name)});
    Object* press = part(t, "UnityEngine.UI", "Button");
    void* native = il::nativePtr(press);
    if (native) pressedIcons[native] = false;
    logf("market: app icon %s, picture %d, label %d, button %d", name, picture && art, text != nullptr, press != nullptr);
    return native;
}

static Object* lens(Object* canvas, const Frame& f) {
    Object* own = il::call(canvas, "get_worldCamera");
    if (il::alive(own)) return own;
    Object* seen = il::alive(f.camera) ? il::get<Object*>(f.camera, "Camera", nullptr) : nullptr;
    return il::alive(seen) ? seen : nullptr;
}

bool measure(Object* home, const Frame& f, Screen& s) {
    Object* canvas = il::get<Object*>(home, "canvas", nullptr);
    Object* rect = il::alive(canvas) ? part(il::call(canvas, "get_transform"), "UnityEngine", "RectTransform") : nullptr;
    Object* corners = rect ? il::newArray(unity("Vector3"), 4) : nullptr;
    if (!corners) return false;
    void* pinned = il::pin(corners);
    il::call(rect, "GetWorldCorners", {corners});
    Vec3 p[4];
    memcpy(p, (char*)corners + 0x20, sizeof p);
    il::unpin(pinned);
    if (il::value(il::call(canvas, "get_renderMode"), 0) != 0) {
        Object* eye = lens(canvas, f);
        for (auto& v : p) {
            if (eye) v = il::value(il::call(eye, "WorldToScreenPoint", {&v}, "Vector3"), Vec3{});
            if (!eye || v.z <= 0) return false;
        }
    }
    auto [x0, x1] = std::minmax({p[0].x, p[1].x, p[2].x, p[3].x});
    auto [y0, y1] = std::minmax({p[0].y, p[1].y, p[2].y, p[3].y});
    s.x0 = x0, s.x1 = x1, s.y0 = y0, s.y1 = y1;
    return x1 - x0 > 150 && y1 - y0 > 250;
}

void phoneTick(const Frame& f) {
    static float wait;
    Object *home = phoneOf("HomeScreen"), *phone = phoneOf("Phone");
    if (!home || !phone || !hooked()) return;
    if ((wait += f.dt) > 1 && !il::alive(icon.object) && il::nativePtr(home) != homeSeen) wait = 0, homeSeen = il::nativePtr(home), button = makeIcon(home, "attach/market/icon.png", "Black Market", icon);
    bool up = il::value(il::call(phone, "get_IsOpen"), false);
    Screen s = screen();
    if (iconPressed(button) && up) {
        s = {true};
        s.known = measure(home, f, s);
        static bool told;
        if (!told) told = true, logf("market: app opened, phone screen %s %.0f,%.0f to %.0f,%.0f", s.known ? "at" : "not found", s.x0, s.y0, s.x1, s.y1);
        set(s);
    } else if (s.open && !up) closeApp();
    else if (s.open && measure(home, f, s)) {
        std::lock_guard g(guard);
        if (now.open) s.known = true, now = s;
    }
}

void phoneLeave() {
    closeApp();
    if (il::alive(icon.object)) il::callStatic(unity("Object"), "Destroy", {icon.object}, "Object");
    forgetIcon(button);
    icon.set(nullptr), button = nullptr, homeSeen = nullptr;
}

static constexpr unsigned back = 0x16181B, card = 0x24272B, faint = 0x9AA0A6, blue = 0x4CBFFF, green = 0x278218, greenLit = 0x3BB727;
static int page;
static std::string sure;
static double sureAt;

static std::string shortened(std::string text, float px, float room) {
    if (ui::measure(text.c_str(), px).x <= room) return text;
    while (text.size() > 3 && ui::measure((text + "...").c_str(), px).x > room) text.pop_back();
    return text + "...";
}

static void tab(const char* name, int index, ImVec2 at, float w) {
    ImGui::SetCursorScreenPos(at);
    ImGui::PushID(index);
    if (ImGui::InvisibleButton("##tab", {w, 34 * ui::G})) page = index;
    bool on = page == index;
    ImVec2 size = ui::measure(name, 14);
    ui::write({at.x + (w - size.x) / 2, at.y + 16 * ui::G}, name, 14, ui::tone(on ? 0xFFFFFF : faint));
    if (on) ImGui::GetWindowDrawList()->AddRectFilled({at.x + w * 0.2f, at.y + 31 * ui::G}, {at.x + w * 0.8f, at.y + 33 * ui::G}, ui::tone(0xFFFFFF));
    ImGui::PopID();
}

static std::string inspected;
static attach::stage::Pose pose;
static float idle;

static void turnTo(const Shown& o) {
    inspected = o.id, idle = 0;
    pose = o.kind == Kind::Car ? attach::stage::Pose{35, -14, 1} : attach::stage::Pose{20, -8, 1};
}

static void buyButton(const Shown& o, const View& v, ImVec2 at, ImVec2 size, float px, bool wide) {
    bool can = v.ready && o.left > 0 && v.balance >= o.price, asking = sure == o.id && ImGui::GetTime() - sureAt < 3;
    ImGui::SetCursorScreenPos(at);
    std::string price = ui::money(o.price), label = asking ? (wide ? "Confirm for " + price : "Confirm") : !wide ? price : o.left ? "Buy for " + price : "Sold out";
    if (!ui::gameButton(label.c_str(), size, can ? green : 0x3A3D41, can ? greenLit : 0x3A3D41, px) || !can) return;
    if (asking) order(o.id, o.price), sure.clear();
    else sure = o.id, sureAt = ImGui::GetTime();
}

static void good(const Shown& o, const View& v) {
    float g = ui::G, w = ImGui::GetContentRegionAvail().x, h = 66 * g, buy = 84 * g;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::PushID(o.id.c_str());
    if (ImGui::InvisibleButton("##card", {w - buy - 16 * g, h})) turnTo(o);
    d->AddRectFilled(p, {p.x + w, p.y + h}, ui::tone(ImGui::IsItemHovered() ? 0x2E3237 : card), 8 * g);
    ImTextureID t = inv::icons::find(o.icon);
    if (t) d->AddImageRounded(t, {p.x + 7 * g, p.y + 9 * g}, {p.x + 55 * g, p.y + 57 * g}, {0, 0}, {1, 1}, IM_COL32_WHITE, 6 * g);
    float lead = 62 * g, x = p.x + lead, room = w - lead - buy - 14 * g;
    ui::write({x, p.y + 17 * g}, shortened(o.name, 14, room).c_str(), 14, ui::tone(0xFFFFFF));
    ui::write({x, p.y + 35 * g}, shortened(o.about, 11, room).c_str(), 11, ui::tone(faint));
    ui::write({x, p.y + 52 * g}, o.left ? (std::to_string(o.left) + " left").c_str() : "Sold out", 11, ui::tone(o.left ? 0xDADDE0 : 0xFF6B6B));
    buyButton(o, v, {p.x + w - buy - 8 * g, p.y + 7 * g}, {buy, 28 * g}, 14, false);
    ImGui::SetCursorScreenPos({p.x + w - buy - 8 * g, p.y + 39 * g});
    if (ui::gameButton("Inspect", {buy, 20 * g}, 0x3A3D41, 0x4A4E53, 12)) turnTo(o);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy({w, h});
    ImGui::PopID();
}

static void pile(const Shown& o, ImVec2 a, ImVec2 b) {
    int count = std::min((int)o.details.inside.size(), 10);
    float cell = 64 * ui::G, x = (a.x + b.x) / 2 - cell * 2.5f, y = (a.y + b.y) / 2 - cell * (count > 5 ? 1.f : 0.5f);
    for (int i = 0; i < count; i++) {
        ImVec2 p{x + i % 5 * cell, y + i / 5 * cell};
        if (ImTextureID t = inv::icons::find(o.details.inside[i])) ImGui::GetWindowDrawList()->AddImage(t, {p.x + 5 * ui::G, p.y + 5 * ui::G}, {p.x + cell - 5 * ui::G, p.y + cell - 5 * ui::G});
    }
}

static void picture(const Shown& o, ImVec2 a, ImVec2 b) {
    float g = ui::G;
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(a, b, ui::tone(0x0E0F11), 10 * g);
    if (o.kind == Kind::Crate) return pile(o, a, b);
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##turn", {b.x - a.x, b.y - a.y});
    ImGuiIO& io = ImGui::GetIO();
    idle += io.DeltaTime;
    if (ImGui::IsItemActive()) pose.turn -= io.MouseDelta.x / g * 0.6f, pose.tilt = std::clamp(pose.tilt - io.MouseDelta.y / g * 0.4f, -60.f, 60.f), idle = 0;
    if (ImGui::IsItemHovered() && io.MouseWheel) pose.zoom = std::clamp(pose.zoom * (1 + io.MouseWheel * 0.12f), 0.7f, 3.f);
    if (idle > 1.5f) pose.turn += io.DeltaTime * 18;
    float middle = (a.x + b.x) / 2, size = (b.y - a.y) * 0.8f;
    if (ImTextureID t = attach::stage::picture()) d->AddImageRounded(t, a, b, {0, 1}, {1, 0}, IM_COL32_WHITE, 10 * g);
    else if (ImTextureID still = inv::icons::find(o.icon)) d->AddImage(still, {middle - size / 2, a.y + (b.y - a.y) * 0.1f}, {middle + size / 2, a.y + (b.y - a.y) * 0.9f});
    ui::write({a.x + 10 * g, b.y - 13 * g}, "Drag to turn, scroll to zoom", 11, ui::tone(faint));
}

static void inspectPage(const Shown& o, const View& v, ImVec2 a, ImVec2 b) {
    float g = ui::G, w = b.x - a.x, left = a.x + 16 * g, right = b.x - 16 * g, tall = (w - 24 * g) * attach::stage::high / attach::stage::wide;
    picture(o, {a.x + 12 * g, a.y + 58 * g}, {b.x - 12 * g, a.y + 58 * g + tall});
    float y = a.y + 58 * g + tall + 22 * g;
    std::string stock = o.left ? std::to_string(o.left) + " left" : "Sold out";
    ui::write({left, y}, shortened(o.name, 18, w - 110 * g).c_str(), 18, ui::tone(0xFFFFFF));
    ui::write({right - ui::measure(stock.c_str(), 13).x, y}, stock.c_str(), 13, ui::tone(o.left ? 0xDADDE0 : 0xFF6B6B));
    const std::string& more = o.details.more.empty() ? o.about : o.details.more;
    float under = b.y - 104 * g;
    ImGui::SetCursorScreenPos({a.x + 12 * g, y + 16 * g});
    ImGui::BeginChild("details", {w - 24 * g, under - y - 24 * g}, 0, ImGuiWindowFlags_NoBackground);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddText(ui::semi, ui::em(13), {std::floor(p.x + 4 * g), std::floor(p.y)}, ui::tone(0xC4C9CE), more.c_str(), nullptr, w - 36 * g);
    float down = p.y + ui::semi->CalcTextSizeA(ui::em(13), FLT_MAX, w - 36 * g, more.c_str()).y + 18 * g;
    int line = 0;
    for (auto& f : o.details.facts) {
        if (line++ % 2 == 0) ImGui::GetWindowDrawList()->AddRectFilled({p.x, down - 12 * g}, {p.x + w - 24 * g, down + 12 * g}, ui::tone(card), 5 * g);
        ui::write({p.x + 8 * g, down}, f.name.c_str(), 13, ui::tone(faint));
        ui::write({p.x + w - 32 * g - ui::measure(f.value.c_str(), 13).x, down}, f.value.c_str(), 13, ui::tone(0xFFFFFF));
        down += 24 * g;
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy({1, down - p.y});
    ImGui::EndChild();
    buyButton(o, v, {a.x + 16 * g, under}, {w - 32 * g, 34 * g}, 16, true);
}

static const Shown* inspecting(const View& v) {
    auto it = std::find_if(v.stock.begin(), v.stock.end(), [](auto& o) { return o.id == inspected; });
    if (it == v.stock.end()) return inspected.clear(), nullptr;
    return &*it;
}

static void parcel(const Parcel& o) {
    float g = ui::G, w = ImGui::GetContentRegionAvail().x, h = 54 * g;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + h}, ui::tone(card), 8 * g);
    ui::write({p.x + 12 * g, p.y + 18 * g}, shortened(o.name, 14, w - 24 * g).c_str(), 14, ui::tone(0xFFFFFF));
    ui::write({p.x + 12 * g, p.y + 37 * g}, shortened(o.status, 12, w - 24 * g).c_str(), 12, ui::tone(o.done ? 0x7BD66B : faint));
    ImGui::Dummy({w, h});
}

static void rows(const View& v) {
    if (page == 0)
        for (auto& o : v.stock) good(o, v);
    else
        for (auto& o : v.parcels) parcel(o);
    const char* none = page ? (v.parcels.empty() ? "Nothing ordered" : nullptr) : v.stock.empty() ? "Nothing here today" : nullptr;
    if (none) ui::write({ImGui::GetCursorScreenPos().x + 6 * ui::G, ImGui::GetCursorScreenPos().y + 16 * ui::G}, none, 13, ui::tone(faint));
}

static void app(const Screen& s, const View& v) {
    ImGuiIO& io = ImGui::GetIO();
    ui::G = servers::uiScale(io.DisplaySize.y);
    ImVec2 a{(io.DisplaySize.x - 390 * ui::G) / 2, (io.DisplaySize.y - 760 * ui::G) / 2}, b{a.x + 390 * ui::G, a.y + 760 * ui::G};
    if (s.known) a = {s.x0, io.DisplaySize.y - s.y1}, b = {s.x1, io.DisplaySize.y - s.y0}, ui::G = (b.x - a.x) / 390;
    float g = ui::G, w = b.x - a.x, h = b.y - a.y;
    ImGui::SetNextWindowPos(a);
    ImGui::SetNextWindowSize({w, h});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 5 * g);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 7 * g});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6 * g);
    ImGui::Begin("##market", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    ImGui::GetWindowDrawList()->AddRectFilled(a, b, ui::tone(back), 14 * g);
    ui::write({a.x + 16 * g, a.y + 34 * g}, "Black Market", 20, ui::tone(0xFFFFFF));
    std::string money = ui::money(v.balance);
    ui::write({b.x - 16 * g - ui::measure(money.c_str(), 15).x, a.y + 34 * g}, money.c_str(), 15, ui::tone(blue));
    const Shown* chosen = inspecting(v);
    inspect(chosen ? chosen->id : "", pose);
    if (chosen) inspectPage(*chosen, v, a, b);
    else {
        tab("Stock", 0, {a.x + 14 * g, a.y + 56 * g}, (w - 28 * g) / 2);
        tab("Orders", 1, {a.x + w / 2, a.y + 56 * g}, (w - 28 * g) / 2);
        ImGui::SetCursorScreenPos({a.x + 12 * g, a.y + 100 * g});
        ImGui::BeginChild("rows", {w - 24 * g, h - 172 * g}, 0, ImGuiWindowFlags_NoBackground);
        rows(v);
        ImGui::EndChild();
    }
    std::string line = !v.ready ? "Closed right now" : v.note.empty() ? "New stock in " + std::to_string(v.days) + (v.days == 1 ? " day" : " days") : v.note;
    ui::write({a.x + 16 * g, b.y - 54 * g}, shortened(line, 12, w - 32 * g).c_str(), 12, ui::tone(v.good || v.note.empty() ? faint : 0xFF6B6B));
    ImGui::SetCursorScreenPos({a.x + w / 2 - 50 * g, b.y - 38 * g});
    if (ui::gameButton("Back", {100 * g, 26 * g}, 0x3A3D41, 0x4A4E53, 13)) chosen ? inspected.clear() : closeApp();
    ImGui::End();
    ImGui::PopStyleVar(5);
}

static View example() {
    View v;
    v.ready = true, v.balance = 4200, v.days = 2;
    Board b;
    b.seed = 11;
    roll(b, 4);
    for (auto& o : offers(b)) {
        const char* icon = o.good->kind == Kind::Ammo ? "battery" : o.good->kind == Kind::Part ? "flashlight" : o.good->kind == Kind::Gun ? "m1911mag" : "metalsign";
        Details d{o.good->kind == Kind::Part ? "People only hear the shot when they are close. Bullets hit a little softer and do not reach as far. Fits M1911, Revolver, Tactical Carbine, Bullpup SMG." : "", {{"Recoil", "-3%"}, {"Damage", "-8%"}, {"Range", "-10%"}, {"Noise", "-70%"}}, {}};
        if (o.good->kind == Kind::Crate) d = {"Three things from this pile, picked at random. You see what you got when you open it.", {}, {"battery", "flashlight", "m1911mag", "cap", "soil", "banana", "gasoline", "motoroil", "metalsign", "energydrink"}};
        v.stock.push_back({o.good->id, o.good->name, o.good->about, icon, o.good->kind, o.left, o.price, d});
    }
    v.parcels = {{"Suppressor", "Arrives in about 5 hours", false}, {"Mixed Crate", "Pick up at Behind the laundromat", true}};
    return v;
}

void draw() {
    static bool asked;
    if (!asked) {
        asked = true;
        char text[8] = "";
        GetEnvironmentVariableA("LEET_MARKET", text, sizeof text);
        if (*text) demoOn = true, set({true});
    }
    Screen s = screen();
    if (!s.open) return inspected.clear();
    if (demoOn) inv::demoIcons();
    static const View sample = example();
    app(s, demoOn ? sample : *view());
}
}
