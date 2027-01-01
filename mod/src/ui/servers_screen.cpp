#include "style.hpp"
#include "game.hpp"
#include "servers.hpp"
#include "party.hpp"
#include "imgui_internal.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace ui {
static void serverList(const std::vector<servers::Server>& known, int& selected, int& tab) {
    static const char* tabs[] = {"Your servers", "Friends"};
    static int view;
    auto slots = servers::slots();
    gameTabs(tabs, 2, view);
    gameContent(view ? "friends" : "own", 760, 300);
    if (view == 0) {
        if (known.empty()) hintText("You have no servers yet. Create one to play with your friends.");
        for (int i = 0; i < (int)known.size(); i++) {
            auto& s = known[i];
            bool start = false;
            const auto& slot = slots[s.slot];
            if (slotRow(i + 1, s.name.empty() ? "Unnamed" : s.name, slot.used ? "Net worth" : "New world", slot.used ? money(slot.worth) : "", 0x4AFF0A, "World", slot.used ? slot.name : "Slot " + std::to_string(s.slot + 1), "Start", start)) selected = i, tab = 0;
            if (start && !servers::busy()) servers::host(i);
        }
    } else {
        auto found = servers::found();
        if (found.empty()) hintText("None of your Steam friends have an open game right now.");
        for (int i = 0; i < (int)found.size(); i++) {
            auto& f = found[i];
            bool joining = false;
            std::string about = f.mod.empty() ? f.rules : f.mod;
            slotRow(i + 1, f.name, "Host", f.host, 0xA0A0A0, f.room.empty() ? "" : "Players", f.room + (about.empty() ? "" : "   " + about), f.full ? nullptr : "Join", joining);
            if (joining) servers::join(f.lobby);
        }
    }
    endGameContent();
    if (view == 0) {
        ImGui::SetCursorScreenPos(inside(300, 395));
        if (gameButton("New Server", {200 * G, 40 * G}, 0x278218, 0x3BB727, 18)) selected = servers::add(), tab = 0;
    }
}

static void serverPage(servers::Server s, int& selected, int& tab, bool opened) {
    static const char* tabs[] = {"World", "Rules", "Players"};
    static char name[41], filter[41];
    static int named = -1;
    if (named != selected || opened) {
        named = selected;
        snprintf(name, sizeof name, "%s", s.name.c_str());
    }
    bool changed = false;
    auto slots = servers::slots();
    int index = selected;
    (servers::Rules&)s = servers::rulesOf(s);
    if (slots[s.slot].used && s.bonus && !s.paid) s.bonus = 0, changed = true;
    int view = std::min(tab, 2);
    gameTabs(tabs, 3, view);
    tab = view == 2 ? 3 : view;
    ImGui::PushID(tab);
    gameContent("page", 760, 300);
    if (tab == 0) {
        ImVec2 p = gameRow("Server name");
        ImGui::SetCursorScreenPos({p.x + ImGui::GetContentRegionAvail().x - 270 * G, p.y + 2 * G});
        if (gameInput("##name", "Enter name...", name, sizeof name, 260)) s.name = name, changed = true;
        ImGui::SetCursorScreenPos({p.x, p.y + 39 * G});
        changed |= gameDropdown("Who can join", {"Friends", "Invite only"}, s.access);
        std::vector<std::string> worlds;
        for (int i = 0; i < (int)slots.size(); i++) worlds.push_back(std::to_string(i + 1) + ". " + (slots[i].used ? slots[i].name + (slots[i].worth ? "  " + money(slots[i].worth) : "") : "New world"));
        changed |= gameDropdown("World", worlds, s.slot);
        static const int limits[] = {2, 4, 6, 8, 12, 16};
        int limit = 3;
        for (int i = 0; i < 6; i++)
            if (s.limit == limits[i]) limit = i;
        if (gameDropdown("Max players", {"2", "4", "6", "8", "12", "16"}, limit)) s.limit = limits[limit], changed = true;
        if (s.limit > 4) hintText("Above 4, every player needs this mod. The room stays at 4 while somebody does not have it.");
        hintText(slots[s.slot].used ? "The save is backed up every time you start the server." : "A new world is made in this slot. Start the server to set it up.");
    } else if (tab == 1) {
        static const float speeds[] = {0.5f, 1, 2, 4};
        static const int amounts[] = {0, 1000, 10000, 100000};
        int time = 1, cash = 0;
        for (int i = 0; i < 4; i++) {
            if (s.time == speeds[i]) time = i;
            if (s.bonus == amounts[i]) cash = i;
        }
        changed |= gameTick("Players can hurt each other", s.hurt);
        changed |= gameDropdown("Police", {"Quiet", "Normal", "Strict"}, s.police);
        if (gameDropdown("Time speed", {"0.5x", "1x", "2x", "4x"}, time)) s.time = speeds[time], changed = true;
        if (slots[s.slot].used) hintText("Starting money is only for a new world.");
        else
        if (gameDropdown("Starting money", {"None", "$1,000", "$10,000", "$100,000"}, cash)) s.bonus = amounts[cash], changed = true;
        if (!slots[s.slot].used) hintText("You choose the other rules and what you start with when the world is made.");
        else hintText(s.paid ? "Starting money was already paid into this server's bank." : "Starting money is paid into the shared bank once.");
    } else if (tab == 2) {
    } else {
        changed |= gameTick("Only allowed players can join", s.whitelist);
        gameInput("##filter", "Search your Steam friends...", filter, sizeof filter, 740);
        ImGui::BeginChild("people");
        auto contacts = servers::contacts();
        for (auto* extra : {&s.allowed, &s.banned})
            for (auto& [id, who] : *extra)
                if (std::none_of(contacts.begin(), contacts.end(), [&](auto& c) { return c.id == id; })) contacts.push_back({id, who});
        for (auto& c : contacts) {
            if (!contains(c.name, filter)) continue;
            ImGui::PushID((void*)(uintptr_t)c.id);
            bool in = s.allowed.count(c.id), out = s.banned.count(c.id);
            ImVec2 p = gameRow(c.name.c_str(), 30);
            float right = p.x + ImGui::GetContentRegionAvail().x;
            ImGui::SetCursorScreenPos({right - 180 * G, p.y + 4 * G});
            if (gameButton("Allowed", {80 * G, 22 * G}, in ? 0x278218 : 0x676767, in ? 0x3BB727 : 0xB4B4B4, 12, in ? 1 : 0.3f, semiItalic)) {
                changed = true;
                if (in) s.allowed.erase(c.id);
                else s.allowed[c.id] = c.name, s.banned.erase(c.id);
            }
            ImGui::SetCursorScreenPos({right - 92 * G, p.y + 4 * G});
            if (gameButton("Banned", {80 * G, 22 * G}, out ? 0xD13628 : 0x676767, out ? 0x9F2E2E : 0xB4B4B4, 12, out ? 1 : 0.3f, semiItalic)) {
                changed = true;
                if (out) s.banned.erase(c.id);
                else s.banned[c.id] = c.name, s.allowed.erase(c.id);
            }
            ImGui::SetCursorScreenPos({p.x, p.y + 30 * G});
            ImGui::Dummy({1, 0});
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    endGameContent();
    ImGui::PopID();
    if (changed) servers::update(index, s);
    ImGui::BeginDisabled(servers::busy());
    ImGui::SetCursorScreenPos(inside(300, 395));
    if (gameButton("Start Server", {200 * G, 40 * G}, 0x278218, 0x3BB727, 18)) servers::host(index);
    ImGui::SetCursorScreenPos(inside(700, 405));
    static double asked = -10;
    bool sure = ImGui::GetTime() - asked < 3;
    if (gameButton(sure ? "Sure?" : "Delete", {80 * G, 22 * G}, 0xD13628, 0x9F2E2E, 12, 1, semiItalic)) {
        asked = sure ? -10 : ImGui::GetTime();
        if (sure) {
            servers::remove(index);
            selected = named = -1;
        }
    }
    ImGui::EndDisabled();
}

static void statusLine() {
    std::string joining = party::status();
    bool busy = party::view().busy, room = busy || party::view().failed;
    write(inside(20, room ? 432 : 416), (joining.empty() ? servers::note() : joining).c_str(), 12, tone(0xA8A8A8));
    if (!room) return;
    ImGui::SetCursorScreenPos(inside(20, 398));
    if (gameButton(busy ? "Cancel" : "Close", {100 * G, 22 * G}, 0x707070, 0x4D4D4D, 12, 1, semiItalic)) busy ? servers::cancelJoin() : servers::dismissJoin();
}

void serversScreen(float t) {
    static int selected = -1, tab;
    auto known = servers::list();
    if (selected >= (int)known.size()) selected = -1;
    if (stepBack.exchange(false)) {
        if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) ImGui::ClosePopupToLevel(0, true);
        else if (selected >= 0) selected = -1;
        else servers::setOpen(false);
    }
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    std::string heading = selected < 0 ? "Servers" : known[selected].name.empty() ? "Unnamed" : known[selected].name;
    if (gamePanel("servers", heading.c_str(), 800, 450, t)) {
        ImGui::SetCursorScreenPos(inside(680, 17));
        if (gameButton("Back", {100 * G, 26 * G}, 0x707070, 0x4D4D4D, 14)) {
            if (selected < 0) servers::setOpen(false);
            else selected = -1;
        }
        static int before = -1;
        int now = selected;
        if (selected < 0) serverList(known, selected, tab);
        else serverPage(known[selected], selected, tab, before != selected);
        before = now;
        statusLine();
    }
    endGamePanel();
}
}
