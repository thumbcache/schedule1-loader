#include "jobs.hpp"
#include "npcs.hpp"
#include <utility>

namespace jobs {
struct Hunted { npcs::Id id = 0; int job = 0; bool down = false, dead = false, gone = false; DWORD since = 0; };
static Hunted target;

static Vec3 vec(Point p) { return {p.x, p.y, p.z}; }
bool peopleReady() { return npcs::ready(); }

static void ended(npcs::Id id, npcs::End how) {
    if (target.id != id) return;
    target.dead = how == npcs::End::Killed, target.down = how == npcs::End::KnockedOut, target.gone = how == npcs::End::Removed;
    logf("bounty: the target is %s", target.dead ? "dead" : target.down ? "knocked out" : "gone");
}

bool prepareQuarry(Job& job) {
    if (job.kind != Kind::Hunt || job.vehicle >= 0) return true;
    clearQuarry();
    const Runaway& r = runaways[job.car];
    npcs::Spec spec;
    spec.name = r.name, spec.place = vec(places[job.from].at), spec.yaw = places[job.from].yaw;
    spec.look = npcs::Look::Street, spec.sex = r.man ? npcs::Sex::Male : npcs::Sex::Female, spec.seed = 7100u + job.car;
    target.id = npcs::spawn(spec), target.job = job.id;
    logf("bounty: target %d %s", job.car, target.id ? "ok" : "failed");
    if (!target.id) return false;
    npcs::whenOver(target.id, [id = target.id](npcs::End how) { ended(id, how); });
    npcs::talk(target.id, "I don't know you. Keep walking.");
    job.vehicle = (int)target.id;
    return true;
}

static void run(const Job& job) {
    if (job.stage != CatchThem || GetTickCount() - target.since < 5000) return;
    if (!std::exchange(target.since, GetTickCount())) npcs::silence(target.id), npcs::say(target.id, "Oh no. Not today!");
    npcs::flee(target.id);
}

Quarry quarryNow(const Job& job) {
    Quarry q;
    if (!target.id || job.kind != Kind::Hunt || target.job != job.id) return q;
    bool over = target.down || target.dead || target.gone;
    q.known = over || npcs::object(target.id), q.down = target.down, q.dead = target.dead;
    q.gone = target.gone || (!over && !npcs::exists(target.id));
    if (q.gone) q.known = true;
    if (!q.known || over) return q;
    Vec3 at = npcs::placeOf(target.id);
    q.at = {at.x, at.y, at.z};
    run(job);
    return q;
}

void releaseQuarry(bool caught) {
    Hunted old = std::exchange(target, {});
    if (!old.id || old.down || old.dead || old.gone) return;
    npcs::silence(old.id);
    if (caught) npcs::say(old.id, "All right! All right, you got me.");
    npcs::leave(old.id);
}

void clearQuarry() { target = {}; }
}
