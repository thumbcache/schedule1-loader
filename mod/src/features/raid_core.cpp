#include "raid_core.hpp"
#include <algorithm>

namespace heist {
int Heist::standing() const { return (int)std::count_if(men.begin(), men.end(), [](const Man& m) { return m.up(); }); }
int Heist::bags() const { return (int)std::count_if(men.begin(), men.end(), [](const Man& m) { return m.bag; }); }

int crewSize(int strength, int rank, bool more) { return std::clamp(crewLeast + (strength >= 2) + (strength >= 3 || rank >= 4), crewLeast, 6) + (more ? 2 : 0); }

Crew crewFor(int wanted, int seats, int room) {
    Crew c;
    c.people = std::min({wanted, room, crewMost});
    if (c.people < 2) return {};
    if (seats < 2) return c;
    c.cars = std::min(carsMost, (c.people + seats - 1) / seats);
    c.people = std::min(c.people, c.cars * seats);
    return c;
}

Heist begin(const Crew& crew, float door, bool alarm) {
    Heist h;
    if (crew.people < 1) return h;
    h.phase = crew.cars ? Phase::Coming : Phase::Door, h.door = door, h.alarm = alarm;
    h.men.resize((size_t)crew.people), h.cars.resize((size_t)crew.cars);
    int filled[carsMost] = {}, carriers = 0, inside = 0;
    for (int i = 0; i < crew.people; i++) {
        Man& m = h.men[(size_t)i];
        if (i < crew.cars) m.role = Role::Driver, m.car = i;
        else if (inside++ == 1) m.role = Role::Watch;
        else m.role = carriers++ < bagsMost ? Role::Carrier : Role::Cover;
        if (m.car < 0 && crew.cars) m.car = crew.cars == 2 && filled[1] < filled[0] ? 1 : 0;
        if (m.car >= 0) m.seat = filled[m.car]++;
        else m.task = m.role == Role::Watch ? Task::Watch : Task::ToDoor;
    }
    return h;
}

static void set(Man& m, Task t) {
    if (m.task == t) return;
    m.task = t, m.clock = 0;
}
static bool afoot(const Man& m) { return m.up() && m.task != Task::RunOff && !m.seated; }

static void enter(Heist& h, Phase p) { h.phase = p, h.clock = 0; }

static bool drivable(const Heist& h, int car) {
    if (car < 0 || car >= (int)h.cars.size() || h.cars[(size_t)car].lost || h.cars[(size_t)car].away) return false;
    return std::any_of(h.men.begin(), h.men.end(), [&](const Man& m) { return m.role == Role::Driver && m.car == car && m.up() && m.task != Task::RunOff; });
}

static void reseat(Heist& h, Man& m) {
    if (drivable(h, m.car)) return;
    m.car = -1;
    if (m.seated) return;
    for (int c = 0; c < (int)h.cars.size(); c++) {
        if (!drivable(h, c)) continue;
        for (int s = 1; s < 8 && m.car < 0; s++) {
            bool known = false, used = false;
            for (auto& o : h.men)
                if (o.car == c && o.seat == s && &o != &m) known = true, used |= o.up();
            if (known && !used) m.car = c, m.seat = s;
        }
        if (m.car >= 0) return;
    }
}

static void leaveNow(Heist& h) {
    if (h.phase >= Phase::Leaving) return;
    enter(h, Phase::Leaving);
    for (auto& m : h.men) {
        if (!m.up() || m.task == Task::RunOff || m.seated) continue;
        m.safe = 0, set(m, Task::ToCar);
    }
}

void scatter(Heist& h) {
    if (!h.running()) return;
    for (auto& m : h.men)
        if (m.up()) set(m, Task::RunOff);
    for (auto& c : h.cars)
        if (!c.away) c.lost = true;
    if (h.phase != Phase::Fleeing) enter(h, Phase::Fleeing);
}

void lots(Heist& h, int count) { h.lots = std::clamp(count, 0, bagsMost); }
void nothing(Heist& h, int man) {
    if (man < 0 || man >= (int)h.men.size() || !h.men[(size_t)man].bag) return;
    h.men[(size_t)man].bag = false, h.taken--;
}

static void letGo(Heist& h, int i, What how, std::vector<Event>& out) {
    Man& m = h.men[(size_t)i];
    if (!m.bag) return;
    m.bag = false, h.taken--;
    if (how == What::Lose) h.lost++;
    out.push_back({how, i});
}

static void facts(Heist& h, const Eye& e, float dt, std::vector<Event>& out) {
    for (int i = 0; i < (int)h.men.size(); i++) {
        Man& m = h.men[(size_t)i];
        if (!m.up()) continue;
        Body b = i < (int)e.men.size() ? e.men[(size_t)i] : Body{.gone = true};
        m.seated = b.seated, m.clock += dt, m.safe = b.threatened ? 0 : m.safe + dt;
        if (b.down || b.gone) m.down = b.down, m.gone = !b.down, m.seated = false, letGo(h, i, What::Drop, out);
    }
    for (size_t c = 0; c < h.cars.size(); c++)
        if (!e.cars[c].alive && !h.cars[c].away) h.cars[c].lost = true;
}

static void coming(Heist& h, const Eye& e, float dt) {
    int parked = 0, lost = 0;
    for (int c = 0; c < (int)h.cars.size(); c++) {
        Car& car = h.cars[(size_t)c];
        const Wheels& w = e.cars[c];
        bool aboard = std::any_of(h.men.begin(), h.men.end(), [&](const Man& m) { return m.up() && m.car == c; });
        if (!w.alive || !drivable(h, c) || !aboard) car.lost = true;
        car.still = w.speed < 2 ? car.still + dt : 0;
        if (!car.parked && !car.lost) car.parked = (w.left < 5 && w.speed < 3) || (car.still > 6 && w.left < 45) || (car.still > 25 && w.left < 140) || (h.clock > driveTime && w.left < 80);
        parked += car.parked, lost += car.lost;
    }
    if (parked + lost == (int)h.cars.size()) {
        if (parked || std::any_of(e.cars, e.cars + h.cars.size(), [](const Wheels& w) { return w.left < 140; })) return enter(h, Phase::Arrived);
        return scatter(h);
    }
    if (h.clock < driveTime) return;
    bool unseen = true;
    for (int c = 0; c < (int)h.cars.size(); c++) unseen &= e.cars[c].hidden || !e.cars[c].alive;
    if (parked) for (auto& c : h.cars) c.lost |= !c.parked;
    else if (unseen) h.how = How::Never, enter(h, Phase::Over);
    else scatter(h);
}

static void arrived(Heist& h) {
    int turn = 0;
    bool all = true;
    for (auto& m : h.men) {
        if (!m.up() || (m.role == Role::Driver && !h.cars[(size_t)m.car].lost)) continue;
        if (h.clock > 0.8f * (float)turn++ && m.task == Task::Ride) set(m, Task::GetOut);
        all &= m.task == Task::GetOut && !m.seated;
    }
    if (!turn) return leaveNow(h);
    if (!all && h.clock < 12) return;
    enter(h, Phase::Door);
    for (auto& m : h.men)
        if (afoot(m) && m.task == Task::GetOut) set(m, m.role == Role::Watch ? Task::Watch : Task::ToDoor);
}

static void defend(Man& m, const Body& b) {
    if (m.role == Role::Driver && m.seated) return;
    if (m.task == Task::Fight) {
        if (m.safe > 2.5f) set(m, m.before);
        return;
    }
    bool busy = m.bag || m.task == Task::Grab || m.task == Task::GetIn || m.task == Task::GetOut || m.task == Task::Ride || m.task == Task::RunOff;
    if (b.threatened && !busy) m.before = m.task == Task::Breach ? Task::ToDoor : m.task, set(m, Task::Fight);
}

static void atDoor(Heist& h, const Eye& e, float dt, std::vector<Event>& out) {
    int hitting = 0, alive = 0;
    for (size_t i = 0; i < h.men.size(); i++) {
        Man& m = h.men[i];
        if (!afoot(m) || m.role == Role::Watch) continue;
        alive++;
        if (m.task == Task::ToDoor && e.men[i].arrived) set(m, Task::Breach);
        hitting += m.task == Task::Breach;
    }
    if (!alive || h.clock > h.door + 120) return leaveNow(h);
    if (!hitting) return;
    h.breach += dt;
    if (h.breach < h.door) return;
    out.push_back({What::Open, -1});
    enter(h, Phase::Inside);
    h.next = 0;
    for (auto& m : h.men)
        if (afoot(m) && m.role != Role::Watch) {
            Task then = m.role == Role::Carrier ? Task::ToRack : Task::Cover;
            m.lot = -1;
            if (m.task == Task::Fight) m.before = then;
            else set(m, then);
        }
}

static void inside(Heist& h, const Eye& e, std::vector<Event>& out) {
    if (h.lots < 0 && h.clock < 3) return;
    bool working = false;
    for (int i = 0; i < (int)h.men.size(); i++) {
        Man& m = h.men[(size_t)i];
        if (!afoot(m) || m.role != Role::Carrier || m.bag) continue;
        if (m.task == Task::Fight) {
            working |= h.clock < 60;
            continue;
        }
        if (m.task == Task::ToRack && m.lot < 0) {
            if (h.next >= h.lots || h.hurried) set(m, Task::Cover);
            else m.lot = h.next++, m.clock = 0;
        }
        if (m.task == Task::ToRack && e.men[(size_t)i].arrived) set(m, Task::Grab);
        if (m.task == Task::ToRack && m.clock > walkTime) set(m, Task::Cover);
        if (m.task == Task::Grab && m.clock >= grabTime) m.bag = true, h.taken++, out.push_back({What::Take, i}), set(m, Task::ToCar);
        working |= m.task == Task::ToRack || m.task == Task::Grab;
    }
    if (!working || h.clock > 110) leaveNow(h);
}

static void leaving(Heist& h, const Eye& e) {
    bool ready = true;
    for (size_t i = 0; i < h.men.size(); i++) {
        Man& m = h.men[i];
        if (!m.up() || m.task == Task::RunOff) continue;
        reseat(h, m);
        if (m.car < 0) {
            set(m, Task::RunOff);
            continue;
        }
        if (m.seated) {
            set(m, Task::Ride);
            continue;
        }
        ready = false;
        if (m.task == Task::Fight && m.before != Task::ToCar) m.before = Task::ToCar;
        if (m.task != Task::GetIn && m.task != Task::Fight) set(m, Task::ToCar);
        if (m.task == Task::ToCar && e.men[i].arrived) set(m, Task::GetIn);
        if (m.task == Task::GetIn && m.clock > 6) set(m, Task::RunOff);
    }
    if (!ready && h.clock < 40) return;
    for (auto& m : h.men)
        if (m.up() && !m.seated) set(m, Task::RunOff);
    enter(h, Phase::Fleeing);
    for (int c = 0; c < (int)h.cars.size(); c++) {
        Car& car = h.cars[(size_t)c];
        car.still = car.clock = 0;
        if (drivable(h, c)) car.going = true;
        else car.lost = true;
    }
}

static void carGone(Heist& h, const Eye& e, int c, float dt, std::vector<Event>& out) {
    Car& car = h.cars[(size_t)c];
    const Wheels& w = e.cars[c];
    if (!car.going || car.away) return;
    car.clock += dt, car.still = w.speed < 2 ? car.still + dt : 0;
    bool chased = w.watcher < 40, stopped = !w.alive || !drivable(h, c) || (car.clock > 5 && car.still > (chased ? 5.f : 20.f));
    if (stopped) {
        car.going = false, car.lost = true;
        for (int i = 0; i < (int)h.men.size(); i++) {
            Man& m = h.men[(size_t)i];
            if (!m.up() || m.car != c || m.task == Task::RunOff) continue;
            if (chased) letGo(h, i, What::Drop, out);
            set(m, Task::RunOff);
        }
        return;
    }
    bool clear = w.hidden && w.watcher > 100;
    if (!clear && car.clock < 180) return;
    bool lose = clear || w.watcher > 60;
    car.away = clear, car.going = clear, car.lost = !clear;
    for (int i = 0; i < (int)h.men.size(); i++) {
        Man& m = h.men[(size_t)i];
        if (!m.up() || m.car != c || m.task == Task::RunOff) continue;
        letGo(h, i, lose ? What::Lose : What::Drop, out);
        if (clear) m.gone = true, set(m, Task::Gone);
        else set(m, Task::RunOff);
    }
}

static void fleeing(Heist& h, const Eye& e, float dt, std::vector<Event>& out) {
    for (int c = 0; c < (int)h.cars.size(); c++) carGone(h, e, c, dt, out);
    bool left = std::any_of(h.cars.begin(), h.cars.end(), [](const Car& c) { return c.going && !c.away; });
    for (int i = 0; i < (int)h.men.size(); i++) {
        Man& m = h.men[(size_t)i];
        if (!m.up() || m.task != Task::RunOff || !m.bag) continue;
        if (m.clock > 8 && e.men[(size_t)i].hidden) letGo(h, i, What::Lose, out);
        else if (m.clock > 90) letGo(h, i, What::Drop, out);
        else left = true;
    }
    if (!left) h.how = h.lost ? How::Escaped : How::Beaten, enter(h, Phase::Over);
}

static void finishEmpty(Heist& h) { h.how = h.lost ? How::Escaped : How::Beaten, enter(h, Phase::Over); }

std::vector<Event> step(Heist& h, const Eye& e, float dt) {
    std::vector<Event> out;
    if (!h.running() || dt <= 0) return out;
    h.clock += dt, h.total += dt;
    facts(h, e, dt, out);
    if (!h.standing()) return finishEmpty(h), out;
    if (e.men.size() < h.men.size()) return out;
    if (h.total > longest) {
        for (int i = 0; i < (int)h.men.size(); i++) letGo(h, i, What::Drop, out);
        scatter(h);
        return finishEmpty(h), out;
    }
    int out0 = (int)h.men.size() - h.standing();
    if (!h.broken && h.phase < Phase::Fleeing && out0 * 2 >= (int)h.men.size()) {
        h.broken = true, out.push_back({What::Broken, -1});
        if (h.phase == Phase::Coming) scatter(h);
        else leaveNow(h);
    }
    if (h.phase == Phase::Door || h.phase == Phase::Inside) {
        h.sinceDoor += dt;
        if (h.alarm && !h.hurried && h.sinceDoor > h.door + policeTime) h.hurried = true, out.push_back({What::Hurry, -1});
    }
    bool cover = h.phase == Phase::Leaving && !h.broken;
    if (h.phase == Phase::Door || h.phase == Phase::Inside || cover)
        for (size_t i = 0; i < h.men.size(); i++)
            if (afoot(h.men[i]) && (!cover || h.men[i].role == Role::Cover || h.men[i].role == Role::Watch || h.men[i].task == Task::Fight)) defend(h.men[i], e.men[i]);
    switch (h.phase) {
        case Phase::Coming: coming(h, e, dt); break;
        case Phase::Arrived: arrived(h); break;
        case Phase::Door: atDoor(h, e, dt, out); break;
        case Phase::Inside: inside(h, e, out); break;
        case Phase::Leaving: leaving(h, e); break;
        case Phase::Fleeing: fleeing(h, e, dt, out); break;
        default: break;
    }
    return out;
}

const char* lineOf(Phase phase) {
    switch (phase) {
        case Phase::Coming: return "On their way";
        case Phase::Arrived: return "They are here";
        case Phase::Door: return "Breaking the door";
        case Phase::Inside: return "They are inside";
        case Phase::Leaving: return "Heading for the car";
        case Phase::Fleeing: return "Getting away";
        default: return "";
    }
}
}
