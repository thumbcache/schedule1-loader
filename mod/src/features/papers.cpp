#include "il2cpp.hpp"
#include "models.hpp"
#include "module.hpp"

namespace papers {
static Class* engine(const char* name) { return il::cls("UnityEngine", name); }
static Object* part(Object* screen, const char* path) {
    Object* t = il::alive(screen) ? il::call(screen, "get_transform") : nullptr;
    Object* found = t ? il::call(t, "Find", {il::str(path)}, "String") : nullptr;
    return il::alive(found) ? il::call(found, "GetComponent", {il::typeOf(il::cls("UnityEngine.UI", "Image"))}, "Type") : nullptr;
}

static bool cover(Object* image, const char* file) {
    Object* sprite = il::alive(image) ? models::sprite(file) : nullptr;
    if (!sprite) return false;
    int simple = 0;
    bool keep = false;
    float white[4] = {1, 1, 1, 1};
    il::call(image, "set_sprite", {sprite});
    il::call(image, "set_type", {&simple});
    il::call(image, "set_preserveAspect", {&keep});
    il::call(image, "set_color", {white});
    return true;
}

static void hide(Object* image) {
    bool off = false;
    if (il::alive(image)) il::call(image, "set_enabled", {&off});
}

static void* dressed[2];
static float wait;

static void tick(const Frame& f) {
    if ((wait -= f.dt) > 0) return;
    wait = 1;
    Object *bill = il::singleton(il::cls("ScheduleOne.UI", "HospitalBillScreen")), *letter = il::singleton(il::cls("ScheduleOne.UI", "ArrestNoticeScreen"));
    if (il::alive(bill) && dressed[0] != il::nativePtr(bill)) {
        dressed[0] = il::nativePtr(bill);
        logf("papers: hospital bill %s", cover(part(bill, "Container/Bill"), "papers/bill.ltex") ? "ok" : "stays as it was");
    }
    if (il::alive(letter) && dressed[1] != il::nativePtr(letter)) {
        dressed[1] = il::nativePtr(letter);
        bool ok = cover(part(letter, "Bill"), "papers/letter.ltex");
        if (ok)
            for (const char* old : {"Bill/Outline", "Bill/Title", "Bill/Crimes", "Bill/Penalty"}) hide(part(letter, old));
        logf("papers: police letter %s", ok ? "ok" : "stays as it was");
    }
}

static void leave() { dressed[0] = dressed[1] = nullptr, wait = 0; }
}

extern const Module papersModule;
const Module papersModule{.name = "Papers", .tick = papers::tick, .leave = papers::leave};
