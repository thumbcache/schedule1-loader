#include "game.hpp"
#include "il2cpp.hpp"
#include "inventory_slot.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <climits>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace weapons {
struct Entry {
    std::string place, id;
    int slot = 0, quantity = 1, value = 0;
    bool swapped = false;
};
struct Place {
    std::string key;
    std::vector<Object*> slots;
    bool lasting = true;
};
using Records = std::map<std::string, std::vector<Entry>>;

static bool host, checked, wasSaving;
static std::string saveKey;
static std::vector<Entry> swapped, missing;
static std::atomic<int> copied{0};
static std::filesystem::path copyFrom, copyTo;

static std::filesystem::path recordFile() { return std::filesystem::path(gameDir()) / L"leet-items.ini"; }

static Records readRecords() {
    Records all;
    std::ifstream f(recordFile());
    for (std::string line; std::getline(f, line);) {
        std::istringstream in(line);
        std::string key;
        Entry e;
        if (std::getline(in, key, '\t') && std::getline(in, e.place, '\t') && std::getline(in, e.id, '\t') && in >> e.slot >> e.quantity >> e.value >> e.swapped && donorOf(e.id)) all[key].push_back(e);
    }
    return all;
}

static bool writeRecords(const Records& all) {
    auto fresh = recordFile();
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::trunc);
        for (auto& [key, entries] : all)
            for (auto& e : entries) f << key << '\t' << e.place << '\t' << e.id << '\t' << e.slot << ' ' << e.quantity << ' ' << e.value << ' ' << e.swapped << '\n';
        f.flush();
        if (!f) return false;
    }
    std::error_code e;
    std::filesystem::rename(fresh, recordFile(), e);
    return !e;
}

std::string idOf(Object* instance) {
    Object* def = instance ? il::get<Object*>(instance, "_definition", nullptr) : nullptr;
    return il::alive(def) ? il::text(il::call(def, "get_ID")) : "";
}

static bool clothing(Object* item) { return il::isA(item, il::cls("ScheduleOne.Clothing", "ClothingInstance")); }
static const char* valueField(Object* item) { return clothing(item) ? "Color" : "Value"; }

static Object* itemIn(Object* slot) { return slot ? il::call(slot, "get_ItemInstance") : nullptr; }

static std::string guidOf(Object* owner) {
    Object* boxed = il::alive(owner) ? il::call(owner, "get_GUID") : nullptr;
    if (!boxed) return "";
    auto* bytes = (const unsigned char*)il::unbox(boxed);
    char text[33];
    unsigned any = 0;
    for (int i = 0; i < 16; i++) snprintf(text + i * 2, 3, "%02x", bytes[i]), any |= bytes[i];
    return any ? text : "";
}

static Place placeOf(Object* storage) {
    bool hidden = true;
    Place p;
    p.slots = il::list(il::call(storage, "get_ItemSlots"));
    if (il::isA(storage, il::cls("ScheduleOne.Storage", "WorldStorageEntity"))) p.key = guidOf(storage);
    for (auto [space, name] : {std::pair{"ScheduleOne.EntityFramework", "BuildableItem"}, std::pair{"ScheduleOne.Vehicles", "LandVehicle"}}) {
        if (!p.key.empty()) break;
        Class* type = il::cls(space, name);
        if (type) p.key = guidOf(il::call(storage, "GetComponentInParent", {il::typeOf(type), &hidden}, "Type,Boolean"));
    }
    if (!p.key.empty()) return p;
    p.lasting = false;
    p.key = "session " + std::to_string((uintptr_t)il::nativePtr(storage));
    return p;
}

static std::vector<Place> places(bool everywhere) {
    std::vector<Place> all;
    if (Object* inventory = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"))) all.push_back({"self", il::list(il::get<Object*>(inventory, "hotbarSlots", nullptr)), true});
    Object* me = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &me);
    Object* clothes = il::alive(me) ? il::get<Object*>(me, "Clothing", nullptr) : nullptr;
    if (il::alive(clothes)) all.push_back({"wearing", il::list(il::call(clothes, "get_ItemSlots")), true});
    if (Place pack{"backpack", {}, true}; inv::backpack(pack.slots)) all.push_back(pack);
    if (!everywhere || !host) return all;
    Class* storage = il::cls("ScheduleOne.Storage", "StorageEntity");
    for (Object* s : il::array(il::callStatic(il::cls("UnityEngine", "Resources"), "FindObjectsOfTypeAll", {il::typeOf(storage)}, "Type")))
        if (il::alive(s)) all.push_back(placeOf(s));
    return all;
}

static Entry entryOf(const Place& p, int slot, Object* item, const std::string& id) {
    return {p.key, id, slot, il::value(il::call(item, "get_Quantity"), 1), il::get<int>(item, valueField(item), 0), false};
}

static bool put(Object* slot, const std::string& id, int quantity, int value) {
    Object* def = findDefinition(id);
    Object* item = def ? il::call(def, "GetDefaultInstance", {&quantity}) : nullptr;
    if (!item) return false;
    il::write(item, valueField(item), value);
    bool internal = false, ok = false;
    il::call(slot, "SetStoredItem", {item, &internal}, nullptr, &ok);
    return ok && idOf(itemIn(slot)) == id;
}

static int donorSize(const char* donor) {
    Object* def = findDefinition(donor);
    if (il::isA(def, il::cls("ScheduleOne.Clothing", "ClothingDefinition"))) return INT_MAX;
    return def ? il::get<int>(def, "DefaultValue", 0) : 0;
}

static int swapOut(bool everywhere, bool remember) {
    int count = 0;
    for (auto& p : places(everywhere))
        for (int i = 0; i < (int)p.slots.size(); i++) {
            Object* item = itemIn(p.slots[i]);
            std::string id = item ? idOf(item) : "";
            const char* donor = donorOf(id);
            if (!donor) continue;
            Entry e = entryOf(p, i, item, id);
            e.swapped = true;
            if (!put(p.slots[i], donor, e.quantity, std::min(e.value, donorSize(donor)))) continue;
            if (remember) swapped.push_back(e);
            count++;
        }
    if (count) logf("weapons: swapped %d custom items for vanilla ones, remembered %d", count, (int)remember);
    return count;
}

static bool splitBack(Place& p, Object* stack, const Entry& e, int value) {
    bool internal = false;
    int gone = -e.quantity;
    for (Object* slot : p.slots)
        if (slot && !itemIn(slot) && put(slot, e.id, e.quantity, value)) return il::call(stack, "ChangeQuantity", {&gone, &internal}), true;
    return false;
}

static bool takeBack(std::vector<Place>& all, const Entry& e) {
    const char* donor = donorOf(e.id);
    if (!donor) return false;
    for (int pass = 0; pass < 2; pass++)
        for (auto& p : all) {
            if (pass ? p.key != "self" : p.key != e.place) continue;
            for (int i = 0; i < (int)p.slots.size(); i++) {
                if (!pass && i != e.slot) continue;
                Object* item = itemIn(p.slots[i]);
                if (!item || idOf(item) != donor) continue;
                int value = il::get<int>(item, valueField(item), 0);
                if (value == std::min(e.value, donorSize(donor))) value = e.value;
                if (il::value(il::call(item, "get_Quantity"), 1) > e.quantity) {
                    if (splitBack(p, p.slots[i], e, value)) return true;
                    continue;
                }
                return put(p.slots[i], e.id, e.quantity, value);
            }
        }
    return false;
}

static bool putBack(std::vector<Place>& all, const Entry& e) {
    for (int pass = 0; pass < 2; pass++)
        for (auto& p : all) {
            if (p.key != (pass && e.place == "wearing" ? "self" : e.place)) continue;
            for (int i = 0; i < (int)p.slots.size(); i++)
                if ((pass || i == e.slot) && !itemIn(p.slots[i])) return put(p.slots[i], e.id, e.quantity, e.value);
        }
    return false;
}

static void restore() {
    static DWORD tried;
    if (swapped.empty() && (missing.empty() || GetTickCount() - tried < 10000)) return;
    tried = GetTickCount();
    auto all = places(true);
    int back = 0, total = int(swapped.size() + missing.size());
    for (auto& e : swapped) back += takeBack(all, e);
    std::vector<Entry> waiting;
    for (auto& e : missing) putBack(all, e) ? void(back++) : waiting.push_back(e);
    if (back) say(std::to_string(back) + (back == 1 ? " custom item is" : " custom items are") + " back in place.");
    logf("weapons: put back %d of %d custom items", back, total);
    swapped.clear();
    missing = waiting;
}

static void takeStock() {
    auto records = readRecords();
    auto all = places(true);
    std::map<std::string, int> found;
    for (auto& p : all)
        for (Object* slot : p.slots)
            if (std::string id = idOf(itemIn(slot)); donorOf(id)) found[id]++;
    int known = 0;
    for (auto& e : records[saveKey]) {
        known++;
        if (e.swapped) {
            swapped.push_back(e);
            continue;
        }
        bool there = false;
        for (auto& p : all)
            if (p.key == e.place && e.slot < (int)p.slots.size() && idOf(itemIn(p.slots[e.slot])) == e.id) there = true;
        if (there) found[e.id]--;
        else missing.push_back(e);
    }
    std::erase_if(missing, [&](const Entry& e) { return found[e.id]-- > 0; });
    logf("weapons: record has %d items, %d missing, %d to swap back", known, (int)missing.size(), (int)swapped.size());
}

static void record() {
    std::vector<Entry> entries;
    for (auto& p : places(true))
        for (int i = 0; p.lasting && i < (int)p.slots.size(); i++) {
            Object* item = itemIn(p.slots[i]);
            if (p.key == "backpack") break;
            if (std::string id = item ? idOf(item) : ""; donorOf(id)) entries.push_back(entryOf(p, i, item, id));
        }
    for (auto* list : {&swapped, &missing})
        for (auto& e : *list)
            if (e.place.rfind("session", 0)) entries.push_back(e);
    auto all = readRecords();
    if (entries.empty() && !all.count(saveKey)) return;
    all[saveKey] = entries;
    if (entries.empty()) all.erase(saveKey);
    logf("weapons: noted %d custom items for this save, %s", (int)entries.size(), writeRecords(all) ? "ok" : "failed");
}

static DWORD WINAPI copySave(void*) {
    std::error_code e;
    if (std::filesystem::exists(copyTo, e)) return copied = 1, 0;
    auto fresh = copyTo;
    fresh += L".new";
    std::filesystem::create_directories(copyTo.parent_path(), e);
    std::filesystem::remove_all(fresh, e);
    std::filesystem::copy(copyFrom, fresh, std::filesystem::copy_options::recursive, e);
    if (!e) std::filesystem::rename(fresh, copyTo, e);
    logf("weapons: copy of the save %s", e ? "failed" : "ok");
    copied = e ? -1 : 1;
    return 0;
}

static void startCopy() {
    Object* loader = il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager"));
    std::string folder = loader ? il::text(il::call(loader, "get_LoadedGameFolderPath")) : "";
    Object* info = loader ? il::call(loader, "get_ActiveSaveInfo") : nullptr;
    if (folder.empty()) return;
    copyFrom = (const char8_t*)folder.c_str();
    if (!copyFrom.has_filename()) copyFrom = copyFrom.parent_path();
    uint64_t made = info ? il::get<uint64_t>(info, "DateCreated", 0) & 0x3FFFFFFFFFFFFFFFull : 0;
    saveKey = copyFrom.filename().string() + "@" + std::to_string(made);
    copyTo = std::filesystem::path(gameDir()) / L"leet-backups" / (copyFrom.filename().string() + ".before-items-" + std::to_string(made));
    copied = 2;
    HANDLE t = CreateThread(nullptr, 0, copySave, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    else copied = -1;
}

void savesEnter(bool isHost) {
    host = isHost;
    checked = wasSaving = false;
    saveKey.clear();
    swapped.clear(), missing.clear();
    if (copied != 2) copied = 0;
}

bool savesReady() { return !host || (copied == 1 && !saveKey.empty()); }

static bool saving() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Persistence", "SaveManager"));
    return manager && il::value(il::call(manager, "get_IsSaving"), false);
}

void savesTick(bool matched, bool settled) {
    if (host && saveKey.empty() && copied != 2 && !saving()) startCopy();
    if (host && !checked) {
        if (!settled || copied == 2) return;
        checked = true;
        if (!saveKey.empty()) takeStock();
    }
    static DWORD lastWide;
    static bool wasMatched = true;
    if (!matched) {
        bool wide = wasMatched || GetTickCount() - lastWide > 5000;
        if (wide) lastWide = GetTickCount();
        swapOut(wide, true);
    } else if (settled) restore();
    wasMatched = matched;
    if (!host) return;
    bool busy = saving();
    if (wasSaving && !busy) record();
    wasSaving = busy;
}

void savesLeave() {
    host = checked = wasSaving = false;
    swapped.clear(), missing.clear();
    saveKey.clear();
}

int replaceForGood() {
    int count = swapOut(true, false) + (int)swapped.size();
    swapped.clear(), missing.clear();
    if (host && !saveKey.empty()) {
        auto all = readRecords();
        if (all.erase(saveKey)) writeRecords(all);
    }
    return count;
}
}
