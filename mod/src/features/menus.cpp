#include "menus.hpp"
#include "game.hpp"
#include "hook.hpp"
#include "il2cpp.hpp"
#include "imgui_internal.h"
#include "module.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <set>

namespace menus {
enum Page { None, Video, Mods, Players };
struct Row { uint64_t id = 0; std::string name, state; bool kick = false; };
struct View {
    int page = None, limit = 0;
    float x = 0, top = 0, width = 0, height = 0, scale = 1, alpha = 1;
    std::vector<Row> rows;
    std::string note;
};
static constexpr float contentWidth = 660, contentHeight = 300;
static const char* const tabNames[] = {"Video", "Mods"};

static std::mutex lock;
static View view;
static std::atomic<bool> placed{false}, drawn{false}, listOpen{false};
static std::atomic<int> zone[4];
static std::atomic<int> fake{-1};

bool ready() { return placed; }
bool showing() { return drawn; }
bool popup() { return listOpen; }
bool over(int x, int y) { return drawn && (listOpen || (x >= zone[0] && y >= zone[1] && x < zone[2] && y < zone[3])); }

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Object* objectOf(Object* o) { return il::alive(o) ? il::call(o, "get_gameObject") : nullptr; }
static bool yes(Object* o, const char* getter) { return il::alive(o) && il::value(il::call(o, getter), false); }
static void activate(Object* object, bool on) {
    if (il::alive(object) && yes(object, "get_activeSelf") != on) il::call(object, "SetActive", {&on});
}

static Object* part(Object* o, Class* type) {
    bool hidden = true;
    Object* found = il::alive(o) && type ? il::call(o, "GetComponentInChildren", {il::typeOf(type), &hidden}, "Type") : nullptr;
    return il::alive(found) ? found : nullptr;
}

static void rename(Object* object, const char* text) {
    Object* label = part(object, il::cls("TMPro", "TextMeshProUGUI"));
    if (label && il::text(il::call(label, "get_text")) != text) il::call(label, "set_text", {il::str(text)});
}

static Object* copyOf(Object* source, Object* parent, const char* name) {
    Object* copy = il::callStatic(unity("Object"), "Instantiate", {source, parent}, "Object,Transform");
    if (!il::alive(copy)) return nullptr;
    bool no = false;
    if (Object* localized = part(copy, il::cls("UnityEngine.Localization.Components", "LocalizeStringEvent"))) il::call(localized, "set_enabled", {&no});
    il::call(copy, "set_name", {il::str(name)});
    rename(copy, name);
    return copy;
}

static void destroy(Object* object) {
    if (il::alive(object)) il::callStatic(unity("Object"), "Destroy", {object}, "Object");
}

struct Tabs {
    il::Held screen, content, known, category[2], button[2], panel[2];
    void clear() {
        for (il::Held* h : {&screen, &content, &known, &category[0], &category[1], &button[0], &button[1], &panel[0], &panel[1]}) h->set(nullptr);
    }
};
static Tabs tabs;
static il::Held refused;

static Object* emptyPanel(Object* parent, const char* name) {
    Object* object = il::create(unity("GameObject"));
    if (object) il::call(object, ".ctor", {il::str(name)}, "String");
    if (!il::alive(object)) return nullptr;
    bool keep = false;
    il::call(transformOf(object), "SetParent", {parent, &keep});
    activate(object, false);
    return object;
}

static bool buildTab(int i, Object* source, Object* parent, Object* content, Object* strip) {
    Object* copy = copyOf(source, parent, tabNames[i]);
    tabs.button[i].set(copy);
    Object* toggle = part(copy, il::cls("UnityEngine.UI", "Toggle"));
    Object* selectable = part(copy, il::cls("ScheduleOne", "UISelectable"));
    tabs.panel[i].set(emptyPanel(content, tabNames[i]));
    Class* type = il::nested(il::cls("ScheduleOne.UI.MainMenu", "SettingsScreen"), "SettingsCategory");
    if (!toggle || !tabs.panel[i].object || !type) return false;
    il::write(toggle, "m_IsOn", false);
    tabs.category[i].set(il::create(type));
    if (!il::setRef(tabs.category[i].object, "Toggle", toggle) || !il::setRef(tabs.category[i].object, "Panel", tabs.panel[i].object)) return false;
    if (selectable && il::alive(strip)) {
        il::call(strip, "AddSelectable", {selectable});
        il::write(selectable, "_ignoreWhenNevigating", true);
    }
    return true;
}

static bool buildTabs(Object* screen) {
    Object* known = il::get<Object*>(screen, "Categories", nullptr);
    auto categories = il::array(known);
    if (categories.empty() || categories.size() > 12) return false;
    Object* last = il::get<Object*>(categories.back(), "Toggle", nullptr);
    Object* parent = transformOf(last) ? il::call(transformOf(last), "get_parent") : nullptr;
    Object* first = transformOf(il::get<Object*>(categories[0], "Panel", nullptr));
    Object* content = first ? il::call(first, "get_parent") : nullptr;
    if (!il::alive(parent) || !il::alive(content)) return false;
    Object* strip = il::get<Object*>(screen, "Tab", nullptr);
    for (int i = 0; i < 2; i++)
        if (!buildTab(i, objectOf(last), parent, content, strip)) return false;
    il::Held grown;
    grown.set(il::newArray(il::classOf(categories[0]), categories.size() + 2));
    if (!grown.object) return false;
    Object** slot = (Object**)((char*)grown.object + 0x20);
    for (Object* c : categories) *slot++ = c;
    for (auto& c : tabs.category) *slot++ = c.object;
    tabs.known.set(known);
    tabs.content.set(content);
    bool ok = il::write(screen, "_initialized", false) && il::setRef(screen, "Categories", grown.object);
    grown.set(nullptr);
    return ok;
}

static bool attach(Object* screen) {
    if (il::alive(tabs.screen.object) && tabs.screen.object == screen) return true;
    if (!il::alive(screen) || refused.object == screen || yes(screen, "get_IsOpen")) return false;
    tabs.clear();
    if (!buildTabs(screen)) {
        for (int i = 0; i < 2; i++) destroy(tabs.button[i].object), destroy(tabs.panel[i].object);
        tabs.clear();
        refused.set(screen);
        logf("menus: settings tabs failed, using the corner button");
        return false;
    }
    tabs.screen.set(screen);
    logf("menus: settings tabs added");
    return true;
}

static void fitTabs() {
    static DWORD last;
    if (GetTickCount() - last < 250) return;
    last = GetTickCount();
    for (int i = 0; i < 2; i++) rename(tabs.button[i].object, tabNames[i]);
    std::vector<std::pair<Object*, float>> all;
    float words = 0;
    for (Object* c : il::array(il::get<Object*>(tabs.screen.object, "Categories", nullptr))) {
        Object* toggle = il::get<Object*>(c, "Toggle", nullptr);
        Object* object = objectOf(toggle);
        if (!object || !yes(object, "get_activeSelf")) continue;
        Object* label = part(object, il::cls("TMPro", "TextMeshProUGUI"));
        float wide = label ? il::value(il::call(label, "get_preferredWidth"), 0.f) : 0;
        if (wide < 5 || wide > 400) wide = 60;
        all.push_back({transformOf(toggle), wide});
        words += wide;
    }
    if (all.empty()) return;
    float room = contentWidth - 5 * (all.size() - 1.f), shrink = std::min(1.f, (room - 6 * all.size()) / words);
    float extra = std::min(38.f, (room - words * shrink) / all.size());
    bool changed = false;
    for (auto& [rect, wide] : all) {
        Vec2 size = il::value(il::call(rect, "get_sizeDelta"), Vec2{});
        float next = std::floor(wide * shrink + extra);
        if (std::fabs(size.x - next) < 1) continue;
        size.x = next;
        il::call(rect, "set_sizeDelta", {&size});
        changed = true;
    }
    if (changed) il::callStatic(il::cls("UnityEngine.UI", "LayoutRebuilder"), "MarkLayoutForRebuild", {il::call(all[0].first, "get_parent")});
}

static bool measure(Object* rect, View& out) {
    static il::Held corners;
    if (!corners.object) corners.set(il::newArray(unity("Vector3"), 4));
    bool ok = false;
    if (corners.object) il::call(rect, "GetWorldCorners", {corners.object}, nullptr, &ok);
    if (!ok) return false;
    Vec3* p = (Vec3*)((char*)corners.object + 0x20);
    out.x = p[1].x, out.top = p[1].y, out.width = p[2].x - p[0].x, out.height = p[1].y - p[0].y;
    out.scale = out.width / contentWidth;
    return out.width > 100 && out.height > 50;
}

static void saveAll() {
    cfg.save();
    for (auto* m : modules::all())
        if (m->save) m->save();
}

static void settingsPage(View& next) {
    static bool visited, told;
    Object* screen = tabs.screen.object;
    if (!yes(screen, "get_IsOpen")) {
        if (visited) saveAll();
        visited = false;
        return;
    }
    fitTabs();
    int page = yes(tabs.panel[0].object, "get_activeSelf") ? Video : yes(tabs.panel[1].object, "get_activeSelf") ? Mods : None;
    if (!page) return;
    visited = true;
    if (!measure(tabs.content.object, next)) {
        if (!told) logf("menus: settings area not found");
        told = true;
        return;
    }
    if (!told) logf("menus: settings area %.0f x %.0f at %.0f, %.0f", next.width, next.height, next.x, next.top);
    told = true;
    next.page = page;
    next.alpha = std::clamp(il::value(il::call(il::get<Object*>(screen, "Group", nullptr), "get_alpha"), 1.f), 0.f, 1.f);
}

static il::Held invite, inviteButton, bank;
static bool inviteRefused, inviteFull;
static std::string notice;
static DWORD noticed;

using PressFn = void (*)(Object*, Method*);
static PressFn originalPress;
static void onPress(Object* self, Method* m) {
    if (!self || self != inviteButton.object) return originalPress(self, m);
    if (inviteFull) return;
    bool overlay = il::value(il::callStatic(il::cls("Steamworks", "SteamUtils"), "IsOverlayEnabled"), true);
    logf("menus: invite pressed, steam overlay %s", overlay ? "on" : "off");
    notice = overlay ? "" : "Turn on the Steam overlay to invite friends.";
    noticed = GetTickCount();
    if (overlay) servers::invite();
}

static bool hookPress() {
    static bool tried;
    if (tried) return originalPress != nullptr;
    tried = true;
    if (!il::detour(il::code(il::method(il::cls("UnityEngine.UI", "Button"), "Press", 0)), (void*)onPress, (void**)&originalPress)) originalPress = nullptr;
    logf("menus: button hook %s", originalPress ? "ok" : "failed");
    return originalPress != nullptr;
}

static void placeInvite(Object* pause) {
    if (il::alive(invite.object) || inviteRefused || !hookPress()) return;
    invite.set(nullptr), inviteButton.set(nullptr);
    Object* panel = il::call(transformOf(pause), "Find", {il::str("Container/Menu/Bank/Panel")});
    Object* source = il::alive(panel) ? il::call(panel, "Find", {il::str("Settings")}) : nullptr;
    Object* copy = il::alive(source) ? copyOf(objectOf(source), panel, "Invite Friends") : nullptr;
    Object* control = part(copy, il::cls("UnityEngine.UI", "Button"));
    Object* clicked = control ? il::get<Object*>(control, "m_OnClick", nullptr) : nullptr;
    if (!clicked) {
        destroy(copy);
        inviteRefused = true;
        logf("menus: invite button failed");
        return;
    }
    int first = 0, off = 0, index = 1;
    il::call(clicked, "SetPersistentListenerState", {&first, &off});
    il::call(transformOf(copy), "SetSiblingIndex", {&index});
    activate(copy, false);
    invite.set(copy), inviteButton.set(control), bank.set(panel);
    logf("menus: invite button added");
}

static void showInvite(bool on) {
    if (!il::alive(invite.object) || !il::alive(bank.object)) return;
    if (on) rename(invite.object, inviteFull ? "Server Full" : "Invite Friends");
    if (yes(invite.object, "get_activeSelf") == on) return;
    Object* list = part(bank.object, il::cls("ScheduleOne", "UIPanel"));
    Object* selectable = part(invite.object, il::cls("ScheduleOne", "UISelectable"));
    activate(invite.object, on);
    bool fallback = true;
    if (list && selectable && on) il::call(list, "AddSelectable", {selectable});
    if (list && selectable && !on) il::call(list, "RemoveSelectable", {selectable, &fallback});
    Vec2 size = il::value(il::call(bank.object, "get_sizeDelta"), Vec2{}), at = il::value(il::call(bank.object, "get_anchoredPosition"), Vec2{});
    float row = on ? 40 : -40;
    size.y += row, at.y -= row / 2;
    il::call(bank.object, "set_sizeDelta", {&size});
    il::call(bank.object, "set_anchoredPosition", {&at});
}

static std::vector<Row> members(uint64_t lobby, bool host) {
    Class* matchmaking = il::cls("Steamworks", "SteamMatchmaking");
    Object* items = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &items);
    std::set<std::string> here;
    for (Object* p : il::list(items))
        if (il::alive(p)) here.insert(il::text(il::call(p, "get_PlayerCode")));
    uint64_t me = il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0));
    uint64_t owner = il::value(il::callStatic(matchmaking, "GetLobbyOwner", {&lobby}), uint64_t(0));
    int count = il::value(il::callStatic(matchmaking, "GetNumLobbyMembers", {&lobby}), 0);
    std::vector<Row> out;
    for (int i = 0; i < count && i < 64; i++) {
        uint64_t id = il::value(il::callStatic(matchmaking, "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0));
        if (!id) continue;
        bool joined = id == me || here.count(std::to_string(id));
        Row row{id, il::text(il::callStatic(il::cls("Steamworks", "SteamFriends"), "GetFriendPersonaName", {&id})), id == owner ? "Host" : id == me ? "You" : joined ? "" : "Joining", host && joined && id != me};
        out.push_back(row);
    }
    return out;
}

static void pausePage(Object* pause, View& next) {
    static DWORD last;
    static std::vector<Row> rows;
    static uint64_t lobby;
    static int limit;
    static bool host;
    Object* screen = il::get<Object*>(pause, "Screen", nullptr);
    if (GetTickCount() - last > 500) {
        last = GetTickCount();
        Object* object = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
        lobby = object && yes(object, "get_IsInLobby") ? il::value(il::call(object, "get_LobbyID"), uint64_t(0)) : 0;
        host = lobby && yes(object, "get_IsHost");
        limit = lobby ? il::value(il::callStatic(il::cls("Steamworks", "SteamMatchmaking"), "GetLobbyMemberLimit", {&lobby}), 0) : 0;
        rows = lobby ? members(lobby, host) : std::vector<Row>{};
        inviteFull = limit > 0 && (int)rows.size() >= limit;
        showInvite(host);
    }
    if (!lobby || !yes(screen, "get_IsOpen")) return;
    float scale = il::value(il::call(transformOf(pause), "get_lossyScale"), Vec3{}).x;
    if (scale < 0.2f || scale > 8) return;
    next.page = Players;
    next.scale = scale;
    next.limit = limit;
    next.rows = rows;
    next.alpha = std::clamp(il::value(il::call(il::get<Object*>(screen, "Group", nullptr), "get_alpha"), 1.f), 0.f, 1.f);
    if (GetTickCount() - noticed < 8000) next.note = notice;
}

static void publish(View& next) {
    placed = il::alive(tabs.screen.object);
    std::lock_guard g(lock);
    view = std::move(next);
}

static bool due() {
    static DWORD last;
    if (GetTickCount() - last < 1000) return false;
    last = GetTickCount();
    return true;
}

static void menu() {
    View next;
    if (!il::alive(tabs.screen.object) && due())
        if (Object* root = il::callStatic(unity("GameObject"), "Find", {il::str("MainMenu")}); il::alive(root)) attach(part(root, il::cls("ScheduleOne.UI.MainMenu", "SettingsScreen")));
    if (il::alive(tabs.screen.object)) settingsPage(next);
    publish(next);
}

static void tick(const Frame& frame) {
    View next;
    static il::Held pause;
    bool check = due();
    if (!il::alive(pause.object) && check) pause.set(il::singleton(il::cls("ScheduleOne.UI", "PauseMenu")));
    if (il::alive(pause.object)) {
        if (check) {
            attach(part(pause.object, il::cls("ScheduleOne.UI.MainMenu", "SettingsScreen")));
            placeInvite(pause.object);
        }
        if (il::alive(tabs.screen.object)) settingsPage(next);
        if (frame.paused && !next.page) pausePage(pause.object, next);
    }
    publish(next);
}

static void leave() {
    inviteRefused = false;
    for (il::Held* h : {&invite, &inviteButton, &bank}) h->set(nullptr);
}

static void setZone(ImVec2 at, ImVec2 size) {
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    RECT r{};
    GetClientRect(hook::handle(), &r);
    float kx = r.right > 0 ? r.right / screen.x : 1, ky = r.bottom > 0 ? r.bottom / screen.y : 1;
    zone[0] = int(at.x * kx), zone[1] = int(at.y * ky), zone[2] = int((at.x + size.x) * kx), zone[3] = int((at.y + size.y) * ky);
}

static void begin(const char* id, ImVec2 at, ImVec2 size, float alpha) {
    using namespace ui;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.4f * G);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 4 * G);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8 * G);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {5 * G, 5 * G});
    ImGui::PushFont(semi, em(14) / S);
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(size);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin(id, nullptr, flags);
    ImGui::BringWindowToDisplayBack(ImGui::GetCurrentWindow());
    setZone(at, size);
    if (listOpen && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::ClosePopupToLevel(0, true);
}

static void end() {
    listOpen = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar(7);
}

static void modsContent() {
    using namespace ui;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10 * G, 8 * G});
    ImGui::BeginChild("mods", {contentWidth * G, contentHeight * G}, ImGuiChildFlags_AlwaysUseWindowPadding);
    bool any = false;
    for (auto* m : modules::all()) {
        if (!m->settings) continue;
        if (any) ImGui::Dummy({1, 6 * G});
        any = true;
        std::string name = m->name;
        if (!name.empty()) name[0] = (char)std::toupper((unsigned char)name[0]);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        write({p.x + 10 * G, p.y + 13 * G}, name.c_str(), 16, tone(0xFFFFFF));
        ImGui::GetWindowDrawList()->AddRectFilled({p.x + 10 * G, p.y + 28 * G}, {p.x + w - 10 * G, p.y + 29 * G}, tone(0xFFFFFF, 0.15f));
        ImGui::Dummy({1, 30 * G});
        ImGui::PushID(m->name);
        m->settings();
        ImGui::PopID();
    }
    if (!any) hintText("None of the installed features have options.");
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

static void drawSettings(const View& v) {
    using namespace ui;
    G = v.scale;
    ImVec2 at{v.x, ImGui::GetIO().DisplaySize.y - v.top}, size{v.width, v.height};
    begin("leet-settings", at, size, v.alpha);
    ImGui::BeginChild("page", size);
    ImGui::PushID(v.page);
    if (v.page == Video) videoContent(contentWidth, contentHeight);
    else modsContent();
    ImGui::PopID();
    ImGui::EndChild();
    end();
}

static void drawPlayers(const View& v) {
    using namespace ui;
    static uint64_t asked;
    static double since;
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    G = v.scale;
    float width = 300, tallest = screen.y / G - 190, list = std::min(v.rows.size() * 32.f, std::max(64.f, tallest - 46)), foot = v.note.empty() ? 0 : 24;
    ImVec2 size{width * G, (44 + list + foot + 8) * G}, at{std::floor(screen.x - (width + 22) * G), std::floor(150 * G)};
    begin("leet-players", at, size, v.alpha);
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + size.x, at.y + size.y}, tone(0, 0.784f));
    write({at.x + 14 * G, at.y + 21 * G}, "Players", 18, tone(0xFFFFFF));
    std::string count = std::to_string(v.rows.size()) + (v.limit > 0 ? " / " + std::to_string(v.limit) : "");
    write({at.x + size.x - 14 * G - ui::measure(count.c_str(), 14).x, at.y + 21 * G}, count.c_str(), 14, tone(0xA0A0A0));
    ImGui::SetCursorScreenPos({at.x, at.y + 42 * G});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
    ImGui::BeginChild("list", {size.x, list * G});
    if (ImGui::GetTime() - since > 3) asked = 0;
    for (size_t i = 0; i < v.rows.size(); i++) {
        auto& r = v.rows[i];
        ImGui::PushID((int)i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x, right = p.x + w - 14 * G, middle = p.y + 16 * G;
        if (i % 2 == 0) ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + 32 * G}, tone(0xFFFFFF, 0.04f));
        if (r.kick) {
            right -= 58 * G;
            ImGui::SetCursorScreenPos({right, p.y + 5 * G});
            bool sure = asked == r.id;
            if (gameButton(sure ? "Sure?" : "Kick", {58 * G, 22 * G}, sure ? 0x4D4D4D : 0x707070, 0x4D4D4D, 12)) {
                if (sure) servers::kick(r.id), asked = 0;
                else asked = r.id, since = ImGui::GetTime();
            }
            right -= 10 * G;
        }
        if (!r.state.empty()) {
            right -= ui::measure(r.state.c_str(), 12).x;
            write({right, middle}, r.state.c_str(), 12, tone(0xA0A0A0));
            right -= 10 * G;
        }
        ImGui::GetWindowDrawList()->PushClipRect(p, {right, p.y + 32 * G}, true);
        write({p.x + 14 * G, middle}, r.name.c_str(), 14, tone(0xFFFFFF));
        ImGui::GetWindowDrawList()->PopClipRect();
        ImGui::SetCursorScreenPos({p.x, p.y + 32 * G});
        ImGui::Dummy({1, 0});
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    if (foot > 0) write({at.x + 14 * G, at.y + size.y - 17 * G}, v.note.c_str(), 12, tone(0xA8A8A8));
    end();
}

static void drawFake(const View& v) {
    using namespace ui;
    static const char* names[] = {"Game", "Display", "Graphics", "Audio", "Controls", "Controller", "Other", "Video", "Mods"};
    static const char* buttons[] = {"Resume", "Invite Friends", "Settings", "I'm Stuck", "Feedback", "Quit"};
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    G = v.scale;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(screen);
    ImGui::Begin("leet-fake", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::BringWindowToDisplayBack(ImGui::GetCurrentWindow());
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (v.page == Players) {
        for (int i = 0; i < 6; i++) {
            ImVec2 p{67 * G, screen.y + (i * 40 - 352) * G};
            ImGui::SetCursorScreenPos(p);
            if (ImGui::InvisibleButton(buttons[i], {235 * G, 40 * G}) && i == 2) fake = 7;
            write({p.x + 12 * G, p.y + 20 * G}, buttons[i], 18, tone(0xFFFFFF));
        }
    } else {
        ImVec2 a{(screen.x - 700 * G) / 2, (screen.y - 400 * G) / 2}, c{a.x + 20 * G, a.y + 80 * G};
        d->AddRectFilled(a, {a.x + 700 * G, a.y + 400 * G}, tone(0, 0.784f));
        d->AddRectFilled(c, {c.x + contentWidth * G, c.y + contentHeight * G}, tone(0xFFFFFF, 0.05f));
        write({a.x + 30 * G, a.y + 30 * G}, "Settings", 18, tone(0xFFFFFF));
        float words = 0, x = c.x;
        for (auto n : names) words += ui::measure(n, 14).x;
        float extra = (contentWidth * G - words - 40 * G) / 9;
        for (int i = 0; i < 9; i++) {
            float w = ui::measure(names[i], 14).x + extra;
            ImGui::SetCursorScreenPos({x, c.y - 25 * G});
            if (ImGui::InvisibleButton(names[i], {w, 25 * G})) fake = i;
            d->AddRectFilled({x, c.y - 25 * G}, {x + w, c.y}, tone(fake == i ? 0xFFFFFF : 0, fake == i ? 0.05f : 0.47f), 5 * G, ImDrawFlags_RoundCornersTop);
            write({x + extra / 2, c.y - 12.5f * G}, names[i], 14, tone(0xFFFFFF, fake == i ? 1 : 0.6f));
            x += w + 5 * G;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw() {
    View v;
    {
        std::lock_guard g(lock);
        v = view;
    }
    if (!v.page && fake < 0) {
        drawn = listOpen = false;
        return;
    }
    if (v.page == Players) drawPlayers(v);
    else if (v.page) drawSettings(v);
    if (fake >= 0) drawFake(v);
    drawn = true;
}

static void demo() {
    static bool begun;
    if (!begun && GetEnvironmentVariableA("LEET_SETTINGS", nullptr, 0)) fake = 0;
    begun = true;
    if (fake < 0) return;
    placed = true;
    View next;
    next.page = !fake ? Players : fake == 7 ? Video : fake == 8 ? Mods : None;
    next.scale = 1.3f;
    next.width = contentWidth * next.scale, next.height = contentHeight * next.scale;
    next.x = (1920 - next.width) / 2, next.top = 540 + 120 * next.scale;
    next.limit = 8;
    next.rows = {{1, "Alex", "Host", false}, {2, "Mason", "", true}, {3, "Riley", "", true}, {4, "Jordan", "Joining", false}, {5, "Quinn with a very long display name", "", true}};
    std::lock_guard g(lock);
    view = std::move(next);
}
}

extern const Module menusModule;
const Module menusModule{.name = "menus", .menu = menus::menu, .tick = menus::tick, .leave = menus::leave, .draw = menus::draw, .demo = menus::demo};
