#include "frame.hpp"
#include "garden_core.hpp"
#include "module.hpp"
#include "places_build.hpp"
#include <filesystem>
#include <fstream>

namespace garden {
static auto& hidden = *new std::vector<il::Held>;
static auto& built = *new places::Built;
static float wait;
static bool done;

static const Plan& plan() {
    static const Plan p = [] {
        Plan made;
        std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"garden" / L"garden.txt");
        if (!in || !parse(in, made)) logf("garden: the plan could not be read"), made = {};
        return made;
    }();
    return p;
}

static void tick(const Frame& f) {
    if (done || !il::alive(f.player) || (wait += f.dt) < 3) return;
    wait = 0;
    static int tries;
    if (!places::tend(plan(), built) && ++tries < 15) return;
    tries = 0, done = true;
    bool off = false;
    for (auto& path : plan().hide) {
        Object* o = il::callStatic(il::cls("UnityEngine", "GameObject"), "Find", {il::str(path)});
        if (il::alive(o)) il::call(o, "SetActive", {&off}), hidden.emplace_back().set(o);
    }
    logf("garden: %d of %d shrubs hidden", (int)hidden.size(), (int)plan().hide.size());
}

static void leave() {
    bool on = true;
    for (auto& h : hidden)
        if (il::alive(h.object)) il::call(h.object, "SetActive", {&on});
    hidden.clear(), places::untend(built);
    wait = 0, done = false;
}
}

extern const Module gardenModule;
const Module gardenModule{.name = "Garden", .tick = garden::tick, .leave = garden::leave};
