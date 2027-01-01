#include "jobs_board.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace jobs {
static constexpr float offerLife = 600, betweenOffers = 150, restAfter = 240, reachStage = 600;
static constexpr int wrecked = 70;

float flat(Point a, Point b) { return std::hypot(a.x - b.x, a.z - b.z); }
bool within(Point a, Point b, float radius) { return flat(a, b) <= radius && std::fabs(a.y - b.y) < 5; }
int stagesOf(Kind kind) { return kind == Kind::Delivery || kind == Kind::Hunt ? 2 : 3; }

static int rounded(float v) { return (int)std::lround(v / 5) * 5; }
static const std::vector<Place>& starts(Kind k) { return k == Kind::Repo ? spots : places; }
static const std::vector<Place>& ends(Kind k) { return k == Kind::Repo ? yards : places; }

static bool chooseRoute(Offer& o, const Dice& dice) {
    if (o.kind == Kind::Race) return o.from = o.to = dice((int)tracks.size()), true;
    for (int i = 0; i < 60; i++) {
        o.from = dice((int)starts(o.kind).size()), o.to = dice((int)ends(o.kind).size());
        float d = flat(starts(o.kind)[o.from].at, ends(o.kind)[o.to].at);
        if (d > 90 && d < 320) return true;
    }
    return false;
}

static void price(Offer& o, int rank) {
    float base = 0, extra = 0, d = flat(starts(o.kind)[o.from].at, ends(o.kind)[o.to].at) * 1.4f;
    if (o.kind == Kind::Delivery) base = 40 + d * 0.35f, extra = 0.3f, o.quick = int(d / 4.5f) + 30, o.limit = o.quick * 5 / 2, o.xp = 12;
    if (o.kind == Kind::Repo) base = 190.f + cars[o.car].pay, o.limit = 720, o.xp = 25;
    if (o.kind == Kind::Race) {
        float length = tracks[o.from].length;
        base = 110 + length * 0.2f, extra = 0.4f, o.quick = int(length / 14) + 5, o.limit = int(length / 10.5f) + 12, o.xp = 20;
    }
    if (o.kind == Kind::Hunt) base = 170 + d * 0.2f, o.limit = 180, o.xp = 30;
    float grown = base * (1 + 0.15f * std::clamp(rank, 0, 10));
    o.pay = rounded(grown), o.bonus = rounded(grown * extra);
}

static bool wanted(const Board& b, Kind k) {
    if (b.rest[(int)k] > 0) return false;
    for (auto& o : b.offers)
        if (o.kind == k) return false;
    return true;
}

static void offer(Board& b, const World& w, const Dice& dice) {
    std::vector<Kind> open;
    for (int k = 0; k < kinds; k++)
        if (wanted(b, (Kind)k) && (k != (int)Kind::Race || w.ownsCar) && (k != (int)Kind::Hunt || w.people)) open.push_back((Kind)k);
    if (open.empty()) return;
    Offer o;
    o.kind = open[dice((int)open.size())];
    int cap = 0;
    while (cap < (int)cars.size() && cars[cap].rank <= w.rank) cap++;
    o.car = o.kind == Kind::Hunt ? dice((int)runaways.size()) : dice(std::max(1, cap));
    if (!chooseRoute(o, dice)) return;
    price(o, w.rank);
    o.id = b.next++;
    b.offers.push_back(o);
    b.wait = betweenOffers;
}

int payNow(const Job& j) {
    float pay = (float)j.pay;
    if (j.kind == Kind::Repo || j.kind == Kind::Hunt) pay *= 1 - j.damage / 100.f;
    return rounded(pay) + (j.quick && j.spent <= j.quick ? j.bonus : 0);
}

bool fresh(const Result& r, int& settled) {
    bool news = settled >= 0 && r.id > settled;
    settled = r.id;
    return news;
}

void finish(Board& b, Why why, int shares) {
    Job& j = b.job;
    if (!b.active()) return;
    int k = (int)j.kind;
    bool won = why == Why::Done;
    shares = std::clamp(shares, 1, 8);
    b.last = {j.id, j.kind, why, 0, 0, (int)std::lround(j.spent)};
    if (won) {
        b.last.pay = rounded(payNow(j) * (1 + 0.25f * (shares - 1)) / shares), b.last.xp = j.xp;
        b.done[k]++;
        b.best.resize(tracks.size());
        int& best = b.best[j.kind == Kind::Race ? j.from : 0];
        if (j.kind == Kind::Race && (!best || b.last.time < best)) best = b.last.time;
    } else if (why != Why::Cancelled) b.missed[k]++;
    b.rest[k] = restAfter;
    j = {};
}

static void stage(Job& j, int next, float left) { j.stage = next, j.left = left; }

static const Runner* reach(const World& w, Point at, float radius, bool inCar) {
    for (auto& r : w.runners)
        if (r.inCar == inCar && within(r.at, at, radius)) return &r;
    return nullptr;
}

static void delivery(Board& b, const World& w) {
    Job& j = b.job;
    if (!reach(w, goal(j), 2.5f, false)) return;
    if (j.stage == Collect) stage(j, Deliver, (float)j.limit), j.spent = 0;
    else finish(b, Why::Done, w.shares);
}

static void repo(Board& b, const World& w) {
    Job& j = b.job;
    if (j.vehicle < 0 || !w.car.known) return;
    if (!w.car.alive) return finish(b, Why::Lost);
    if (j.damage >= wrecked) return finish(b, Why::Wrecked);
    bool home = within(w.car.at, yards[j.to].at, 11);
    j.full = home && w.car.loaded;
    if (j.stage == FindCar && w.car.occupied) j.stage = BringCar;
    else if (j.stage == BringCar && home) j.stage = LeaveCar;
    else if (j.stage == LeaveCar && !home) j.stage = BringCar;
    else if (j.stage == LeaveCar && !w.car.occupied && !j.full) finish(b, Why::Done, w.shares);
}

static void race(Board& b, const World& w) {
    Job& j = b.job;
    const auto& marks = tracks[j.from].marks;
    if (j.stage == ToLine) {
        const Runner* r = reach(w, marks[0], 9, true);
        if (r) j.runner = r->who, stage(j, Countdown, 3);
        return;
    }
    const Runner* mine = nullptr;
    for (auto& r : w.runners)
        if (r.who == j.runner && r.inCar) mine = &r;
    if (j.stage == Countdown) {
        if (!mine || !within(mine->at, marks[0], 13)) stage(j, ToLine, reachStage);
        else if (j.left <= 0) stage(j, Running, (float)j.limit), j.step = 1, j.spent = 0;
        return;
    }
    if (!mine || !within(mine->at, marks[j.step], 11)) return;
    if (++j.step >= (int)marks.size()) finish(b, Why::Done, w.shares);
}

static void hunt(Board& b, const World& w, float dt) {
    Job& j = b.job;
    if (j.vehicle < 0 || !w.quarry.known) return;
    if (w.quarry.dead) return j.damage = 50, finish(b, Why::Done, w.shares);
    if (w.quarry.down) return finish(b, Why::Done, w.shares);
    if (w.quarry.gone) return finish(b, Why::Lost);
    if (flat(j.trail, w.quarry.at) > 15) j.trail = w.quarry.at;
    if (j.stage == FindThem) {
        if (reach(w, w.quarry.at, 7, false)) stage(j, CatchThem, (float)j.limit);
        return;
    }
    j.grip = reach(w, w.quarry.at, 2.4f, false) ? j.grip + dt : std::max(0.f, j.grip - dt);
    if (j.grip >= 1.2f) finish(b, Why::Done, w.shares);
}

static void work(Board& b, const World& w, float dt) {
    Job& j = b.job;
    j.left -= dt, j.spent += dt;
    int id = j.id;
    if (j.kind == Kind::Delivery) delivery(b, w);
    if (j.kind == Kind::Repo) repo(b, w);
    if (j.kind == Kind::Race) race(b, w);
    if (j.kind == Kind::Hunt) hunt(b, w, dt);
    if (b.job.id == id && b.job.left <= 0 && !(j.kind == Kind::Race && j.stage == Countdown)) finish(b, Why::Late);
}

void advance(Board& b, const World& w, float dt, const Dice& dice) {
    for (float& r : b.rest) r = std::max(0.f, r - dt);
    for (auto& o : b.offers) o.age += dt;
    std::erase_if(b.offers, [](const Offer& o) { return o.age > offerLife; });
    if (b.active()) return work(b, w, dt);
    if ((b.wait -= dt) > 0) return;
    b.wait = 15;
    offer(b, w, dice);
}

bool take(Board& b, int id, uint64_t who) {
    auto it = std::find_if(b.offers.begin(), b.offers.end(), [&](const Offer& o) { return o.id == id; });
    if (b.active() || it == b.offers.end()) return false;
    b.job = {};
    (Offer&)b.job = *it;
    b.job.runner = who;
    b.job.trail = b.job.kind == Kind::Hunt ? places[b.job.from].at : Point{};
    b.job.left = b.job.kind == Kind::Repo ? (float)b.job.limit : reachStage;
    b.offers.erase(it);
    return true;
}

void skip(Board& b, int id) {
    for (auto& o : b.offers)
        if (o.id == id) b.rest[(int)o.kind] = restAfter;
    std::erase_if(b.offers, [&](const Offer& o) { return o.id == id; });
}

void hurt(Board& b, int amount) {
    if (b.active() && b.job.kind == Kind::Repo && b.job.stage != FindCar) b.job.damage = std::min(100, b.job.damage + std::clamp(amount, 0, 40));
}

Point goal(const Job& j) {
    if (j.kind == Kind::Race) return tracks[j.from].marks[j.stage == Running ? j.step : 0];
    if (j.kind == Kind::Hunt) return j.trail;
    return j.stage == 0 ? starts(j.kind)[j.from].at : ends(j.kind)[j.to].at;
}

std::string clock(float seconds) {
    int s = std::max(0, (int)std::ceil(seconds));
    char out[24];
    snprintf(out, sizeof out, "%d:%02d", s / 60, s % 60);
    return out;
}

static std::string cash(int v) { return "$" + std::to_string(v); }

std::string about(const Offer& o) {
    if (o.kind == Kind::Race) return tracks[o.from].name + std::string(", under ") + clock((float)o.limit);
    if (o.kind == Kind::Hunt) return std::string(runaways[o.car].name) + ", last seen " + places[o.from].name;
    if (o.kind == Kind::Repo) return std::string(cars[o.car].name) + " " + spots[o.from].name + ", to " + yards[o.to].name;
    std::string text = places[o.from].name + std::string(", then ") + places[o.to].name;
    text[0] = (char)toupper(text[0]);
    return text;
}

std::string offerText(const Offer& o) {
    if (o.kind == Kind::Delivery) {
        std::string ends = " It pays " + cash(o.pay) + ", and " + cash(o.bonus) + " more if you get there in " + clock((float)o.quick) + ".";
        return std::string("I have a parcel ") + places[o.from].name + ". Someone is waiting for it " + places[o.to].name + "." + ends;
    }
    if (o.kind == Kind::Repo)
        return std::string("A customer stopped paying for a ") + cars[o.car].name + ". It is parked " + spots[o.from].name + ". Bring it to " + yards[o.to].name + " for " + cash(o.pay) + ". Every dent comes off your pay.";
    if (o.kind == Kind::Hunt) return std::string(runaways[o.car].name) + " " + runaways[o.car].deed + " and was last seen " + places[o.from].name + ". Run them down and hold on to them. " + cash(o.pay) + " alive, half of it otherwise.";
    return std::string(tracks[o.from].name) + " tonight. Beat " + clock((float)o.limit) + " and you get " + cash(o.pay) + ". Beat " + clock((float)o.quick) + " and I add " + cash(o.bonus) + ". Bring a car.";
}

std::string resultText(const Result& r) {
    static const char* won[] = {"They have it. Thanks, your money is there.", "The car is back. Good work, you are paid.", "Clean run. Here is your cut.", "That is the one. Your money is there."};
    if (r.why == Why::Done) return won[(int)r.kind];
    if (r.why == Why::Late) return r.kind == Kind::Race ? "Too slow this time. Try me again later." : "Too late. I had to send someone else.";
    if (r.why == Why::Lost && r.kind == Kind::Hunt) return "They slipped away for good. No money for that.";
    if (r.why == Why::Lost) return "The car is gone. There is nothing left to bring back.";
    if (r.why == Why::Wrecked) return "That car is scrap now. I cannot pay you for it.";
    if (r.why == Why::GaveUp) return "All right. I will find someone else.";
    return "Forget it, that one fell through. It was not your fault.";
}

std::string entryText(const Job& j, int stage) {
    if (j.kind == Kind::Delivery) return stage == Collect ? std::string("Collect the parcel ") + places[j.from].name : std::string("Take the parcel to the customer ") + places[j.to].name;
    if (j.kind == Kind::Repo) {
        if (stage == FindCar) return std::string("Find the ") + cars[j.car].name + " " + spots[j.from].name;
        if (stage == BringCar) return std::string("Drive the ") + cars[j.car].name + " to " + yards[j.to].name + (j.damage ? " (" + std::to_string(j.damage) + "% damage)" : "");
        return j.full ? "Empty the trunk" : "Leave the car here";
    }
    if (j.kind == Kind::Hunt) return stage == FindThem ? std::string("Find ") + runaways[j.car].name + " " + places[j.from].name : std::string("Catch ") + runaways[j.car].name;
    if (stage == ToLine) return "Drive to the starting line";
    if (stage == Countdown) return "Wait for the start" + (j.stage == Countdown ? ": " + std::to_string(std::max(1, (int)std::ceil(j.left))) : std::string());
    int last = (int)tracks[j.from].marks.size() - 1;
    return "Checkpoint " + std::to_string(std::clamp(j.step, 1, last)) + " of " + std::to_string(last);
}

static void put(std::ostringstream& s, const Offer& o) { s << ' ' << o.id << ' ' << (int)o.kind << ' ' << o.from << ' ' << o.to << ' ' << o.car << ' ' << o.pay << ' ' << o.bonus << ' ' << o.xp << ' ' << o.limit << ' ' << o.quick; }

std::string pack(const Board& b, bool still) {
    std::ostringstream s;
    const Job& j = b.job;
    s << "2 " << b.offers.size();
    for (auto& o : b.offers) put(s, o);
    s << ' ' << b.active();
    if (b.active()) {
        put(s, j);
        s << ' ' << j.stage << ' ' << j.step << ' ' << j.damage << ' ' << j.vehicle << ' ' << j.full << ' ' << (still ? 0 : (int)j.left) << ' ' << (still ? 0 : (int)j.spent) << ' ' << j.runner << ' ' << (int)j.trail.x << ' ' << (int)j.trail.y << ' ' << (int)j.trail.z;
    }
    s << ' ' << b.last.id << ' ' << (int)b.last.kind << ' ' << (int)b.last.why << ' ' << b.last.pay << ' ' << b.last.xp << ' ' << b.last.time;
    for (int k = 0; k < kinds; k++) s << ' ' << b.done[k] << ' ' << b.missed[k];
    for (size_t i = 0; i < tracks.size(); i++) s << ' ' << (i < b.best.size() ? b.best[i] : 0);
    return s.str();
}

static bool number(std::istringstream& s, int& out, int lo, int hi) { return s >> out && out >= lo && out <= hi; }

static bool readOffer(std::istringstream& s, Offer& o) {
    int kind;
    if (!number(s, o.id, 1, 1 << 30) || !number(s, kind, 0, kinds - 1)) return false;
    o.kind = (Kind)kind;
    int from = o.kind == Kind::Race ? (int)tracks.size() : (int)starts(o.kind).size(), to = o.kind == Kind::Race ? from : (int)ends(o.kind).size();
    return number(s, o.from, 0, from - 1) && number(s, o.to, 0, to - 1) && number(s, o.car, 0, (int)cars.size() - 1) && number(s, o.pay, 0, 5000) &&
           number(s, o.bonus, 0, 5000) && number(s, o.xp, 0, 200) && number(s, o.limit, 0, 7200) && number(s, o.quick, 0, 7200);
}

static bool readJob(std::istringstream& s, Job& j) {
    int full, left, spent, x, y, z;
    if (!readOffer(s, j) || !number(s, j.stage, 0, stagesOf(j.kind) - 1)) return false;
    int steps = j.kind == Kind::Race ? (int)tracks[j.from].marks.size() - 1 : 0;
    if (!number(s, j.step, 0, steps) || !number(s, j.damage, 0, 100) || !number(s, j.vehicle, -1, 1 << 30) || !number(s, full, 0, 1)) return false;
    if (!number(s, left, -10, 7200) || !number(s, spent, 0, 100000) || !(s >> j.runner)) return false;
    if (!number(s, x, -5000, 5000) || !number(s, y, -5000, 5000) || !number(s, z, -5000, 5000)) return false;
    j.trail = {(float)x, (float)y, (float)z};
    j.full = full, j.left = (float)left, j.spent = (float)spent;
    return true;
}

bool unpack(const std::string& text, Board& out) {
    if (text.size() > 2000) return false;
    std::istringstream s(text);
    Board b;
    int version, count, active, kind, why;
    if (!number(s, version, 2, 2) || !number(s, count, 0, kinds)) return false;
    b.offers.resize(count);
    for (auto& o : b.offers)
        if (!readOffer(s, o)) return false;
    if (!number(s, active, 0, 1) || (active && !readJob(s, b.job))) return false;
    if (!number(s, b.last.id, 0, 1 << 30) || !number(s, kind, 0, kinds - 1) || !number(s, why, 0, (int)Why::Cancelled)) return false;
    if (!number(s, b.last.pay, 0, 5000) || !number(s, b.last.xp, 0, 200) || !number(s, b.last.time, 0, 100000)) return false;
    b.last.kind = (Kind)kind, b.last.why = (Why)why;
    for (int k = 0; k < kinds; k++)
        if (!number(s, b.done[k], 0, 1 << 30) || !number(s, b.missed[k], 0, 1 << 30)) return false;
    b.best.resize(tracks.size());
    for (int& t : b.best)
        if (!number(s, t, 0, 100000)) return false;
    out = std::move(b);
    return true;
}

std::string record(const Board& b) {
    std::ostringstream s;
    s << "next " << b.next << '\n';
    for (int k = 0; k < kinds; k++) s << "kind " << k << ' ' << b.done[k] << ' ' << b.missed[k] << ' ' << (int)b.rest[k] << '\n';
    for (size_t i = 0; i < b.best.size(); i++) s << "best " << i << ' ' << b.best[i] << '\n';
    return s.str();
}

void readRecord(const std::string& text, Board& b) {
    std::istringstream all(text);
    b.best.assign(tracks.size(), 0);
    for (std::string line; std::getline(all, line);) {
        std::istringstream s(line);
        std::string word;
        int i, done, missed, rest;
        s >> word;
        if (word == "next" && number(s, i, 1, 1 << 29)) b.next = i;
        if (word == "kind" && number(s, i, 0, kinds - 1) && number(s, done, 0, 1 << 29) && number(s, missed, 0, 1 << 29) && number(s, rest, 0, 3600)) b.done[i] = done, b.missed[i] = missed, b.rest[i] = (float)rest;
        if (word == "best" && number(s, i, 0, (int)tracks.size() - 1) && number(s, done, 0, 100000)) b.best[i] = done;
    }
}
}
