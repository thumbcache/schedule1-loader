#include "insides_core.hpp"
#include "frame.hpp"
#include "sight_core.hpp"
#include "module.hpp"
#include "il2cpp.hpp"
#include <algorithm>
#include <cstring>

namespace sight {
static size_t done;
static int added;
static il::Held runtime;
static Grid* grid;
static float wait;

static void* data(Object* array, size_t& count) {
    count = array ? *(size_t*)((char*)array + 0x18) : 0;
    return array ? (char*)array + 0x20 : nullptr;
}

template <class T> static bool copy(Object* owner, const char* field, std::vector<T>& out) {
    size_t count;
    void* from = data(il::get<Object*>(owner, field, nullptr), count);
    if (!from || !count || count > 400000) return false;
    out.resize(count);
    memcpy((void*)out.data(), from, count * sizeof(T));
    return true;
}

static void forget() {
    delete grid;
    grid = nullptr, done = 0, added = 0, wait = 0;
    runtime.set(nullptr);
}

static bool begin() {
    Object* found = nullptr;
    for (Object* o : frame::findAll(il::cls("ScheduleOne.OcclusionCulling", "OcclusionCullingRuntime"))) if (il::alive(o)) found = o;
    Object *cells = il::get<Object*>(found, "grid", nullptr), *groups = il::get<Object*>(found, "clusters", nullptr), *table = il::get<Object*>(found, "visibility", nullptr);
    if (!cells || !groups || !table) return false;
    auto g = new Grid;
    g->origin = il::get<Point>(cells, "origin", {}), g->size = il::get<float>(cells, "cellSize", 0), g->wide = il::get<int>(cells, "columnsX", 0);
    g->words = il::get<int>(table, "<WordsPerCell>k__BackingField", 0);
    size_t count;
    data(il::get<Object*>(table, "bits", nullptr), count);
    if (!copy(cells, "cells", g->cells) || !copy(groups, "clusters", g->clusters) || g->size <= 0 || g->wide < 1 || count != g->cells.size() * g->words) {
        logf("sight: the game's table looks different, left alone");
        delete g;
        done = insides::rooms().size();
        return false;
    }
    grid = g;
    runtime.set(found);
    return true;
}

static void tick(const Frame& f) {
    if (!il::alive(f.player) || done >= insides::rooms().size()) return;
    if (!grid) {
        if ((wait -= f.dt) > 0) return;
        wait = 2;
        if (!begin()) return;
    }
    Object* table = il::alive(runtime.object) ? il::get<Object*>(runtime.object, "visibility", nullptr) : nullptr;
    size_t count;
    auto bits = (uint64_t*)data(il::get<Object*>(table, "bits", nullptr), count);
    if (!bits || count != grid->cells.size() * grid->words) return forget();
    auto& r = insides::rooms()[done++];
    places::Spot c = places::toWorld(r.place, r.span.at);
    added += widen(*grid, {{c.x, c.y, c.z}, {r.span.size.x, r.span.size.y, r.span.size.z}, r.place.yaw}, bits);
    if (done < insides::rooms().size()) return;
    logf("sight: %d buildings can be looked through, %d entries added for %d places", (int)done, added, (int)grid->cells.size());
    delete grid;
    grid = nullptr;
}
}

extern const Module sightModule;
const Module sightModule{.name = "Sight", .tick = sight::tick, .leave = sight::forget};
