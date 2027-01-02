#include "boards_world.hpp"
#include "boards_cover.hpp"
#include "boards_fall.hpp"
#include "fights_vault.hpp"
#include "frame.hpp"
#include "models.hpp"
#include "robbery_core.hpp"

namespace panes {
BoardOptions boardOptions;
static nights::Vault vault{L"leet-glass-worlds.ini", "glass"};
static std::vector<boards::Kept> waiting, early;

struct Hung { il::Held object, renderer; Vec3 at; float size = 1; bool on = true; };
struct Loose { il::Held object; Vec3 from, way; boards::Fall fall; float age = 0; bool wood = false; };
static std::vector<Hung> hung;
static std::vector<Loose> loose;
static constexpr size_t mostLoose = 40, mostCorners = 40000;

void describe(Site& s, const std::string& path) {
    boards::Owner owner = boards::ownerOf(path);
    s.kind = (uint8_t)(boards::sliver(s.flat.rim) ? boards::Kind::Thing : owner.kind), s.door = boards::isDoor(path), s.shop = -1;
    for (int i = 0; owner.shop && i < (int)robbery::shops.size(); i++)
        if (std::string(robbery::shops[i].code) == owner.shop) s.shop = (int8_t)i;
}

bool wooden(const Site& s) { return s.cover != (uint8_t)boards::Stuff::Cardboard; }

void board(Body& b, int site) {
    Site& s = b.sites[site];
    s.state = Boarded, s.strain = 0, s.shut = false;
    s.cover = (uint8_t)boards::stuffFor(s.flat.rim, s.door, seedOf(b, site));
    if (s.holes.size() > 1) s.holes = {s.holes.back()};
    b.stale = true;
}

static Object* playerList() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    return all;
}

std::vector<Eye> watchers(const Pose& own, Object* me) {
    std::vector<Eye> out;
    bool found = false;
    for (Object* p : il::list(playerList())) {
        if (!il::alive(p)) continue;
        found |= p == me;
        if (il::value(il::call(p, "get_IsSleeping"), false)) continue;
        Vec3 body = poseOf(transformOf(p)).at;
        if (p == me) out.push_back({own.at, turned(own.turn, {0, 0, 1}), body, true});
        else {
            Vec3 at = il::value(il::call(p, "get_CameraPosition"), Vec3{});
            out.push_back({length(at - body) < 8 ? at : body + Vec3{0, 1.6f, 0}, {}, body, false});
        }
    }
    if (!found) out.push_back({own.at, turned(own.turn, {0, 0, 1}), own.at, true});
    return out;
}

static bool blockedView(Vec3 a, Vec3 b) {
    int mask = 1 | 1 << 15 | 1 << 16 | 1 << 18, solidOnly = 1;
    return il::value(il::callStatic(engineClass("Physics"), "Linecast", {&a, &b, &mask, &solidOnly}, "Vector3,Vector3,Int32"), false);
}

bool watched(Body& b, int site, const std::vector<Eye>& eyes) {
    const Site& s = b.sites[site];
    Pose pose = frameOf(b, s.owner);
    std::vector<Vec3> spots{pose.out(s.flat.at(cut::settle(s.flat.rim, cut::middle(s.flat.rim))))};
    size_t each = std::max<size_t>(1, s.flat.rim.size() / 4);
    for (size_t i = 0; i < s.flat.rim.size(); i += each) spots.push_back(pose.out(s.flat.at(s.flat.rim[i])));
    for (auto& e : eyes) {
        if (s.shop >= 0 && robbery::insideOf({e.body.x, e.body.y, e.body.z}) == s.shop) return true;
        for (Vec3 at : spots) {
            Vec3 to = e.at - at;
            boards::Sight sight = boards::sightOf(length(e.body - at) < 18 ? 0 : length(to), e.aims, -dot(unit(to), e.look));
            if (sight == boards::Sight::Always) return true;
            if (sight == boards::Sight::Free && !blockedView(e.at, at + unit(to) * 0.5f)) return true;
        }
    }
    return false;
}

bool keeperIn(const Site& s) {
    static std::vector<il::Held>& zones = *new std::vector<il::Held>(robbery::shops.size());
    static DWORD last;
    if (s.shop < 0 || !robbery::shops[s.shop].closes) return true;
    if (!il::alive(zones[s.shop].object) && (!last || GetTickCount() - last > 20000)) {
        last = GetTickCount();
        int found = 0;
        for (auto& z : zones) z.set(nullptr);
        for (Object* zone : frame::findAll(il::cls("ScheduleOne.Map", "NPCPresenceAccessZone")))
            for (Object* door : il::array(il::alive(zone) ? il::get<Object*>(zone, "Doors", nullptr) : nullptr))
                for (size_t i = 0; il::alive(door) && i < zones.size(); i++) {
                    Vec3 at = poseOf(transformOf(door)).at;
                    if (!robbery::shops[i].closes || !robbery::within({at.x, at.y, at.z}, robbery::shops[i].door, 2) || zones[i].object) continue;
                    zones[i].set(zone), found++;
                }
        logf("glass: opening hours of %d shops found", found);
    }
    Object* zone = zones[s.shop].object;
    return !il::alive(zone) || il::value(il::call(zone, "get_IsOpen"), true);
}

static Object* timber() {
    static il::Held donor;
    static DWORD last;
    if (!il::alive(donor.object) && (!last || GetTickCount() - last > 10000)) {
        last = GetTickCount();
        for (Object* m : il::array(il::callStatic(engineClass("Resources"), "FindObjectsOfTypeAll", {il::typeOf(engineClass("Material"))}, "Type")))
            if (il::alive(m) && il::text(il::call(m, "get_name")) == "payphone mat") {
                donor.set(m);
                break;
            }
        if (!il::alive(donor.object)) logf("glass: no material for boards, they stay dark");
    }
    Object* made = il::alive(donor.object) ? models::detailed(donor.object, "glass/boards.png", "glass/boards_n.png", "glass/boards_m.png") : nullptr;
    return il::alive(made) ? made : look(Hollow);
}

static cut::P upOf(const Flat& f, const Pose& pose) {
    cut::P up{turned(pose.turn, f.u).y, turned(pose.turn, f.v).y};
    return cut::length(up) < 0.3f ? cut::P{0, 1} : up;
}

static boards::Cover coverOf(const Body& b, int site, const Pose& pose, bool back) {
    const Site& s = b.sites[site];
    cut::Shape rim = s.flat.rim;
    cut::P up = upOf(s.flat, pose);
    if (back) {
        for (cut::P& p : rim) p.x = -p.x;
        std::reverse(rim.begin(), rim.end()), up.x = -up.x;
    }
    return boards::coverOf(rim, up, (boards::Stuff)s.cover, seedOf(b, site) + (back ? 77 : 0));
}

template <class Place, class Turn> static void copy(Sheet& sheet, const boards::Piece& piece, const Flat& f, bool back, Place place, Turn turn) {
    if (sheet.faces.empty()) sheet.faces.resize(1);
    int first = (int)sheet.points.size();
    float way = back ? -1.f : 1.f;
    for (size_t i = 0; i < piece.points.size(); i++) {
        auto p = piece.points[i], n = piece.normals[i];
        sheet.points.push_back(place(f.at({p.x * way, p.y}, back ? -f.depth - p.z : p.z)));
        sheet.normals.push_back(turn(f.u * (n.x * way) + f.v * n.y + f.n * (n.z * way)));
        sheet.uv.push_back({piece.uv[i][0], piece.uv[i][1]});
    }
    for (int i : piece.tris) sheet.faces[0].push_back(first + i);
}

static void block(Object* parent, const Site& s) {
    Object* made = il::create(engineClass("GameObject"));
    bool ok = false, stay = false;
    il::call(made, ".ctor", {il::str("leet board")}, "String", &ok);
    if (!ok) return;
    cut::P low = s.flat.rim[0], high = low;
    for (cut::P p : s.flat.rim) low = {std::min(low.x, p.x), std::min(low.y, p.y)}, high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    Object* t = transformOf(made);
    il::call(t, "SetParent", {parent, &stay}, "Transform,Boolean");
    Vec3 at = s.flat.at(cut::mix(low, high, 0.5f), 0.012f), size{high.x - low.x, high.y - low.y, 0.035f};
    Quat turn = facing(s.flat.u, s.flat.v, s.flat.n);
    il::call(t, "SetPositionAndRotation", {&at, &turn});
    Object* box = il::call(made, "AddComponent", {il::typeOf(engineClass("BoxCollider"))}, "Type");
    if (il::alive(box)) il::call(box, "set_size", {&size});
}

void dressBoards(Body& b, int owner) {
    Part& part = b.parts[owner];
    Object* parent = part.transform.object;
    if (!il::alive(parent)) return;
    bool fixed = b.group >= 0 && !part.moves;
    Pose real = poseOf(parent), pose = fixed ? real : Pose{};
    Sheet sheet;
    std::vector<int> held;
    Vec3 centre;
    float size = 0;
    auto flush = [&] {
        Object* material = sheet.points.empty() ? nullptr : timber();
        Object* made = material ? hang(parent, sheet, {material}) : nullptr;
        if (made) {
            b.overlays.emplace_back().set(made);
            Hung& h = hung.emplace_back();
            h.object.set(made), h.renderer.set(component(transformOf(made), "MeshRenderer"));
            h.at = centre * (1.f / (float)held.size()), h.size = size;
            for (int site : held)
                if (fixed) block(transformOf(made), b.sites[site]);
        }
        sheet = {}, held.clear(), centre = {}, size = 0;
    };
    for (int i = 0; i < (int)b.sites.size(); i++) {
        const Site& s = b.sites[i];
        if (s.owner != owner || s.state != Boarded) continue;
        bool twice = (s.pane->flags & Double) && !(s.pane->flags & Open);
        for (int back = 0; back <= (twice ? 1 : 0); back++) {
            auto cover = coverOf(b, i, fixed ? Pose{} : real, back);
            for (auto& piece : cover.pieces) copy(sheet, piece, s.flat, back, [&](Vec3 p) { return pose.in(p); }, [&](Vec3 n) { return unturned(pose.turn, n); });
        }
        Vec3 at = s.flat.at(cut::middle(s.flat.rim));
        centre = centre + (fixed ? at : real.out(at)), held.push_back(i);
        size = std::max(size, std::sqrt(cut::area(s.flat.rim)));
        if (sheet.points.size() > mostCorners) flush();
    }
    flush();
}

static float floorUnder(Vec3 at, float otherwise) {
    struct { Vec3 point, normal; uint32_t face; float distance; Vec2 uv; int32_t collider; int32_t spare[4]; } hit{};
    Vec3 down{0, -1, 0};
    float range = 40;
    int mask = 1 | 1 << 24 | 1 << 15 | 1 << 18, solidOnly = 1;
    bool ok = il::value(il::callStatic(engineClass("Physics"), "Raycast", {&at, &down, &hit, &range, &mask, &solidOnly}, "Vector3,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false);
    return ok && hit.normal.y > 0.6f ? hit.point.y : otherwise;
}

static void drop(Hung& h) { h.object.set(nullptr), h.renderer.set(nullptr); }

static void remove(Loose& l) {
    if (il::alive(l.object.object)) {
        Object* filter = component(transformOf(l.object.object), "MeshFilter");
        destroy(filter ? il::call(filter, "get_sharedMesh") : nullptr);
        destroy(l.object.object);
    }
    l.object.set(nullptr);
}

static void letGo(const Sheet& sheet, Vec3 from, Vec3 way, float floor, float high, bool wood, cut::Dice& dice) {
    Object* made = hang(nullptr, sheet, {timber()});
    if (!made) return;
    while (loose.size() >= mostLoose) remove(loose.front()), loose.erase(loose.begin());
    Loose& l = loose.emplace_back();
    l.object.set(made), l.from = from, l.way = way, l.wood = wood;
    l.fall.room = std::max(from.y - floor - 0.006f * (float)(loose.size() % 6), 0.02f), l.fall.high = high;
    l.fall.rush = dice.range(0.8f, 1.7f), l.fall.spin = dice.range(0.1f, 0.6f);
    il::call(transformOf(made), "set_position", {&from});
}

void dropBoards(Body& b, int site, Vec3 push) {
    const Site& s = b.sites[site];
    Pose pose = frameOf(b, s.owner);
    Vec3 n = turned(pose.turn, s.flat.n), way{n.x, 0, n.z};
    if (length(way) < 0.7f) return;
    way = unit(way);
    if ((s.pane->flags & Open) && dot(push, way) < -0.2f) way = way * -1;
    auto cover = coverOf(b, site, pose, false);
    cut::Dice dice(seedOf(b, site) + GetTickCount());
    bool wood = cover.stuff != boards::Stuff::Cardboard;
    std::vector<Sheet> parts;
    for (size_t i = 0; i < cover.pieces.size(); i++) {
        auto& piece = cover.pieces[i];
        bool own = wood && parts.size() < 9 && (piece.high.x - piece.low.x) * (piece.high.y - piece.low.y) > 0.03f;
        if (parts.empty() || own) parts.emplace_back();
        if (wood && !own) continue;
        copy(parts.back(), piece, s.flat, false, [&](Vec3 p) { return pose.out(p); }, [&](Vec3 v) { return turned(pose.turn, v); });
    }
    Vec3 middle = pose.out(s.flat.at(cut::middle(s.flat.rim)));
    float floor = floorUnder(middle + way * 0.7f, middle.y - 1.2f);
    for (Sheet& part : parts) {
        if (part.points.empty()) continue;
        Vec3 low = part.points[0], high = low;
        for (Vec3 p : part.points) low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)}, high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        Vec3 from{(low.x + high.x) / 2, low.y, (low.z + high.z) / 2};
        for (Vec3& p : part.points) p = p - from;
        letGo(part, from, way, floor, high.y - low.y, wood, dice);
    }
}

static void tumble(Loose& l, Vec3 eye, float dt) {
    l.age += dt;
    if (l.fall.still) return;
    float hit = l.fall.step(dt);
    Vec3 at = l.from + l.way * l.fall.away - Vec3{0, l.fall.drop, 0}, axis = cross({0, 1, 0}, l.way);
    float half = l.fall.lean / 2;
    Quat turn{axis.x * std::sin(half), axis.y * std::sin(half), axis.z * std::sin(half), std::cos(half)};
    il::call(transformOf(l.object.object), "SetPositionAndRotation", {&at, &turn});
    if (hit > 0.05f && length(at - eye) < 45) play(l.wood ? Noise::Thump : Noise::Rip, at, (l.wood ? 0.8f : 0.3f) * hit, l.fall.high);
}

void tendBoards(Vec3 eye, float dt) {
    for (auto& l : loose)
        if (il::alive(l.object.object)) tumble(l, eye, std::min(dt, 0.05f));
    std::erase_if(loose, [&](Loose& l) {
        bool over = !il::alive(l.object.object) || l.age > 240 || (l.age > 80 && length(l.from - eye) > 14);
        if (over) remove(l);
        return over;
    });
    static DWORD last;
    if (GetTickCount() - last < 400) return;
    last = GetTickCount();
    std::erase_if(hung, [](Hung& h) {
        bool gone = !il::alive(h.object.object);
        if (gone) drop(h);
        return gone;
    });
    for (auto& h : hung) {
        float limit = 55 + 45 * std::min(h.size, 3.f);
        bool on = length(h.at - eye) < (h.on ? limit + 5 : limit);
        if (on == h.on || !il::alive(h.renderer.object)) continue;
        h.on = on;
        il::call(h.renderer.object, "set_enabled", {&on});
    }
}

void clearBoards() {
    for (auto& l : loose) remove(l);
    for (auto& h : hung) drop(h);
    loose.clear(), hung.clear();
}

static const std::vector<boards::Spot>& spots() {
    static const std::vector<boards::Spot> all = [] {
        std::vector<boards::Spot> out;
        for (auto& g : data().groups)
            for (auto& p : g.panes) {
                Vec3 at;
                for (Vec3 q : p.rim) at = at + q * (1.f / (float)p.rim.size());
                if (g.refs[p.owner].moves) at = at + g.refs[p.owner].at;
                out.push_back({at.x, at.y, at.z});
            }
        return out;
    }();
    return all;
}

static int groupOf(int index, const std::vector<int>& base) { return int(std::upper_bound(base.begin(), base.end(), index) - base.begin()) - 1; }

static bool tooEarly(const boards::Kept& k, const std::vector<int>& base) {
    int index = boards::locate(k, spots()), group = index < 0 ? -1 : groupOf(index, base);
    return group >= 0 && group < (int)data().groups.size() && unbuilt(group);
}

static bool restore(const boards::Kept& k, const std::vector<int>& base) {
    int index = boards::locate(k, spots());
    if (index < 0) return false;
    int group = groupOf(index, base);
    Body* b = group >= 0 && group < (int)data().groups.size() ? scenery(group) : nullptr;
    int site = b ? index - base[group] : 0;
    if (!b || site >= (int)b->sites.size()) return false;
    Site& s = b->sites[site];
    if (s.state != Whole || !(s.pane->flags & Breakable) || s.kind == (uint8_t)boards::Kind::Thing) return false;
    for (auto& m : k.marks) s.holes.push_back({unsqueeze(s.flat.rim, m.x, m.y), m.x, m.y, m.shot});
    s.hit = s.holes.back().at;
    s.state = (State)k.stage, s.strain = s.state == Cracked ? toughness(s) * std::min(0.85f, 0.3f * (float)s.holes.size()) : 0;
    if (s.state == Boarded) board(*b, site);
    s.since = k.since, s.shut = k.shut;
    b->stale = true;
    return true;
}

void restoreBoards(const std::vector<int>& base) {
    static DWORD asked;
    if (waiting.empty() && !early.empty() && GetTickCount() - asked > 1000) asked = GetTickCount(), waiting.swap(early);
    if (waiting.empty()) return;
    static int kept, lost;
    for (int i = 0; i < 4 && !waiting.empty(); i++) {
        if (tooEarly(waiting.back(), base)) early.push_back(waiting.back());
        else (restore(waiting.back(), base) ? kept : lost)++;
        waiting.pop_back();
    }
    if (!waiting.empty() || !(kept + lost)) return;
    logf("glass: %d windows as they were left, %d no longer there", kept, lost);
    kept = lost = 0;
}

static std::string noted() {
    std::vector<boards::Kept> all = waiting;
    all.insert(all.end(), early.begin(), early.end());
    int sum = 0;
    std::vector<int> base;
    for (auto& g : data().groups) base.push_back(sum), sum += (int)g.panes.size();
    for (auto& b : bodies())
        for (int i = 0; b->group >= 0 && !b->failed && i < (int)b->sites.size(); i++) {
            const Site& s = b->sites[i];
            if (s.state == Whole || s.holes.empty() || s.kind == (uint8_t)boards::Kind::Thing) continue;
            boards::Kept& k = all.emplace_back();
            k.pane = base[b->group] + i, k.at = spots()[k.pane], k.stage = (boards::Stage)s.state, k.since = std::max(s.since, 0), k.shut = s.shut;
            for (auto& h : s.holes) k.marks.push_back({h.x, h.y, h.shot});
        }
    return boards::pack(all);
}

void closeBoardBook() { vault.close(), waiting.clear(), early.clear(); }

void worldOpened(const std::string& key, unsigned long long worldTime) {
    waiting.clear(), early.clear();
    vault.open(key, worldTime, [](const std::string& text) { return boards::unpack(text, waiting); });
}
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) { vault.before(key, stamp, worldTime, noted()); }
void afterSave(const std::string& key, unsigned long long worldTime) { vault.after(key, worldTime); }
}
