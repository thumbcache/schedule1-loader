#include "car_people.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "car_extra.hpp"
#include "cars.hpp"
#include "models.hpp"
#include "style.hpp"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>

namespace carsound { float shifting(Object* vehicle); }

namespace cars::people {
using camera::put;
using camera::quat;
using camera::vec;
using use::Q;
using use::V;

static constexpr int most = 12;
static constexpr float nearby = 45;
static std::atomic<bool> enabled{true}, dirty{false};
static bool eyes = true;

struct Rider {
    il::Held owner, avatar, vehicle, root, bone[moves::BoneCount], finger[2][3], steps;
    std::vector<il::Held> solid;
    V size{1, 1, 1}, home;
    Q homeTurn;
    int seat = 0;
    float settled = 0;
    bool npc = false, self = false, found = false, headless = false;
};
struct Room {
    il::Held vehicle, inside, wheel;
    const seats::Cabin* cabin = nullptr;
    float steer = 0, last = 0, course = 0;
    bool known = false;
    seats::Motion motion;
    bool used = false, folded = false;
};
static std::vector<std::unique_ptr<Rider>> riders;
static std::vector<std::unique_ptr<Room>> rooms;
struct Cooling {
    il::Held owner, vehicle;
    std::vector<il::Held> solid;
    float age = 0;
};
static std::vector<std::unique_ptr<Cooling>> cooling;

void ownEyes(bool on) { eyes = on; }

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-riders.ini"; }
static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("shown=", 0) == 0) enabled = line[6] != '0';
}
static void save() { std::ofstream(optionFile()) << "shown=" << enabled << '\n'; }

static Object* part(Object* t, const char* type) {
    Class* c = il::cls("UnityEngine", type);
    Object* found = c ? il::call(t, "GetComponent", {il::typeOf(c)}, "Type") : nullptr;
    return il::alive(found) ? found : nullptr;
}

static bool learn(Rider& r) {
    Object* t = il::get<Object*>(r.avatar.object, "HipBone", nullptr);
    if (!il::alive(t)) return false;
    r.root.set(transformOf(r.avatar.object)), r.bone[moves::Hips].set(t);
    for (int i = moves::Spine; i < moves::BoneCount; i++) {
        t = il::call(r.bone[moves::boneParents[i]].object, "Find", {il::str(std::string("mixamorig:") + moves::boneNames[i])});
        if (!il::alive(t)) return false;
        r.bone[i].set(t);
    }
    for (int side = 0; side < 2; side++) {
        t = r.bone[side ? moves::RightHand : moves::LeftHand].object;
        for (int i = 0; i < 3 && il::alive(t); i++) {
            t = il::call(t, "Find", {il::str(std::string("mixamorig:") + (side ? "Right" : "Left") + "HandIndex" + char('1' + i))});
            if (il::alive(t)) r.finger[side][i].set(t);
        }
    }
    return il::alive(r.root.object);
}

static void drop(Rider& r) {
    for (auto* h : {&r.owner, &r.avatar, &r.vehicle, &r.root, &r.steps}) h->set(nullptr);
    for (auto& h : r.bone) h.set(nullptr);
    for (auto& hand : r.finger)
        for (auto& h : hand) h.set(nullptr);
    for (auto& h : r.solid) h.set(nullptr);
}

static void head(Rider& r, bool on) {
    if (on == !r.headless) return;
    r.headless = !on;
    if (Object* neck = r.bone[moves::Neck].object; il::alive(neck)) put(neck, "set_localScale", on ? V{1, 1, 1} : V{0.001f, 0.001f, 0.001f});
}

static void showSelf(Rider& r, bool on) {
    if (il::get<bool>(r.owner.object, "<ThirdPersonMeshesVisibleToLocalPlayer>k__BackingField", on) != on) il::call(r.owner.object, "SetThirdPersonMeshesVisibility", {&on});
}

static void coolDown(Rider& r) {
    auto c = std::make_unique<Cooling>();
    c->owner.set(r.owner.object), c->vehicle.set(r.vehicle.object);
    for (auto& s : r.solid)
        if (il::alive(s.object)) c->solid.emplace_back().set(s.object);
    cooling.push_back(std::move(c));
}

static bool clearOf(Object* owner, Object* vehicle, float room) {
    Object* box = il::alive(vehicle) ? il::get<Object*>(vehicle, "boundingBox", nullptr) : nullptr;
    Object *t = transformOf(box), *body = transformOf(owner);
    if (!t || !body) return true;
    V off = vec(body, "get_position") - vec(t, "get_position"), half = vec(box, "get_size") * 0.5f, scale = vec(t, "get_lossyScale"), middle = vec(box, "get_center");
    Q turn = quat(t, "get_rotation");
    float aside = use::dot(off, use::turn(turn, {1, 0, 0})) - middle.x * scale.x, along = use::dot(off, use::turn(turn, {0, 0, 1})) - middle.z * scale.z;
    return std::abs(aside) > std::abs(half.x * scale.x) + room || std::abs(along) > std::abs(half.z * scale.z) + room;
}

static void finish(Cooling& c) {
    bool on = true;
    for (auto& s : c.solid) {
        if (il::alive(s.object)) il::call(s.object, "set_enabled", {&on});
        s.set(nullptr);
    }
    c.owner.set(nullptr), c.vehicle.set(nullptr);
}

static void cool(float dt) {
    std::erase_if(cooling, [&](auto& c) {
        c->age += dt;
        bool gone = !il::alive(c->owner.object), inside = !gone && il::value(il::call(c->owner.object, "get_IsInVehicle"), false);
        if (!gone && inside) return false;
        if (!gone && c->age < 30 && (c->age < 0.5f || !clearOf(c->owner.object, c->vehicle.object, c->age < 6 ? 0.35f : 0.1f))) return false;
        finish(*c);
        return true;
    });
}

static void release(Rider& r) {
    bool on = true;
    if (il::alive(r.avatar.object)) {
        head(r, true);
        if (il::alive(r.root.object)) put(r.root.object, "set_localScale", r.size);
        if (r.npc && il::alive(r.root.object)) put(r.root.object, "set_localPosition", r.home), put(r.root.object, "set_localRotation", r.homeTurn);
        if (r.npc && il::alive(r.owner.object)) coolDown(r);
        else
            for (auto& c : r.solid)
                if (il::alive(c.object)) il::call(c.object, "set_enabled", {&on});
        if (il::alive(r.steps.object)) il::call(r.steps.object, "set_enabled", {&on});
        if (r.npc && il::alive(r.owner.object)) {
            bool seen = il::get<bool>(r.owner.object, "<isVisible>k__BackingField", true);
            il::call(il::call(r.avatar.object, "get_gameObject"), "SetActive", {&seen});
        } else if (il::alive(r.owner.object)) {
            bool riding = il::value(il::call(r.owner.object, "get_IsInVehicle"), false), seen = !riding;
            il::call(r.avatar.object, "SetVisible", {&seen});
            if (r.self && camera::mode() != camera::Mode::Shoulder) showSelf(r, false);
        }
    }
    drop(r);
}

static void soften(Rider& r) {
    il::Uncollected whole;
    bool off = false;
    for (Object* c : il::under(r.avatar.object, il::cls("UnityEngine", "Collider"))) {
        if (!il::alive(c) || !il::value(il::call(c, "get_enabled"), false)) continue;
        il::call(c, "set_enabled", {&off});
        r.solid.emplace_back().set(c);
    }
    Object* animation = il::get<Object*>(r.avatar.object, "Animation", nullptr);
    Object* steps = il::alive(animation) ? il::get<Object*>(animation, "_footstepDetector", nullptr) : nullptr;
    if (il::alive(steps) && il::value(il::call(steps, "get_enabled"), false)) r.steps.set(steps), il::call(steps, "set_enabled", {&off});
}

static void unhide(Rider& r) {
    bool on = true;
    if (r.npc) {
        Object* body = il::call(r.avatar.object, "get_gameObject");
        if (il::alive(body) && !il::value(il::call(body, "get_activeSelf"), true)) il::call(body, "SetActive", {&on});
    }
    if (!il::get<bool>(r.avatar.object, "_shouldBeVisible", true)) il::call(r.avatar.object, "SetVisible", {&on});
    if (r.self) {
        bool inside = camera::mode() == camera::Mode::Seat;
        showSelf(r, !inside || eyes);
        head(r, !inside || !eyes);
    }
}

static void seat(Object* owner, Object* vehicle, int index, bool npc, Object* me) {
    for (auto& r : riders)
        if (r->owner.object == owner && r->vehicle.object == vehicle && r->seat == index && il::alive(r->avatar.object)) return void(r->found = true);
    if (riders.size() >= most) return;
    Object* avatar = il::get<Object*>(owner, npc ? "<Avatar>k__BackingField" : "Avatar", nullptr);
    if (!il::alive(avatar)) return;
    for (auto& r : riders)
        if (r->avatar.object == avatar) return;
    auto made = std::make_unique<Rider>();
    Rider& r = *made;
    r.owner.set(owner), r.avatar.set(avatar), r.vehicle.set(vehicle), r.seat = index, r.npc = npc, r.self = owner == me;
    if (!learn(r)) return drop(r);
    r.size = vec(r.root.object, "get_localScale"), r.home = vec(r.root.object, "get_localPosition"), r.homeTurn = quat(r.root.object, "get_localRotation");
    for (auto& c : cooling)
        if (c->owner.object == owner) {
            for (auto& h : c->solid)
                if (il::alive(h.object)) r.solid.emplace_back().set(h.object);
            c->age = 99, c->owner.set(nullptr);
            for (auto& h : c->solid) h.set(nullptr);
            c->solid.clear();
        }
    unhide(r), soften(r);
    r.found = true;
    static bool told[2];
    if (!told[npc]) told[npc] = true, logf("cars: %s shown in %s, seat %d, %d colliders resting", npc ? "a person" : "a player", extra::codeOf(vehicle).c_str(), index, (int)r.solid.size());
    riders.push_back(std::move(made));
}

static Object* paintOf(Object* vehicle) {
    Object* colour = il::get<Object*>(vehicle, "Color", nullptr);
    auto entries = il::array(il::alive(colour) ? il::get<Object*>(colour, "BodyMeshes", nullptr) : nullptr);
    Object* renderer = !entries.empty() && entries[0] ? il::get<Object*>(entries[0], "Renderer", nullptr) : nullptr;
    size_t index = renderer ? (size_t)il::get<int>(entries[0], "MaterialIndex", 0) : 0;
    auto materials = il::array(il::alive(renderer) ? il::call(renderer, "get_sharedMaterials") : nullptr);
    return index < materials.size() && il::alive(materials[index]) ? materials[index] : nullptr;
}

static void furnish(Room& room) {
    if (skinOf(room.vehicle.object) || !room.cabin) return;
    Object *body = il::get<Object*>(room.vehicle.object, "vehicleModel", nullptr), *root = transformOf(room.vehicle.object), *paint = paintOf(room.vehicle.object);
    std::string file = "cabin/" + std::string(room.cabin->id) + ".mesh";
    if (!root || !paint || !il::alive(body) || !models::mesh(file) || !models::mesh("cabin/wheel.mesh")) return;
    int layer = il::value(il::call(body, "get_layer"), 0);
    std::vector<Object*> looks = {models::material(paint, "", 0.13f, 0.13f, 0.14f, 0, 0.35f), models::material(paint, "", 0.30f, 0.29f, 0.27f, 0, 0.15f), models::material(paint, "", 0.70f, 0.69f, 0.64f, 0, 0.5f)};
    for (Object* look : looks)
        if (!look) return;
    std::vector<Object*> few(looks.begin(), looks.begin() + std::clamp(models::submeshes("cabin/wheel.mesh"), 1, 3));
    room.inside.set(models::attach(root, "leet inside", models::mesh(file), looks, layer));
    room.wheel.set(models::attach(root, "leet inside wheel", models::mesh("cabin/wheel.mesh"), few, layer));
}

static void clear(Room& room) {
    for (auto* h : {&room.inside, &room.wheel}) {
        if (il::alive(h->object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {h->object}, "Object");
        h->set(nullptr);
    }
    room.vehicle.set(nullptr), room.folded = false;
}

static Room* roomOf(Object* vehicle) {
    for (auto& r : rooms)
        if (r->vehicle.object == vehicle) return r.get();
    return nullptr;
}

static void look(const Frame& f) {
    for (auto& r : riders) r->found = false;
    for (auto& r : rooms) r->used = false;
    Object* manager = enabled ? il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager")) : nullptr;
    for (Object* v : il::list(manager ? il::get<Object*>(manager, "AllVehicles", nullptr) : nullptr)) {
        if (!il::alive(v) || il::get<float>(v, "<LocalPlayerSquareDistance>k__BackingField", 1e9f) > nearby * nearby) continue;
        std::vector<Object*> seats = il::array(il::get<Object*>(v, "Seats", nullptr)), people = il::array(il::get<Object*>(v, "<OccupantNPCs>k__BackingField", nullptr));
        const seats::Cabin* cabin = seats::cabinLike(extra::codeOf(v));
        if (!cabin) continue;
        bool any = false;
        int count = std::min((int)seats.size(), (int)cabin->spots.size());
        for (int i = 0; i < count; i++) {
            Object* player = il::alive(seats[i]) ? il::get<Object*>(seats[i], "Occupant", nullptr) : nullptr;
            Object* npc = i < (int)people.size() ? people[i] : nullptr;
            if (il::alive(player)) seat(player, v, i, false, f.player), any = true;
            else if (il::alive(npc)) seat(npc, v, i, true, f.player), any = true;
        }
        if (!any) continue;
        Room* room = roomOf(v);
        if (!room) rooms.push_back(std::make_unique<Room>()), room = rooms.back().get(), room->vehicle.set(v), room->cabin = cabin, furnish(*room);
        bool changed = room->cabin != cabin;
        if (changed) clear(*room), room->vehicle.set(v), room->cabin = cabin, furnish(*room);
        room->used = true;
    }
    std::erase_if(riders, [](auto& r) { return r->found ? false : (release(*r), true); });
    std::erase_if(rooms, [](auto& r) { return r->used ? false : (clear(*r), true); });
}

static use::Place baseOf(Object* vehicle) {
    Object* t = transformOf(vehicle);
    use::Place base{vec(t, "get_position"), quat(t, "get_rotation")};
    if (const Skin* skin = skinOf(vehicle)) base.at = base.at + use::turn(base.facing, {0, raisedOf(*skin), 0});
    return base;
}

static void bend(Rider& r, const seats::Cabin& cabin, seats::Motion motion) {
    motion.settled = r.settled;
    seats::Sitting s = seats::ride(cabin, r.seat, motion);
    moves::Body b = moves::build(s.figure);
    use::Place base = baseOf(r.vehicle.object);
    put(r.root.object, "set_localScale", r.size * s.size);
    put(r.root.object, "set_position", base.at + use::turn(base.facing, s.at - V{0, 0.93f * s.size, 0}));
    put(r.root.object, "set_rotation", base.facing);
    put(r.bone[moves::Hips].object, "set_position", base.at + use::turn(base.facing, s.at));
    for (int i = 0; i < moves::BoneCount; i++) put(r.bone[i].object, "set_rotation", base.facing * b.turn[i]);
    static constexpr float share[3] = {0.42f, 0.36f, 0.22f};
    for (auto& hand : r.finger)
        for (int i = 0; i < 3; i++)
            if (hand[i].object) put(hand[i].object, "set_localRotation", use::around({1, 0, 0}, s.figure.curl * share[i]));
}

static void fold(Room& room, bool away) {
    if (away == room.folded) return;
    room.folded = away;
    bool on = !away;
    for (auto* h : {&room.inside, &room.wheel})
        if (il::alive(h->object)) il::call(h->object, "SetActive", {&on});
}

static void turnRoom(Room& room, float dt) {
    if (const Skin* skin = skinOf(room.vehicle.object)) return void(room.steer = steerOf(*skin));
    float wanted = il::get<float>(room.vehicle.object, "<CurrentSteerAngle>k__BackingField", 0.f) * seats::steering;
    room.steer = camera::toward(room.steer, wanted, 12, dt);
    Object* t = transformOf(room.wheel.object);
    if (t) put(t, "set_localPosition", room.cabin->rim.at), put(t, "set_localRotation", room.cabin->rim.facing(room.steer));
}

static void feel(Room& room, float dt) {
    if (dt <= 0.0001f) return;
    Object* v = room.vehicle.object;
    float speed = il::value(il::call(v, "get_Speed_Kmh"), 0.f) / 3.6f, gas = il::value(il::call(v, "get_currentThrottle"), 0.f);
    V ahead = use::turn(quat(transformOf(v), "get_rotation"), {0, 0, 1});
    float course = std::atan2(ahead.x, ahead.z);
    if (!room.known) room.known = true, room.last = speed, room.course = course;
    float pull = (speed - room.last) / dt, swing = std::remainder(course - room.course, 6.2831853f) / dt;
    room.last = speed, room.course = course;
    seats::Motion& m = room.motion;
    m.turned = room.steer;
    m.push = camera::toward(m.push, std::clamp(pull / 9, -1.f, 1.f), 5, dt);
    m.side = camera::toward(m.side, std::clamp(swing * speed / 9, -1.f, 1.f), 5, dt);
    bool stopping = gas * speed < -0.1f || pull < -4;
    m.gas = camera::toward(m.gas, stopping ? 0.f : std::min(1.f, std::fabs(gas)), 12, dt), m.brake = camera::toward(m.brake, stopping ? 1.f : 0.f, 12, dt);
    m.gear = camera::toward(m.gear, carsound::shifting(v), 16, dt);
}

static void tick(const Frame& f) {
    static DWORD looked;
    extra::install();
    extra::step(f);
    if (dirty.exchange(false)) save();
    bool due = GetTickCount() - looked > 200;
    for (auto& r : riders) due |= (r->npc && il::alive(r->owner.object) && !il::value(il::call(r->owner.object, "get_IsInVehicle"), true)) || !il::alive(r->avatar.object) || !il::alive(r->vehicle.object) || !il::alive(r->owner.object) || (r->self && !il::value(il::call(r->owner.object, "get_IsInVehicle"), true));
    if (due) looked = GetTickCount(), look(f);
    cool(f.dt);
    Object* mine = il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr);
    for (auto& room : rooms)
        if (il::alive(room->vehicle.object)) fold(*room, room->vehicle.object == mine && camera::mode() == camera::Mode::Seat), turnRoom(*room, f.dt), feel(*room, f.dt);
    for (auto& r : riders) {
        Room* room = roomOf(r->vehicle.object);
        if (!room || !room->cabin || !il::alive(r->vehicle.object) || !il::alive(r->bone[moves::Hips].object)) continue;
        unhide(*r);
        r->settled = std::min(1.f, r->settled + f.dt / 0.6f);
        bend(*r, *room->cabin, room->motion);
    }
}

static void menu() {
    extra::install();
    extra::share();
}

static void leave() {
    for (auto& r : riders) release(*r);
    for (auto& r : rooms) clear(*r);
    for (auto& c : cooling) finish(*c);
    riders.clear(), rooms.clear(), cooling.clear();
}

bool eye(Object* vehicle, int index, V& out) {
    const seats::Cabin* cabin = seats::cabinLike(extra::codeOf(vehicle));
    if (!cabin || index < 0 || index >= (int)cabin->spots.size()) return false;
    out = seats::eyeOf(*cabin, index);
    return true;
}

int seatOf(Object* player, Object* vehicle) {
    std::vector<Object*> seats = il::array(il::get<Object*>(vehicle, "Seats", nullptr));
    for (int i = 0; i < (int)seats.size(); i++)
        if (il::alive(seats[i]) && il::get<Object*>(seats[i], "Occupant", nullptr) == player) return i;
    return -1;
}

static void settings() {
    bool on = enabled;
    if (ui::gameTick("People visible in vehicles", on)) enabled = on, dirty = true;
    ui::hintText("You, friends, officers and drivers sit in their seats instead of vanishing.");
}
}

extern const Module carPeopleModule;
const Module carPeopleModule = {.name = "Seats", .load = cars::people::load, .menu = cars::people::menu, .tick = cars::people::tick, .leave = cars::people::leave, .settings = cars::people::settings};
