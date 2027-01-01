#include "jobs.hpp"
#include "il2cpp.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <utility>

namespace jobs {
namespace fs = std::filesystem;
Options options;

static std::mutex lock;
static View& shared = *new View;
static Mark& mark = *new Mark;
static std::vector<std::string>& actions = *new std::vector<std::string>;
static std::atomic<bool> open{false}, openable{false}, dirty{false};

static Board& board = *new Board;
static fs::path worldFile;
static std::string written;
static bool inWorld, hosting, known, demoOnly;
static int settled = -1;

static fs::path optionFile() { return fs::path(gameDir()) / L"leet-jobs.ini"; }

static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        int v = std::atoi(line.c_str() + eq + 1);
        if (key == "enabled") options.enabled = v != 0;
        if (key == "friends") options.friends = v != 0;
        if (key == "key" && v > 6 && v < 256) options.key = v;
    }
}

static void save() {
    std::ofstream f(optionFile());
    f << "enabled=" << options.enabled << "\nfriends=" << options.friends << "\nkey=" << options.key << '\n';
}

static int dice(int n) {
    static std::mt19937 rng(std::random_device{}());
    return n > 0 ? int(rng() % n) : 0;
}

static std::string safeName(const std::string& path) {
    uint32_t hash = 2166136261u;
    for (unsigned char c : path) hash = (hash ^ c) * 16777619u;
    std::string tail;
    for (size_t i = path.find_last_of("\\/") + 1; i < path.size() && tail.size() < 40; i++)
        if (isalnum((unsigned char)path[i]) || path[i] == '_') tail += path[i];
    char out[16];
    snprintf(out, sizeof out, "-%08x", hash);
    return tail + out;
}

static bool readWorld() {
    Object* loader = il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager"));
    if (!loader || !il::value(il::call(loader, "get_IsGameLoaded"), false)) return false;
    std::string folder = il::text(il::call(loader, "get_LoadedGameFolderPath"));
    if (folder.empty()) return false;
    std::error_code e;
    fs::create_directories(fs::path(gameDir()) / L"leet-jobs", e);
    worldFile = fs::path(gameDir()) / L"leet-jobs" / (safeName(folder) + ".txt");
    std::ifstream f(worldFile);
    std::stringstream text;
    text << f.rdbuf();
    readRecord(text.str(), board);
    logf("jobs: record from %s", worldFile.filename().string().c_str());
    return true;
}

static void writeWorld() {
    std::string mark = std::to_string(board.next);
    for (int k = 0; k < kinds; k++) mark += " " + std::to_string(board.done[k]) + " " + std::to_string(board.missed[k]);
    if (worldFile.empty() || mark == written) return;
    written = mark;
    fs::path part = worldFile;
    part += L".tmp";
    std::ofstream f(part, std::ios::trunc);
    f << record(board);
    f.close();
    if (f.fail() || !MoveFileExW(part.c_str(), worldFile.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) logf("jobs: could not write the record");
}

static void perform(const std::string& line, uint64_t who) {
    std::istringstream s(line);
    std::string verb;
    int n = 0;
    s >> verb >> n;
    if (verb == "take" && take(board, n, who)) logf("jobs: job %d taken", n);
    if (verb == "skip") skip(board, n);
    if (verb == "quit" && board.job.id == n) finish(board, Why::GaveUp);
    if (verb == "hurt") hurt(board, n);
}

static void send(const std::string& line) {
    if (hosting) perform(line, me());
    else request(line);
}

static void drain() {
    std::vector<std::string> now;
    {
        std::lock_guard g(lock);
        now.swap(actions);
    }
    for (std::string line; answered(line);) now.push_back(line);
    for (auto& line : now) send(line);
}

static void notify(const Result& r) {
    Object* manager = il::singleton(il::cls("ScheduleOne.UI", "NotificationsManager"));
    std::string title = kindNames[(int)r.kind] + std::string(r.why == Why::Done ? " done" : " failed");
    std::string line = r.pay ? "+$" + std::to_string(r.pay) : contacts[(int)r.kind].name;
    float time = 5;
    bool sound = true;
    Object* phone = il::singleton(il::cls("ScheduleOne.UI.Phone.Messages", "MessagesApp"));
    Object* icon = phone ? il::get<Object*>(phone, "AppIcon", nullptr) : nullptr;
    il::call(manager, "SendNotification", {il::str(title), il::str(line), icon, &time, &sound});
}

static void settle() {
    const Result& r = board.last;
    if (!fresh(r, settled)) return;
    bool won = r.why == Why::Done;
    endQuest(won);
    retireCar();
    releaseQuarry(won);
    tell(r.kind, resultText(r));
    notify(r);
    if (won) game::addCash((float)r.pay);
    if (won && hosting) game::addXp(r.xp);
    logf("jobs: job %d over, %s, pay %d", r.id, won ? "done" : "not done", r.pay);
}

static void hear() {
    static DWORD last;
    if (GetTickCount() - last < 250) return;
    last = GetTickCount();
    for (auto& [who, line] : requests())
        if (options.friends || line.rfind("hurt", 0) == 0) perform(line, who);
}

static void hostTick(const Frame& f, float dt) {
    if (worldFile.empty()) {
        static DWORD tried;
        if (GetTickCount() - tried < 1000) return;
        tried = GetTickCount();
        if (!readWorld()) return;
        known = true;
    }
    hear();
    if (!options.enabled) {
        board.offers.clear();
        if (board.active()) finish(board, Why::Cancelled);
    } else {
        if (board.active() && (!prepareCar(board.job) || !prepareQuarry(board.job))) finish(board, Why::Cancelled);
        advance(board, lookAround(f, board.job), std::min(dt, 0.25f), dice);
    }
    tidyCars();
    writeWorld();
    publish(board);
}

static void guestTick(float dt) {
    static DWORD asked;
    if (board.active()) board.job.left -= dt, board.job.spent += dt;
    if (GetTickCount() - asked < 250) return;
    asked = GetTickCount();
    if (receive(board)) known = true;
}

static void aim(const Frame& f) {
    const Job& job = board.job;
    Mark m;
    if (job.id && job.kind == Kind::Race) {
        m = project(f, goal(job));
        m.text = job.stage == ToLine ? "Start" : std::to_string(job.stage == Countdown ? std::max(1, (int)job.left + 1) : job.step);
    }
    std::lock_guard g(lock);
    mark = m;
}

static void show() {
    settle();
    const Job& job = board.job;
    showQuest(job);
    showOffers(board);
    Point at = goal(job);
    showParcel(job.id && job.kind == Kind::Delivery && job.stage == Collect ? &at : nullptr);
    std::lock_guard g(lock);
    shared = {board, hosting, known};
}

static void enter(const Frame& f) {
    board = {};
    worldFile.clear(), written.clear();
    settled = -1, known = false;
    hosting = f.host, inWorld = true;
}

static void leave() {
    inWorld = open = openable = false;
    clearQuest(), clearPhone(), clearWorld(), clearQuarry(), clearShare();
    std::lock_guard g(lock);
    actions.clear();
    shared = {}, mark = {};
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!f.player || !inWorld) return;
    if (f.host != hosting) enter(f);
    bool typing = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true);
    openable = !open && !typing && !f.covered && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0;
    if (il::value(il::callStatic(il::cls("UnityEngine", "Time"), "get_timeScale"), 1.f) == 0) return;
    if (int hit = known ? impact(f, board.job) : 0) send("hurt " + std::to_string(hit));
    aim(f);
    static float gathered;
    if ((gathered += f.dt) < 0.05f) return;
    float dt = std::exchange(gathered, 0.f);
    if (hosting) hostTick(f, dt);
    else guestTick(dt);
    if (!known) return;
    drain();
    show();
}

void act(const std::string& line) {
    std::lock_guard g(lock);
    actions.push_back(line);
}

static bool covers() { return open; }
void close() { open = false; }
static bool pressed(int vk) {
    if (vk != options.key || !(openable || demoOnly) || open) return false;
    open = true;
    return true;
}

static void draw() {
    static float shown;
    shown += ((open ? 1.f : 0.f) - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!open && shown < 0.01f) shown = 0;
    View v;
    Mark m;
    {
        std::lock_guard g(lock);
        v = shared, m = mark;
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    if (m.shown && !open) raceMark(m);
    if (shown > 0) list(v, shown);
}

static void settings() {
    int key = options.key;
    bool on = options.enabled, all = options.friends;
    optionRows();
    if (key != options.key || on != options.enabled || all != options.friends) dirty = true;
}

static void demo() {
    static bool begun;
    static World& w = *new World;
    char text[16] = "";
    if (!begun) {
        begun = true;
        GetEnvironmentVariableA("LEET_JOBS", text, sizeof text);
        demoOnly = *text;
        w.ownsCar = w.people = true, w.rank = 3, w.runners = {{1, {0, 90, 0}, false}};
        board.done[0] = 14, board.done[1] = 5, board.done[2] = 8, board.missed[1] = 2, board.missed[2] = 3, board.best = {31, 38, 0};
        int seed = 0;
        for (int i = 0; i < 300 && board.offers.size() < 3; i++) advance(board, w, 15, [&](int n) { return (seed += 7) % std::max(1, n); });
        std::string way = text;
        open = demoOnly && way != "race";
        for (auto offers = board.offers; auto& o : offers)
            if ((way == "race" && o.kind == Kind::Race) || (way == "repo" && o.kind == Kind::Repo)) take(board, o.id, 1);
        if (way == "repo" && board.active()) board.job.stage = BringCar, board.job.damage = 12;
    }
    if (!demoOnly) return;
    std::vector<std::string> now;
    {
        std::lock_guard g(lock);
        now.swap(actions);
    }
    for (auto& line : now) perform(line, 1);
    if (board.active()) advance(board, w, ImGui::GetCurrentContext() ? 0.016f : 0, dice);
    std::lock_guard g(lock);
    shared = {board, true, true};
    mark = {};
    if (board.active() && board.job.kind == Kind::Race) mark = {true, 0.56f, 0.42f, 46, "Start"};
}
}

extern const Module jobsModule;
const Module jobsModule = {.name = "Jobs", .load = jobs::load, .save = jobs::save, .enter = jobs::enter, .tick = jobs::tick, .leave = jobs::leave, .draw = jobs::draw, .settings = jobs::settings, .covers = jobs::covers, .close = jobs::close, .key = jobs::pressed, .demo = jobs::demo};
