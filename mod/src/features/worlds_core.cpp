#include "worlds_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace worlds {
using rules::Arrest, rules::Death;

const std::vector<Kit>& kits() {
    static const std::vector<Kit> list = {
        {"none", "Nothing", {}},
        {"grower", "Grower", {{"plasticpot", 2}, {"soil", 4}, {"ogkushseed", 4}, {"wateringcan", 1}, {"trimmers", 1}, {"baggie", 10}}},
        {"runner", "Runner", {{"cheapskateboard", 1}, {"flashlight", 1}, {"energydrink", 3}, {"cuke", 3}}},
        {"protection", "Protection", {{"baseballbat", 1}, {"revolver", 1}, {"revolvercylinder", 1}, {"flashlight", 1}}},
        {"workshop", "Workshop", {{"packagingstation", 1}, {"halogengrowlight", 2}, {"plasticpot", 2}, {"soil", 4}, {"ogkushseed", 4}, {"wateringcan", 1}, {"trimmers", 1}}}};
    return list;
}

const std::vector<Estate>& estates() {
    static const std::vector<Estate> list = {{"", "None"}, {"motelroom", "Motel room"}, {"sweatshop", "Sweatshop"}, {"storageunit", "Storage unit"}, {"bungalow", "Bungalow"}, {"barn", "Barn"}, {"dockswarehouse", "Docks warehouse"}};
    return list;
}

const std::vector<const char*>& ranks() {
    static const std::vector<const char*> list = {"Street Rat", "Hoodlum", "Peddler", "Hustler", "Bagman", "Enforcer", "Shot Caller", "Block Boss", "Underlord", "Baron", "Kingpin"};
    return list;
}

static Preset run(const char* name, const char* about, servers::Rules rules, float spending, Arrest arrest, Death death) {
    Preset p{name, about, {}};
    (servers::Rules&)p.setup = rules;
    p.setup.spending = spending, p.setup.arrest = arrest, p.setup.death = death;
    return p;
}

static Preset start(Preset p, float cash, float bank, int rank, int kit, int estate) {
    p.setup.cash = cash, p.setup.bank = bank, p.setup.rank = rank, p.setup.kit = kit, p.setup.estate = estate;
    return p;
}

const std::vector<Preset>& runs() {
    static const std::vector<Preset> list = {
        run("Normal", "The game as it comes", {}, 1, Arrest::Normal, Death::Normal),
        start(run("Relaxed", "Quiet police, customers spend more", {0, false, 1}, 1.5f, Arrest::Normal, Death::Respawn), 1000, 0, 0, 1, 0),
        run("Hard", "Strict police, you lose what you carry", {2, true, 1}, 0.75f, Arrest::Carried, Death::RespawnLoseCarried),
        run("Hardcore", "An arrest takes everything on you", {2, true, 1}, 0.5f, Arrest::Everything, Death::RespawnLoseCarried),
        start(run("Rich start", "Money, a bungalow and a workshop kit", {}, 1, Arrest::Normal, Death::Normal), 10000, 100000, 0, 4, 4),
        run("Street start", "Nothing at all, and little to earn", {}, 0.5f, Arrest::Carried, Death::RespawnLoseCarried),
        start(run("Kingpin", "Top rank, a warehouse, strict police", {2, true, 1}, 1, Arrest::Normal, Death::Normal), 50000, 250000, 10, 3, 6),
        start(run("Party with friends", "Easy money, nobody gets hurt", {0, false, 1}, 2, Arrest::Normal, Death::Respawn), 5000, 10000, 0, 2, 2)};
    return list;
}

std::string clean(std::string text, size_t limit) {
    std::erase_if(text, [](unsigned char c) { return c < 32 || c == 127; });
    if (text.size() > limit) {
        while (limit && ((unsigned char)text[limit] & 0xC0) == 0x80) limit--;
        text.resize(limit);
    }
    auto from = text.find_first_not_of(' ');
    if (from == std::string::npos) return {};
    return text.substr(from, text.find_last_not_of(' ') - from + 1);
}

static float number(const std::string& text, float lo, float hi, float otherwise) {
    float v = (float)std::atof(text.c_str());
    return std::isfinite(v) ? std::clamp(v, lo, hi) : otherwise;
}

static int whole(const std::string& text, int hi) { return std::clamp(std::atoi(text.c_str()), 0, hi); }

std::string encode(const Setup& s) {
    std::ostringstream out;
    out << "police=" << s.police << "\nhurt=" << s.hurt << "\ntime=" << s.time << "\nspending=" << s.spending << "\narrest=" << (int)s.arrest << "\ndeath=" << (int)s.death
        << "\ncash=" << (long long)s.cash << "\nbank=" << (long long)s.bank << "\nrank=" << s.rank << "\nkit=" << kits()[s.kit].key << "\nestate=" << estates()[s.estate].code << "\noutfit=" << clean(s.outfit, 60) << "\nfines=" << s.fines << '\n';
    return out.str();
}

void decode(Setup& s, const std::string& key, const std::string& value) {
    if (key == "police") s.police = whole(value, 2);
    else if (key == "hurt") s.hurt = value != "0";
    else if (key == "time") s.time = number(value, 0.25f, 10, 1);
    else if (key == "spending") s.spending = number(value, 0.25f, 4, 1);
    else if (key == "fines") s.fines = number(value, 0, 4, 1);
    else if (key == "arrest") s.arrest = (Arrest)whole(value, (int)Arrest::Count - 1);
    else if (key == "death") s.death = (Death)whole(value, (int)Death::Count - 1);
    else if (key == "cash") s.cash = number(value, 0, 1e7f, 0);
    else if (key == "bank") s.bank = number(value, 0, 1e7f, 0);
    else if (key == "rank") s.rank = whole(value, (int)ranks().size() - 1);
    else if (key == "outfit") s.outfit = clean(value, 60);
    else if (key == "kit") {
        s.kit = 0;
        for (int i = 0; i < (int)kits().size(); i++)
            if (value == kits()[i].key) s.kit = i;
    } else if (key == "estate") {
        s.estate = 0;
        for (int i = 0; i < (int)estates().size(); i++)
            if (value == estates()[i].code) s.estate = i;
    }
}

template <class F> static bool eachLine(const std::string& text, F use) {
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "end") return true;
        auto eq = line.find('=');
        if (eq == std::string::npos) use(line, std::string());
        else use(line.substr(0, eq), line.substr(eq + 1));
    }
    return false;
}

std::string encode(const Book& book) {
    std::ostringstream out;
    out << "ask=" << book.ask << '\n';
    for (auto& [key, w] : book.worlds) out << "[world]\nkey=" << key << "\nname=" << clean(w.name, 40) << "\nkept=" << w.kept << "\nloose=" << w.loose << "\nstamp=" << w.stamp << '\n' << encode(w.setup);
    out << "end\n";
    return out.str();
}

bool decode(const std::string& text, Book& book) {
    Book next;
    World* w = nullptr;
    bool whole = eachLine(text, [&](const std::string& key, const std::string& value) {
        if (key == "[world]") w = nullptr;
        else if (key == "ask" && next.worlds.empty()) next.ask = value != "0";
        else if (key == "key") w = value.empty() ? nullptr : &next.worlds[value];
        else if (!w) return;
        else if (key == "name") w->name = clean(value, 40);
        else if (key == "stamp") w->stamp = value;
        else if (key == "kept") w->kept = (unsigned)std::strtoul(value.c_str(), nullptr, 10);
        else if (key == "loose") w->loose = (unsigned)std::strtoul(value.c_str(), nullptr, 10);
        else decode(w->setup, key, value);
    });
    if (whole) book = std::move(next);
    return whole;
}

std::string encode(const std::vector<Preset>& presets) {
    std::string out;
    for (auto& p : presets) out += "[preset]\nname=" + clean(p.name, 24) + '\n' + encode(p.setup);
    return out + "end\n";
}

bool decode(const std::string& text, std::vector<Preset>& presets) {
    std::vector<Preset> next;
    bool whole = eachLine(text, [&](const std::string& key, const std::string& value) {
        if (key == "[preset]") next.push_back({});
        else if (next.empty()) return;
        else if (key == "name") next.back().name = clean(value, 24);
        else decode(next.back().setup, key, value);
    });
    std::erase_if(next, [](auto& p) { return p.name.empty(); });
    if (whole) presets = std::move(next);
    return whole;
}

std::string shareText(const Setup& s) {
    std::ostringstream out;
    out << "1 " << (int)s.arrest << ' ' << (int)s.death << ' ' << s.spending << ' ' << s.police << ' ' << s.hurt << ' ' << s.time << ' ' << clean(s.outfit, 60);
    return out.str();
}

bool readShare(const std::string& text, Setup& s) {
    std::istringstream in(text);
    std::string version, arrest, death, spending, police, hurt, time, outfit;
    if (!(in >> version >> arrest >> death >> spending >> police >> hurt >> time) || version != "1") return false;
    std::getline(in, outfit);
    Setup next;
    decode(next, "arrest", arrest), decode(next, "death", death), decode(next, "spending", spending);
    decode(next, "police", police), decode(next, "hurt", hurt), decode(next, "time", time), decode(next, "outfit", outfit);
    s = next;
    return true;
}

int findPreset(const std::vector<Preset>& presets, const std::string& name) {
    for (int i = 0; i < (int)presets.size(); i++)
        if (presets[i].name == name) return i;
    return -1;
}

static bool free(const std::string& name) { return !name.empty() && findPreset(runs(), name) < 0; }

bool keepPreset(std::vector<Preset>& mine, const std::string& name, const Setup& setup) {
    std::string wantedName = clean(name, 24);
    if (!free(wantedName)) return false;
    int at = findPreset(mine, wantedName);
    if (at >= 0) mine[at].setup = setup;
    else mine.push_back({wantedName, "", setup});
    return true;
}

bool renamePreset(std::vector<Preset>& mine, const std::string& from, const std::string& to) {
    std::string next = clean(to, 24);
    int at = findPreset(mine, from);
    if (at < 0 || !free(next) || findPreset(mine, next) >= 0) return false;
    mine[at].name = next;
    return true;
}

bool removePreset(std::vector<Preset>& mine, const std::string& name) {
    int at = findPreset(mine, name);
    if (at < 0) return false;
    mine.erase(mine.begin() + at);
    return true;
}

unsigned wanted(const Setup& s) {
    unsigned parts = 0;
    if (s.rank > 0) parts |= PartRank;
    if (s.estate > 0) parts |= PartEstate;
    if (s.cash > 0) parts |= PartCash;
    if (s.bank > 0) parts |= PartBank;
    if (!s.outfit.empty()) parts |= PartOutfit;
    for (size_t i = 0; i < kits()[s.kit].goods.size(); i++) parts |= PartItem << i;
    return parts;
}

unsigned due(const World& w) { return wanted(w.setup) & ~(w.kept | w.loose); }

bool settle(World& w, const std::string& stamp, bool loaded) {
    if (!w.loose || stamp.empty() || (stamp == w.stamp && !loaded)) return false;
    if (stamp != w.stamp) w.kept |= w.loose;
    w.loose = 0;
    return true;
}

void begin(World& w, unsigned parts, const std::string& stamp) {
    settle(w, stamp, false);
    w.loose |= parts;
    w.stamp = stamp;
}

void undo(World& w, unsigned parts) { w.loose &= ~parts; }

std::string fetch(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream out;
    if (f) out << f.rdbuf();
    return out.str();
}

static bool writeThrough(const std::filesystem::path& path, const std::string& text) {
#ifdef _WIN32
    FILE* f = _wfopen(path.c_str(), L"wb");
#else
    FILE* f = fopen(path.c_str(), "wb");
#endif
    if (!f) return false;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size() && fflush(f) == 0;
#ifdef _WIN32
    ok = ok && _commit(_fileno(f)) == 0;
#else
    ok = ok && fsync(fileno(f)) == 0;
#endif
    return fclose(f) == 0 && ok;
}

bool store(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::path fresh = path;
    fresh += ".new";
    if (!writeThrough(fresh, text) || fetch(fresh) != text) return false;
    std::error_code e;
    std::filesystem::rename(fresh, path, e);
    return !e;
}

std::string keyOf(const std::filesystem::path& folder) {
    if (folder.empty()) return {};
    std::string text = fetch(folder / "Game.json");
    auto at = text.find("\"Seed\"");
    if (at == std::string::npos) return {};
    at = text.find(':', at);
    if (at == std::string::npos) return {};
    long long seed = std::atoll(text.c_str() + at + 1);
    return seed ? std::to_string(seed) : "0-" + folder.filename().string();
}

std::string stampOf(const std::filesystem::path& folder) {
    if (folder.empty()) return {};
    std::string first = fetch(folder / "Metadata.json");
    if (first.empty()) return {};
    uint64_t hash = 1469598103934665603ull;
    for (auto& text : {first, fetch(folder / "Time.json"), fetch(folder / "Money.json")})
        for (unsigned char c : text + '\n') hash = (hash ^ c) * 1099511628211ull;
    return std::to_string(hash);
}
}
