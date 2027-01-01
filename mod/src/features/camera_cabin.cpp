#include "camera_cabin.hpp"
#include "camera_cast.hpp"
#include "car_people.hpp"
#include "cars.hpp"
#include "models.hpp"

namespace camera::cabin {
struct Seat { const char* id; V eye; };
static const Seat seats[] = {
    {"shitbox", {-0.383f, 0.645f, -0.03f}}, {"cheetah", {-0.37f, 0.545f, -0.22f}}, {"hounddog", {-0.383f, 0.615f, 0}},
    {"veeper", {-0.45f, 1.21f, 1.13f}}, {"bruiser", {-0.40f, 0.81f, -0.17f}}, {"dinkler", {-0.45f, 1.03f, 0.52f}}, {"hotbox", {-0.42f, 1.08f, 0.08f}},
    {"leet_apex", {-0.36f, 0.27f, 0.18f}}, {"leet_vintage", {-0.33f, 0.75f, -0.20f}}, {"leet_coupe", {0, 0.31f, 0.33f}}, {"leet_muscle", {-0.38f, 0.50f, -0.10f}}, {"leet_tourer", {-0.38f, 0.45f, -0.10f}},
    {"leet_trail", {-0.37f, 0.74f, 0.09f}}, {"leet_hauler", {-0.407f, 0.83f, 0.30f}},
    {"leet_hyper", {-0.36f, 0.188f, -0.279f}}, {"leet_racer", {-0.36f, 0.272f, -0.477f}}, {"leet_grand", {-0.36f, 0.3f, -0.594f}}, {"leet_tuner", {-0.36f, 0.348f, -0.522f}},
    {"leet_pipit", {-0.33f, 0.51f, -0.179f}}, {"leet_saloon", {-0.36f, 0.438f, -0.195f}}, {"leet_castle", {-0.39f, 0.53f, -0.07f}}, {"leet_compact", {-0.305f, 0.395f, 0.058f}},
};

struct Car {
    il::Held vehicle, base, room, wheel, paint;
    std::vector<il::Held> hidden;
    V eye, rim;
    const cars::seats::Cabin* plan = nullptr;
    float steer = 0;
    bool in = false;
};
static Car car;

static const Seat* seatOf(const std::string& id) {
    for (auto& s : seats)
        if (id == s.id) return &s;
    for (auto& s : seats)
        if (id.find(s.id) != std::string::npos) return &s;
    return nullptr;
}

static Object* mySeat(Object* player, Object* vehicle, Object*& driver) {
    Object* mine = nullptr;
    driver = nullptr;
    for (Object* seat : il::array(il::get<Object*>(vehicle, "Seats", nullptr))) {
        if (!il::alive(seat)) continue;
        if (il::get<bool>(seat, "isDriverSeat", false)) driver = seat;
        if (il::get<Object*>(seat, "Occupant", nullptr) == player) mine = seat;
    }
    return mine ? mine : driver;
}

static V within(Object* root, Object* seat) {
    Object* t = transformOf(seat);
    return t ? use::turn(use::inverse(quat(root, "get_rotation")), vec(t, "get_position") - vec(root, "get_position")) : V{};
}

static V eyeFor(const Seat* known, V mine, V driver) {
    if (!known) return mine + V{0, 0.62f, -0.1f};
    if (use::length(mine - driver) < 0.1f) return known->eye;
    float side = std::max(std::abs(known->eye.x), 0.36f), back = mine.z - driver.z;
    return {mine.x < 0 ? -side : side, known->eye.y, known->eye.z + (known->eye.x == 0 ? -0.5f : 0) + back};
}

static Object* paintOf(Object* vehicle) {
    Object* colour = il::get<Object*>(vehicle, "Color", nullptr);
    auto entries = il::array(il::alive(colour) ? il::get<Object*>(colour, "BodyMeshes", nullptr) : nullptr);
    Object* renderer = !entries.empty() && entries[0] ? il::get<Object*>(entries[0], "Renderer", nullptr) : nullptr;
    size_t index = renderer ? (size_t)il::get<int>(entries[0], "MaterialIndex", 0) : 0;
    auto materials = il::array(il::alive(renderer) ? il::call(renderer, "get_sharedMaterials") : nullptr);
    return index < materials.size() && il::alive(materials[index]) ? materials[index] : nullptr;
}

static void hideBody(Object* model) {
    Class* type = il::cls("UnityEngine", "MeshRenderer");
    bool off = true;
    for (int i = 0, n = il::value(il::call(model, "get_childCount"), 0); i < n; i++) {
        Object* child = il::call(model, "GetChild", {&i});
        if (!il::alive(child) || il::text(il::call(child, "get_name")).find("Wheel") == 0) continue;
        Object* renderer = il::call(child, "GetComponent", {il::typeOf(type)}, "Type");
        if (!il::alive(renderer) || il::value(il::call(renderer, "get_forceRenderingOff"), false)) continue;
        car.hidden.emplace_back().set(renderer);
        il::call(renderer, "set_forceRenderingOff", {&off});
    }
}

static Object* build(Object* root, const std::string& file, const std::vector<Object*>& materials, int layer) {
    Object* mesh = models::mesh(file);
    return mesh ? models::attach(root, "leet cabin", mesh, materials, layer) : nullptr;
}

static bool furnish(Object* vehicle, Object* root, const Seat& seat) {
    Object *paint = paintOf(vehicle), *body = il::get<Object*>(vehicle, "vehicleModel", nullptr), *model = transformOf(body);
    if (!paint || !model) return false;
    std::string file = "cabin/" + std::string(seat.id) + ".mesh";
    std::vector<Object*> looks = {models::material(paint, "", 0.13f, 0.13f, 0.14f, 0, 0.35f), models::material(paint, "", 0.30f, 0.29f, 0.27f, 0, 0.15f), models::material(paint, "", 0.70f, 0.69f, 0.64f, 0, 0.5f)};
    for (Object* look : looks)
        if (!look) return false;
    int parts = models::submeshes(file), layer = il::value(il::call(body, "get_layer"), 0);
    if (parts < 3) return false;
    Object* rim = build(root, "cabin/wheel.mesh", {looks.begin(), looks.begin() + std::clamp(models::submeshes("cabin/wheel.mesh"), 1, 3)}, layer);
    if (parts == 4) looks.push_back(paint);
    Object* room = build(root, file, looks, layer);
    car.wheel.set(rim), car.room.set(room);
    if (room && parts == 4) hideBody(model);
    return room != nullptr;
}

bool enter(Object* player, Object* vehicle) {
    if (car.in && car.vehicle.object == vehicle && il::alive(vehicle)) return true;
    leave();
    Object* root = transformOf(vehicle);
    if (!root) return false;
    std::string style = cars::styleOf(vehicle), code = il::text(il::get<Object*>(vehicle, "vehicleCode", nullptr));
    const Seat* seat = seatOf(style.empty() ? code : style);
    Object* driver = nullptr;
    Object* mine = mySeat(player, vehicle, driver);
    car.eye = eyeFor(seat, within(root, mine), within(root, driver));
    car.rim = (seat ? seat->eye : car.eye) + V{0, -0.29f, 0.47f};
    car.plan = cars::seats::cabinLike(style.empty() ? code : style);
    if (V at; cars::people::eye(vehicle, std::max(cars::people::seatOf(player, vehicle), 0), at)) car.eye = at;
    if (car.plan) car.rim = car.plan->rim.at;
    car.vehicle.set(vehicle), car.base.set(root);
    bool furnished = true;
    if (style.empty()) furnished = seat && furnish(vehicle, root, *seat);
    else if (Object* model = transformOf(il::get<Object*>(vehicle, "vehicleModel", nullptr)))
        if (Object* shell = il::call(model, "Find", {il::str("leet body")}, "String"); il::alive(shell)) car.base.set(shell);
    car.in = true;
    logf("camera: seat in %s %s, eye %.2f %.2f %.2f, cabin %s", code.c_str(), style.c_str(), car.eye.x, car.eye.y, car.eye.z, furnished ? "ok" : "missing");
    return true;
}

static void destroy(il::Held& held) {
    if (il::alive(held.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {held.object}, "Object");
    held.set(nullptr);
}

void leave() {
    bool off = false;
    for (auto& r : car.hidden) {
        if (il::alive(r.object)) il::call(r.object, "set_forceRenderingOff", {&off});
        r.set(nullptr);
    }
    destroy(car.room), destroy(car.wheel);
    car.vehicle.set(nullptr), car.base.set(nullptr);
    car = {};
}

bool inside() { return car.in && il::alive(car.vehicle.object) && il::alive(car.base.object); }

bool eye(use::Place& out) {
    if (!inside()) return false;
    use::Place base{vec(car.base.object, "get_position"), quat(car.base.object, "get_rotation")};
    out = base * use::Place{car.eye, {}};
    return true;
}

void follow(float dt) {
    Object* t = inside() ? transformOf(car.wheel.object) : nullptr;
    if (!t) return;
    float wanted = il::get<float>(car.vehicle.object, "<CurrentSteerAngle>k__BackingField", 0) * 4.5f;
    car.steer = toward(car.steer, wanted, 12, dt);
    Q facing = car.plan ? car.plan->rim.facing(car.steer) : use::euler({22, 0, 0}) * use::euler({0, 0, -car.steer});
    put(t, "set_localPosition", car.rim), put(t, "set_localRotation", facing);
}

float speed() { return inside() ? il::get<float>(car.vehicle.object, "<Speed_Kmh>k__BackingField", 0) : 0; }
}
