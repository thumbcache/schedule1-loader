#include "npcs_internal.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace npcs {
namespace fs = std::filesystem;
static std::map<std::string, Memory> memories;
static fs::path memoryFile;
static bool changed;
static float written;

int today() {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    return time ? il::value(il::call(time, "get_ElapsedDays"), 0) : 0;
}

Memory& memoryOf(const Named& n) { return memories[n.id]; }
void remember() { changed = true; }

static std::string worldName() {
    Object* loader = il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager"));
    std::string folder = loader ? il::text(il::call(loader, "get_LoadedGameFolderPath")) : "";
    if (folder.empty()) return "";
    uint32_t hash = 2166136261u;
    for (unsigned char c : folder) hash = (hash ^ c) * 16777619u;
    std::string tail;
    for (size_t i = folder.find_last_of("\\/") + 1; i < folder.size() && tail.size() < 40; i++)
        if (isalnum((unsigned char)folder[i]) || folder[i] == '_') tail += folder[i];
    char end[16];
    snprintf(end, sizeof end, "-%08x", hash);
    return tail + end;
}

static void sane(Memory& m) {
    int day = today();
    m.talks = std::clamp(m.talks, 0, 100000), m.bought = std::clamp(m.bought, 0, 100000);
    if (m.lastTalk > day) m.lastTalk = -1;
    if (m.lastBuy > day) m.lastBuy = -1;
    if (m.awayUntil > day + 3) m.awayUntil = -1;
}

static bool readMemories() {
    std::string world = worldName();
    if (world.empty()) return false;
    std::error_code e;
    fs::create_directories(fs::path(gameDir()) / L"leet-people", e);
    memoryFile = fs::path(gameDir()) / L"leet-people" / (world + ".txt");
    std::ifstream f(memoryFile);
    for (std::string line; std::getline(f, line);) {
        std::istringstream row(line);
        std::string id;
        Memory m;
        if (!(row >> id >> m.talks >> m.bought >> m.lastTalk >> m.lastBuy >> m.awayUntil)) continue;
        for (auto& n : cast())
            if (id == n.id) sane(m), memories[id] = m;
    }
    logf("npcs: %d of %d named people already know you", (int)memories.size(), (int)cast().size());
    return true;
}

static void writeMemories() {
    if (!changed || memoryFile.empty()) return;
    changed = false, written = now;
    fs::path part = memoryFile;
    part += L".tmp";
    {
        std::ofstream f(part, std::ios::trunc);
        for (auto& [id, m] : memories) f << id << ' ' << m.talks << ' ' << m.bought << ' ' << m.lastTalk << ' ' << m.lastBuy << ' ' << m.awayUntil << '\n';
        if (!f.good()) return logf("npcs: could not write what people remember");
    }
    if (!MoveFileExW(part.c_str(), memoryFile.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) logf("npcs: could not replace what people remember");
}

void forgetNamed() {
    writeMemories();
    memories.clear(), memoryFile.clear();
    changed = false;
}

static const Stop& stopNow(const Named& n) {
    int minutes = clockNow(), time = minutes / 60 * 100 + minutes % 60;
    const Stop* found = &n.day.back();
    for (auto& s : n.day)
        if (s.from <= time) found = &s;
    return *found;
}

static Person* outAlready(int index) {
    for (auto& p : everybody())
        if (p->named == index && !p->dropped) return p.get();
    return nullptr;
}

static std::string greetingFor(const Named& n, const Memory& m) {
    if (!m.talks) return n.first;
    int hour = clockNow() / 60;
    if (wetness() > 0.4f && roll() < 0.5f) return n.rain;
    if ((hour >= 22 || hour < 5) && roll() < 0.6f) return n.night;
    if (m.talks >= 5 && roll() < 0.35f) return n.friendly;
    return n.hello[size_t(roll() * n.hello.size())];
}

static void known(Person& p) {
    p.asked = now;
    Memory& m = memoryOf(cast()[p.named]);
    if (m.lastTalk == today()) return;
    m.talks++, m.lastTalk = today();
    remember();
}

static std::vector<Choice> choicesOf(Person& p) {
    const Named& n = cast()[p.named];
    std::vector<Choice> out;
    Id id = p.id;
    for (size_t i = 0; i < n.topics.size() && out.size() < 2; i++) {
        if (p.told >> i & 1) continue;
        out.push_back({n.topics[i].ask, [id, i] {
            Person* who = find(id);
            if (!who) return;
            known(*who), who->told |= 1 << i;
            answer(*who, cast()[who->named].topics[i].answer);
        }});
    }
    if (n.buys) out.push_back({"Looking for anything?", [id] {
        if (Person* who = find(id)) known(*who), askToBuy(id);
    }});
    out.push_back({"See you around.", [id] {
        if (Person* who = find(id)) known(*who);
    }});
    return out;
}

void answer(Person& p, const std::string& line) { p.asked = now, talk(p.id, line, choicesOf(p)); }

static void welcome(Person& p) {
    const Named& n = cast()[p.named];
    p.asked = 0;
    talk(p.id, greetingFor(n, memoryOf(n)), choicesOf(p));
}

static bool talking(Person& p) { return il::value(il::call(il::call(p.npc.object, "get_DialogueHandler"), "get_IsDialogueInProgress"), false); }

static bool bringOut(int index, const Stop& stop) {
    int door = doorNear(stop.at, 0, 45);
    float away = 0;
    if (door < 0) return false;
    nearestPlayer(doors()[door].at, &away);
    if (away < 22) return false;
    const Named& n = cast()[index];
    Spec spec;
    spec.name = n.name, spec.place = doors()[door].at, spec.look = n.look, spec.sex = n.sex, spec.seed = 7001 + index;
    Person& p = add(spec, false);
    p.order = Order::Routine, p.named = index, p.life.door = door;
    return true;
}

void namedTick(bool wanted, int room) {
    static float next;
    if (now < next && next - now < 5) return;
    next = now + 1.5f;
    if (memoryFile.empty() && !readMemories()) return;
    if (now - written > 10) writeMemories();
    for (int i = 0; wanted && room > 0 && i < (int)cast().size(); i++) {
        const Named& n = cast()[i];
        const Stop& stop = stopNow(n);
        if (stop.what == Do::Inside || today() < memoryOf(n).awayUntil || outAlready(i)) continue;
        float away = 0;
        nearestPlayer(stop.at, &away);
        if (away < 100 && bringOut(i, stop)) return;
    }
    int extra = wanted ? -room : (int)cast().size();
    for (auto& p : everybody()) {
        float away = 0;
        if (extra <= 0) return;
        if (p->named >= 0 && p->ready && !p->dropped) nearestPlayer(spot(p->npc.object), &away);
        if (away > 45) drop(*p), extra--;
    }
}

void namedFell(Person& p, bool dead) {
    if (p.named < 0) return;
    memoryOf(cast()[p.named]).awayUntil = today() + (dead ? 3 : 1);
    remember();
}

static void head(Person& p, const Stop& stop) {
    if (p.life.stage == Stage::Acting) stopActing(p);
    if (p.life.stage == Stage::Sitting) standUp(p);
    p.stop = &stop, p.life.tries = 0, p.life.bench = -1;
    p.goal = stop.at;
    if (stop.what == Do::Sit && (p.life.bench = benchNear(stop.at, 20)) >= 0) p.goal = benches()[p.life.bench].at;
    else if (stop.what == Do::Inside && (p.life.door = doorNear(stop.at, 0, 6)) >= 0) p.goal = doors()[p.life.door].at;
    else if (stop.what != Do::Inside) p.goal = stop.at + Vec3{roll() * 5 - 2.5f, 0, roll() * 5 - 2.5f};
    goTo(p, p.goal);
    p.life.stage = Stage::Walking, p.life.until = now + 240;
}

static void settle(Person& p) {
    static const char* names[] = {"", "", "Idle", "Phone", "Smoking", "Idle"};
    const Stop& stop = *p.stop;
    if (stop.what == Do::Inside) {
        if (p.life.door < 0 || !enterDoor(p, doors()[p.life.door])) return drop(p);
        p.life.stage = Stage::Inside, p.life.until = now + 4;
        return;
    }
    if (p.life.bench >= 0 && !taken(benches()[p.life.bench])) {
        sitOn(p, benches()[p.life.bench]);
        p.life.stage = Stage::Sitting, p.life.until = now + 90 + roll() * 200;
        return;
    }
    float turn = roll() * 6.28f;
    bool item = stop.what == Do::Phone || stop.what == Do::Smoke;
    bool ok = startAct(p, names[(int)stop.what], spot(p.npc.object), {std::sin(turn), 0, std::cos(turn)}, item ? 0 : -1);
    p.life.stage = ok ? Stage::Acting : Stage::Plan, p.life.until = now + 40 + roll() * 60;
}

static void walkOn(Person& p, const Stop& stop) {
    if (flat(spot(p.npc.object), p.goal) < 2) return settle(p);
    if (moving(p)) return;
    if (++p.life.tries > 5 || now > p.life.until) return p.stop = nullptr, plan(p, 8);
    if (p.life.tries == 3) p.goal = stop.at;
    goTo(p, p.goal);
}

static bool strayed(Person& p) {
    float away = 0;
    nearestPlayer(p.life.stage == Stage::Inside ? doors()[p.life.door].at : spot(p.npc.object), &away);
    return away > 140;
}

void liveNamed(Person& p) {
    Street& s = p.life;
    const Stop& stop = stopNow(cast()[p.named]);
    if (strayed(p)) return drop(p);
    if (!p.greeted) p.greeted = true, welcome(p);
    if (s.stage == Stage::Plan && s.until == 0) {
        s.stage = enterDoor(p, doors()[s.door]) ? Stage::Inside : Stage::Plan;
        s.until = now + 1 + roll() * 4;
        return;
    }
    if (reacting(p) || talking(p)) {
        if (s.stage == Stage::Acting && !talking(p)) stopActing(p);
        if (s.stage == Stage::Sitting && !talking(p)) standUp(p);
        if (s.stage == Stage::Acting || s.stage == Stage::Sitting) return;
        p.stop = nullptr;
        return plan(p, 2);
    }
    if (p.asked && now - p.asked > 4) welcome(p);
    if (s.stage == Stage::Inside) {
        if (now < s.until) return;
        if (p.stop == &stop && stop.what == Do::Inside) return drop(p);
        exitDoor(p), p.stop = nullptr;
        return plan(p, 0.6f);
    }
    if (stop.what == Do::Stroll) return p.stop = &stop, liveStreet(p);
    if (p.stop != &stop) return head(p, stop);
    if (s.stage == Stage::Walking) return walkOn(p, stop);
    if (now < s.until) return;
    if (s.stage == Stage::Acting) stopActing(p);
    if (s.stage == Stage::Sitting) standUp(p);
    head(p, stop);
}
}
