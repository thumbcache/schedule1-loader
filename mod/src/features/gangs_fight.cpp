#include "gangs_fight.hpp"

namespace gangs {
static Act start(Fight& f) {
    f.stage = Stage::Fighting, f.clock = f.away = 0;
    return Act::Attack;
}

static Act over(Fight& f, Act how) {
    f.stage = Stage::Over;
    return how;
}

static Act fighting(Fight& f, const Eye& e, float dt) {
    f.clock += dt;
    f.away = e.closest > fleeAt ? f.away + dt : 0;
    if (e.total && !e.standing) return over(f, Act::Won);
    if (e.down) return over(f, Act::Lost);
    if (f.away > fleeTime || f.clock > longest) return over(f, Act::Left);
    return Act::None;
}

static Act standing(Fight& f, const Eye& e) {
    if (f.rest > 0 || e.busy || e.down) return Act::None;
    if (e.closest > (f.scene == Scene::Corner ? warnAt : meetAt)) return Act::None;
    f.stage = Stage::Warned, f.clock = f.scene == Scene::Corner ? warnTime : 3, f.away = 0;
    f.warnings++;
    return Act::Warn;
}

static Act warned(Fight& f, const Eye& e, float heat, float dt) {
    if (!e.busy) f.clock -= dt;
    if (f.scene == Scene::Corner && e.closest > leaveAt) {
        if ((f.away += dt) > 2) f.stage = Stage::Standing, f.rest = 45;
        return Act::None;
    }
    f.away = 0;
    if (f.clock > 0 || e.busy || e.down) return Act::None;
    if (f.scene != Scene::Corner || heat >= hostileHeat) return start(f);
    f.stage = Stage::Standing, f.rest = 90;
    return Act::Angry;
}

Act step(Fight& f, const Eye& e, float heat, float dt) {
    if (f.stage == Stage::Over || !e.total) return Act::None;
    if (f.stage == Stage::Fighting) return fighting(f, e, dt);
    if (!e.standing) return over(f, Act::Won);
    if (e.hurt || f.scene == Scene::Raid) return start(f);
    if (f.rest > 0) f.rest -= dt;
    return f.stage == Stage::Warned ? warned(f, e, heat, dt) : standing(f, e);
}
}
