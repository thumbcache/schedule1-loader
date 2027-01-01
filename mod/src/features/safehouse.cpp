#include "attach_core.hpp"
#include "defence_gear.hpp"
#include "gunplay_math.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>

namespace defence::safehouse {
using feel::Q;
using feel::V;
struct Wall {
    std::string id, shown;
    bool trophies = false;
    il::Held shelf, root;
    std::vector<il::Held> hidden;
};
static std::vector<Wall> walls;
static il::Held store;

static Vec3 spot(Object* o) { return il::value(il::call(transformOf(o), "get_position"), Vec3{}); }
static void place(Object* t, const char* setter, V v) { il::call(t, setter, {&v}); }
static void face(Object* t, const char* setter, Q q) { il::call(t, setter, {&q}); }

static std::string idOf(Object* shelf) {
    Object* boxed = il::call(shelf, "get_GUID");
    if (!boxed) return "";
    auto* bytes = (const unsigned char*)il::unbox(boxed);
    char text[33];
    for (int i = 0; i < 16; i++) snprintf(text + i * 2, 3, "%02x", bytes[i]);
    return text;
}

ShelfHere shelfNear(Vec3 me) {
    ShelfHere best;
    best.away = 3.5f;
    for (auto& h : homes(me, false))
        for (Object* s : shelvesIn(h.code)) {
            Vec3 gap = spot(s) - me;
            float away = std::sqrt(gap.x * gap.x + gap.z * gap.z);
            if (away < best.away && std::fabs(gap.y) < 3.5f) best = {idOf(s), h.code, away};
        }
    return best;
}

static std::vector<Object*> itemsOn(Object* shelf) {
    std::vector<Object*> out;
    Object* storage = il::get<Object*>(shelf, "StorageEntity", nullptr);
    if (il::alive(storage))
        for (Object* slot : il::list(il::call(storage, "get_ItemSlots")))
            if (Object* item = slot ? il::call(slot, "get_ItemInstance") : nullptr) out.push_back(item);
    return out;
}

static std::vector<Object*> partsOf(Object* object, Class* type) {
    bool yes = true, no = false;
    return type ? il::array(il::call(object, "GetComponentsInternal", {il::typeOf(type), &yes, &yes, &yes, &no, nullptr})) : std::vector<Object*>{};
}

static void strip(Object* copy) {
    bool no = false;
    for (Object* s : partsOf(copy, il::cls("ScheduleOne.Storage", "StoredItem"))) il::callStatic(unity("Object"), "Destroy", {s}, "Object");
    for (Object* tile : partsOf(copy, il::cls("ScheduleOne.Tiles", "FootprintTile"))) il::call(il::call(tile, "get_gameObject"), "SetActive", {&no});
    for (Object* c : partsOf(copy, unity("Collider"))) il::call(c, "set_enabled", {&no});
}

static bool bounds(Object* copy, V& low, V& high) {
    struct Box { V center, extents; };
    bool any = false;
    for (Object* r : partsOf(copy, unity("MeshRenderer"))) {
        if (!il::value(il::call(r, "get_enabled"), false) || !il::value(il::call(il::call(r, "get_gameObject"), "get_activeInHierarchy"), false)) continue;
        Box b = il::value(il::call(r, "get_bounds"), Box{});
        if (b.extents.x + b.extents.y + b.extents.z < 1e-5f) continue;
        V a = b.center - b.extents, z = b.center + b.extents;
        low = any ? V{std::min(low.x, a.x), std::min(low.y, a.y), std::min(low.z, a.z)} : a;
        high = any ? V{std::max(high.x, z.x), std::max(high.y, z.y), std::max(high.z, z.z)} : z;
        any = true;
    }
    return any;
}

static bool aimAlong(Object* copy) {
    Object* t = transformOf(copy);
    for (const char* name : {"1911", "Revolver", "shotty"}) {
        Object* node = weapons::nodeOf(t, name);
        const attach::Joint* j = il::alive(node) ? attach::jointOf(name) : nullptr;
        if (!j) continue;
        Q now = il::value(il::call(node, "get_rotation"), Q{}), gun = feel::unit(now * feel::inverse(Q{j->turn[0], j->turn[1], j->turn[2], j->turn[3]}));
        Q turn = il::value(il::call(t, "get_rotation"), Q{});
        return face(t, "set_rotation", feel::unit(feel::euler({0, 90, 0}) * feel::inverse(gun) * turn)), true;
    }
    return false;
}

static void lieFlat(Object* copy) {
    V low, high;
    if (!bounds(copy, low, high)) return;
    V size = high - low;
    Q turn{};
    if (size.y >= size.x && size.y >= size.z) turn = feel::euler({0, 0, 90}), std::swap(size.x, size.y);
    else if (size.z > size.x) turn = feel::euler({0, 90, 0}), std::swap(size.x, size.z);
    if (size.y < size.z) turn = feel::euler({90, 0, 0}) * turn;
    Object* t = transformOf(copy);
    face(t, "set_rotation", feel::unit(turn * il::value(il::call(t, "get_rotation"), Q{})));
}

static constexpr float rowTop = 0.33f, rowStep = 0.21f, columnWide = 0.31f;

static bool hang(Object* root, Object* item, int index, int count) {
    Object* def = il::get<Object*>(item, "_definition", nullptr);
    Object* stored = il::alive(def) ? il::get<Object*>(def, "StoredItem", nullptr) : nullptr;
    if (!il::alive(store.object)) {
        bool no = false;
        store.set(empty("leet wall store", nullptr));
        il::call(store.object, "SetActive", {&no});
    }
    Object* source = il::alive(stored) ? il::call(stored, "get_gameObject") : nullptr;
    Object* copy = source && il::alive(store.object) ? il::callStatic(unity("Object"), "Instantiate", {source, transformOf(store.object)}, "Object,Transform") : nullptr;
    if (!il::alive(copy)) return false;
    bool world = false, yes = true;
    strip(copy);
    Object* t = transformOf(copy);
    il::call(t, "SetParent", {nullptr, &world}, "Transform,Boolean");
    place(t, "set_position", {0, -400, 0});
    face(t, "set_rotation", {});
    il::call(copy, "SetActive", {&yes});
    if (!aimAlong(copy)) lieFlat(copy);
    V low, high;
    if (!bounds(copy, low, high)) return il::callStatic(unity("Object"), "Destroy", {copy}, "Object"), false;
    bool two = count > 4;
    float room = two ? 0.56f : 1.16f, scale = std::min({1.f, room / std::max(0.01f, high.x - low.x), 0.19f / std::max(0.01f, high.y - low.y)});
    V middle = (low + high) * 0.5f, size = il::value(il::call(t, "get_localScale"), V{1, 1, 1}) * scale;
    V offset = (V{0, -400, 0} - middle) * scale;
    int row = two ? index / 2 : index;
    V at{two ? (index % 2 ? columnWide : -columnWide) : 0, rowTop - rowStep * (float)row, 0.05f + (high.z - low.z) * scale / 2};
    Q turn = il::value(il::call(t, "get_rotation"), Q{});
    il::call(t, "SetParent", {transformOf(root), &world}, "Transform,Boolean");
    place(t, "set_localScale", size);
    place(t, "set_localPosition", at + offset);
    face(t, "set_localRotation", turn);
    for (float side : {-0.3f, 0.3f}) {
        Object* peg = model(transformOf(root), "peg", {paint(0.3f, 0.31f, 0.33f, 0.9f, 0.5f)});
        if (peg) place(transformOf(peg), "set_localPosition", {at.x + side * (high.x - low.x) * scale, at.y - (high.y - low.y) * scale * 0.2f, 0.024f});
    }
    return true;
}

static void hide(Wall& w) {
    bool off = false;
    if (Object* shelf = weapons::nodeOf(w.shelf.object, "2-Tier Wall Shelf"))
        for (Object* r : weapons::partsOf(shelf, "MeshRenderer"))
            if (il::value(il::call(r, "get_enabled"), false)) il::call(r, "set_enabled", {&off}), w.hidden.emplace_back().set(r);
    if (Object* items = weapons::nodeOf(w.shelf.object, "StoredItemContainer")) place(items, "set_localScale", {0.0001f, 0.0001f, 0.0001f}), w.hidden.emplace_back().set(items);
}

static void unhide(Wall& w) {
    bool on = true;
    for (auto& h : w.hidden) {
        if (il::alive(h.object) && il::isA(h.object, unity("Transform"))) place(h.object, "set_localScale", {1, 1, 1});
        else if (il::alive(h.object)) il::call(h.object, "set_enabled", {&on});
        h.set(nullptr);
    }
    w.hidden.clear();
}

static void clear(Wall& w) {
    unhide(w);
    destroy(w.root);
    w.shelf.set(nullptr);
}

static void buildGuns(Wall& w) {
    auto items = itemsOn(w.shelf.object);
    Object* root = w.root.object;
    model(transformOf(root), "board", {paint(0.36f, 0.23f, 0.14f, 0, 0.3f), paint(0.17f, 0.11f, 0.07f, 0, 0.35f)});
    int count = std::min((int)items.size(), 8), shown = 0;
    for (int i = 0; i < count; i++) shown += hang(root, items[(size_t)i], i, count);
    if (w.hidden.empty()) hide(w);
    logf("safehouse: wall shows %d of %d things", shown, (int)items.size());
}

static void buildTrophies(Wall& w, const State& s) {
    static const float looks[][3] = {{0.72f, 0.45f, 0.22f}, {0.75f, 0.76f, 0.78f}, {0.9f, 0.68f, 0.25f}, {0.4f, 0.55f, 0.75f}, {0.75f, 0.2f, 0.18f}};
    auto all = trophies(s);
    int count = 0;
    for (size_t i = 0; i < all.size() && i < std::size(looks); i++) {
        if (!all[i].won) continue;
        Object* cup = model(transformOf(w.root.object), "cup", {paint(looks[i][0], looks[i][1], looks[i][2], 0.95f, 0.75f), paint(0.03f, 0.03f, 0.03f, 0, 0.7f)});
        if (cup) place(transformOf(cup), "set_localPosition", {-0.5f + 0.25f * (float)i, 0.28f, 0.1f}), count++;
    }
    logf("safehouse: %d trophies on the shelf", count);
}

static std::string contentsOf(const Wall& w, const State& s) {
    std::string now = w.trophies ? "t" : "w";
    if (w.trophies)
        for (auto& t : trophies(s)) now += t.won ? '1' : '0';
    else
        for (Object* item : itemsOn(w.shelf.object)) now += weapons::idOf(item) + ",";
    return now;
}

static void rebuild(Wall& w, const State& s, const std::string& now) {
    destroy(w.root);
    w.root.set(empty("leet wall", transformOf(w.shelf.object)));
    w.shown = now;
    if (!w.root.object) return;
    w.trophies ? buildTrophies(w, s) : buildGuns(w);
}

static void find(const State& s) {
    for (auto& site : s.sites) {
        if (!site.safehouse) continue;
        for (Object* shelf : shelvesIn(site.code)) {
            std::string id = idOf(shelf);
            bool guns = isWall(s, id);
            if (!guns && !isTrophyShelf(s, id)) continue;
            if (std::any_of(walls.begin(), walls.end(), [&](const Wall& w) { return w.id == id; })) continue;
            Wall w;
            w.id = id, w.trophies = !guns;
            w.shelf.set(shelf);
            walls.push_back(std::move(w));
        }
    }
}

static bool wantedStill(const Wall& w, const State& s, const std::vector<std::string>& safe) {
    return il::alive(w.shelf.object) && std::find(safe.begin(), safe.end(), w.id) != safe.end() && (w.trophies ? isTrophyShelf(s, w.id) : isWall(s, w.id));
}

void tick(const State& s, Vec3) {
    static DWORD last;
    if (GetTickCount() - last < 1000) return;
    last = GetTickCount();
    if (walls.empty() && s.walls.empty() && s.shelves.empty()) return;
    std::vector<std::string> safe;
    for (auto& site : s.sites)
        if (site.safehouse)
            for (Object* shelf : shelvesIn(site.code)) safe.push_back(idOf(shelf));
    std::erase_if(walls, [&](Wall& w) {
        if (wantedStill(w, s, safe)) return false;
        clear(w);
        return true;
    });
    find(s);
    for (auto& w : walls)
        if (std::string now = contentsOf(w, s); now != w.shown) return rebuild(w, s, now);
}

void leave() {
    for (auto& w : walls) clear(w);
    walls.clear();
    destroy(store);
}
}
