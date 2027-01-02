#include "props_world.hpp"
#include "models.hpp"
#include "notes.hpp"
#include "weapons.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include <cstring>
#include <map>
#include <utility>

namespace props {
static const std::map<std::string, const char*> sheets = {
    {"grinder_body", "tools"}, {"grinder_disc", "tools"}, {"cutter", "tools"}, {"cutter_right", "tools"}, {"cutter_left", "tools"}, {"crowbar", "tools"},
    {"prize_cash", "loot"}, {"prize_gold", "loot"}, {"prize_case", "loot"}, {"prize_watch", "loot"}, {"bag", "loot"},
    {"till_body", "till"}, {"till_drawer", "till"}, {"till_notes", "till"}, {"till_coins", "till"},
    {"safe_body", "safe"}, {"safe_door", "safe"}, {"safe_bolts", "safe"}, {"safe_dial", "safe"}, {"safe_handle", "safe"},
    {"jar_glass", "jar"}, {"jar_label", "jar"}, {"jar_lid", "jar"}, {"box_body", "jar"}, {"box_lid", "jar"}, {"box_tray", "jar"}, {"coin_front", "jar"}, {"coin_bucket", "jar"}, {"coin_hole", "jar"},
    {"coins_jar", "coins"}, {"coins_cup0", "coins"}, {"coins_cup1", "coins"}, {"coins_cup2", "coins"}, {"coins_bucket", "coins"}, {"coins_heap", "coins"}, {"coins_hand", "coins"}, {"coin0", "coins"}, {"coin1", "coins"}, {"coin2", "coins"}, {"coin3", "coins"}, {"coin_pouch", "pouch"},
    {"boot_spare", "boot"}, {"boot_tools", "boot"}, {"boot_blanket", "boot"}, {"boot_leads", "boot"}, {"boot_carton", "boot"}, {"boot_oil", "boot"}, {"dash_papers", "boot"}, {"dash_map", "boot"}, {"dash_shades", "boot"}, {"dash_torch", "boot"}, {"dash_pen", "boot"},
    {"glovebox", "glove"}, {"curtain", "shutter"}, {"rails", "shutter"}, {"padlock", "shutter"},
};
static const std::map<std::string, float> farFrom = {{"till_body", 0.09f}, {"till_drawer", 0.07f}, {"safe_body", 0.12f}, {"safe_door", 0.12f}, {"curtain", 0.35f}, {"rails", 0.35f},
    {"boot_spare", 0.12f}, {"boot_tools", 0.1f}, {"boot_blanket", 0.1f}, {"boot_leads", 0.1f}, {"boot_carton", 0.1f}, {"boot_oil", 0.08f}, {"coin_pouch", 0.08f}, {"jar_glass", 0.06f}, {"jar_lid", 0.06f}, {"box_body", 0.08f}, {"box_lid", 0.08f}, {"box_tray", 0.08f}, {"coin_front", 0.08f}, {"coins_jar", 0.06f}, {"coins_cup0", 0.08f}, {"coins_cup1", 0.08f}, {"coins_cup2", 0.08f}, {"coins_bucket", 0.08f}, {"coins_heap", 0.06f}};

static Object* unity(const char* name) { return il::typeOf(il::cls("UnityEngine", name)); }

Object* skin(const std::string& sheet, float r, float g, float b) {
    Object* gun = weapons::findDefinition("m1911");
    Object* donor = gun ? weapons::donorMaterial(il::get<Object*>(gun, "Equippable", nullptr)) : nullptr;
    std::string file = "locks/tex/" + sheet;
    return donor ? models::detailed(donor, file + ".ltex", file + "_n.ltex", file + "_m.ltex", r, g, b) : nullptr;
}

struct FarEntry { float height, fade; Object* renderers; };

static void lighten(Object* near_, const std::string& name, Object* look, float share) {
    Object* mesh = models::mesh("locks/" + name + "_far.mesh");
    Object* far_ = mesh ? models::attach(camera::transformOf(near_), "far", mesh, {look}, 0) : nullptr;
    Object* group = far_ ? il::call(near_, "AddComponent", {unity("LODGroup")}, "Type") : nullptr;
    Object* list = group ? il::newArray(il::cls("UnityEngine", "LOD"), 2) : nullptr;
    if (!list) return props::show(far_, false);
    Object* objects[2] = {near_, far_};
    for (int i = 0; i < 2; i++) {
        Object *renderer = il::call(objects[i], "GetComponent", {unity("MeshRenderer")}, "Type"), *one = il::newArray(il::cls("UnityEngine", "Renderer"), 1);
        if (!renderer || !one) return props::show(far_, false);
        il::put(one, 0, renderer);
        FarEntry entry{i ? 0.004f : share, 0, one};
        memcpy((char*)list + 0x20 + i * sizeof entry, &entry, sizeof entry);
    }
    il::stored(list, *(size_t*)((char*)list + 0x18) * sizeof(FarEntry));
    il::call(group, "SetLODs", {list});
    il::call(group, "RecalculateBounds");
}

struct Money { const char* name; use::V size; float amount; int high; };
static constexpr Money money[] = {{"prize_cash", {0.17f, 0.053f, 0.073f}, 100, 2}, {"till_notes", {0.07f, 0.021f, 0.156f}, 50, 1}};

static Object* gameCash(Object* parent, const std::string& name) {
    static bool told[2];
    for (auto& m : money) {
        if (name != m.name) continue;
        Object* made = notes::bundle(parent, m.size, m.amount, m.high);
        bool found = il::alive(made);
        if (!std::exchange(told[found], true)) logf(found ? "props: cash is the game's own model" : "props: the game's cash was not found, ours is used");
        return made;
    }
    return nullptr;
}

Object* make(Object* parent, const std::string& name) {
    if (Object* cash = gameCash(parent, name)) return cash;
    auto sheet = sheets.find(name);
    Object* mesh = sheet == sheets.end() ? nullptr : models::mesh("locks/" + name + ".mesh");
    Object* look = mesh ? skin(sheet->second) : nullptr;
    Object* made = look ? models::attach(parent, "leet " + name, mesh, {look}, 0) : nullptr;
    if (auto far_ = farFrom.find(name); made && far_ != farFrom.end()) lighten(made, name, look, far_->second);
    return made;
}

Object* anchor(const char* name, use::Place at) {
    Object* made = il::create(il::cls("UnityEngine", "GameObject"));
    bool ok = false;
    il::call(made, ".ctor", {il::str(name)}, "String", &ok);
    if (!ok) return nullptr;
    put(made, at);
    return made;
}

void put(Object* thing, use::Place at) {
    Object* t = camera::transformOf(thing);
    camera::put(t, "set_position", at.at), camera::put(t, "set_rotation", at.facing);
}
void set(Object* thing, use::Place at) {
    Object* t = camera::transformOf(thing);
    camera::put(t, "set_localPosition", at.at), camera::put(t, "set_localRotation", at.facing);
}
void show(Object* thing, bool on) {
    if (il::alive(thing)) il::call(thing, "SetActive", {&on});
}
void drop(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}
}
