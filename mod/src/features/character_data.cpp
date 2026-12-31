#include "character.hpp"
#include "common.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace character {
const std::vector<Choice> hairs = {
    {"", "None"}, {"closebuzzcut", "Close Buzz Cut"}, {"buzzcut", "Buzz Cut"}, {"receding", "Receding"}, {"balding", "Balding"}, {"monk", "Monk"}, {"peaked", "Peaked"}, {"spiky", "Spiky"},
    {"side-partbob", "Side-part Bob"}, {"tony", "The Tony"}, {"batemanhair", "The Businessman"}, {"thefranklin", "The Franklin"}, {"bowlcut", "Bowl Cut"}, {"messybob", "Messy Bob"}, {"midfringe", "Mid Fringe"},
    {"mohawk", "Mohawk"}, {"afro", "Afro"}, {"waveyhair", "Poofy Wavy"}, {"longwaveyhair", "Long Wavy"}, {"shoulderlengthhair", "Shoulder Length"}, {"longcurlyhair", "Long Curly"}, {"longslickedback", "Long Slicked Back"},
    {"fringeponytail", "Fringe Ponytail"}, {"lowbun", "Low Bun"}, {"highbun", "High Bun"}, {"doubletopknot", "Double Top Knot"}};
const std::vector<Choice> faces = {
    {"neutralface", "Neutral"}, {"slightsmile", "Slight smile"}, {"smile", "Smile"}, {"openmouthsmile", "Open smile"}, {"slightpout", "Slight pout"}, {"smugpout", "Smug pout"}, {"frownpout", "Frown pout"},
    {"slightfrown", "Slight frown"}, {"agitatedface", "Agitated"}, {"agape", "Agape"}, {"surprisedface", "Surprised"}, {"scaredface", "Scared"}};
const std::vector<Choice> beards = {
    {"", "None"}, {"stubble", "Stubble"}, {"goatee", "Goatee"}, {"swirlymustache", "Swirly moustache"}, {"chevronmustache", "Chevron moustache"}, {"beardbushymoustache", "Bushy moustache"}, {"beardhandlebar", "Handlebar"},
    {"beardsoulpatch", "Soul patch"}, {"beardmuttonchops", "Mutton chops"}, {"beardfull", "Full beard"}, {"beardbushy", "Bushy beard"}};
const std::vector<Choice> faceDetails = {{"oldpersonwrinkles", "Age lines"}, {"freckles", "Freckles"}, {"tiredeyes", "Tired eyes"}};
const std::vector<Choice> faceTattoos = {{"teardrop", "Teardrop"}, {"foreheadcross", "Forehead cross"}, {"facesword", "Sword"}, {"facetattoos1", "Collection"}, {"tribal", "Tribal"}};
const std::vector<Choice> bodyTattoos = {
    {"chestsword", "Chest: sword"}, {"bird", "Chest: bird"}, {"deadface", "Chest: dead face"}, {"rebel", "Chest: rebel"}, {"lawabidingcitizen", "Chest: law abiding"}, {"egg", "Chest: egg"}, {"culteye", "Chest: eye"}, {"upperbodycollection", "Upper body collection"},
    {"leftarmheart", "Left arm: heart"}, {"leftarmweb", "Left arm: web"}, {"leftarmalien", "Left arm: alien"}, {"leftarmpeace", "Left arm: peace"}, {"leftarmweed", "Left arm: leaf"},
    {"rightarmheart", "Right arm: heart"}, {"rightarmweb", "Right arm: web"}, {"rightarmalien", "Right arm: alien"}, {"rightarmpeace", "Right arm: peace"}, {"rightarmweed", "Right arm: leaf"}};
const std::vector<Choice> faceMarks = {{"leet_face_cheek", "Cheek scar"}, {"leet_face_brow", "Scar over the eye"}, {"leet_face_stitches", "Stitched scar"}, {"leet_face_lip", "Lip scar"}};
const std::vector<Choice> bodyMarks = {{"leet_freckles", "Freckles"}, {"leet_moles", "Moles"}, {"leet_patches", "Light patches"}, {"leet_scars", "Scars"}};

bool known(const std::vector<Choice>& from, const std::string& id) {
    return std::any_of(from.begin(), from.end(), [&](const Choice& c) { return id == c.id; });
}
bool ownMark(const std::string& id) { return known(faceMarks, id) || known(bodyMarks, id); }
bool faceMark(const std::string& id) { return known(faceMarks, id) || known(faceTattoos, id) || known(faceDetails, id); }

static int count(const Marks& marks, bool face) {
    return (int)std::count_if(marks.begin(), marks.end(), [&](auto& m) { return faceMark(m.first) == face; });
}
int faceLayers(const Look& l) { return 2 + count(l.marks, true) + count(l.extras.marks, true) + (l.beard == "stubble" || l.beard == "goatee" || l.beard == "swirlymustache"); }
int bodyLayers(const Look& l) { return count(l.marks, false) + count(l.extras.marks, false); }

static void hold(float& v, float lo, float hi, float fallback) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : fallback; }
static void hold(Tint& t) {
    for (float* v : {&t.r, &t.g, &t.b}) hold(*v, 0, 1, 0.5f);
    t.a = 1;
}

void clamp(Extras& e) {
    hold(e.height, 0.92f, 1.08f, 1);
    hold(e.definition, 0, 1, 0);
    for (float* v : {&e.build, &e.shoulders, &e.arms, &e.chest, &e.legs}) hold(*v, -1, 1, 0);
    std::erase_if(e.marks, [](auto& m) { return !ownMark(m.first); });
    for (auto& [id, strength] : e.marks) hold(strength, 0.05f, 1, 1);
}

void clamp(Look& l) {
    l.gender = l.gender == 2 ? 2 : 1;
    hold(l.weight, 0, 1, 0.4f);
    hold(l.skin), hold(l.hairColor), hold(l.eyes);
    for (float* v : {&l.pupil, &l.upperLid, &l.lowerLid}) hold(*v, 0, 1, 0.5f);
    hold(l.browScale, 0, 1.7f, 1), hold(l.browThickness, 0.5f, 2.5f, 1), hold(l.browHeight, -1, 1, 0), hold(l.browAngle, -10, 10, 0);
    if (l.face.empty()) l.face = "neutralface";
    std::erase_if(l.marks, [](auto& m) { return ownMark(m.first); });
    for (auto& [id, strength] : l.marks) hold(strength, 0.05f, 1, 1);
    clamp(l.extras);
}

static std::string number(float v) {
    char text[32];
    snprintf(text, sizeof text, "%d", (int)std::lround(v * 1000));
    return text;
}
static std::string marksText(const Marks& marks) {
    std::string out;
    for (auto& [id, strength] : marks) out += (out.empty() ? "" : "+") + id + ":" + number(strength);
    return out;
}
static std::string tintText(const Tint& t) {
    char text[16];
    snprintf(text, sizeof text, "%02x%02x%02x", int(t.r * 255 + 0.5f), int(t.g * 255 + 0.5f), int(t.b * 255 + 0.5f));
    return text;
}

static bool safeWord(const std::string& s) {
    return s.size() < 48 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return isalnum(c) || c == '-' || c == '_' || c == ' '; });
}

static std::vector<std::string> split(const std::string& text, char by, size_t most) {
    std::vector<std::string> out;
    for (size_t at = 0; at <= text.size() && out.size() < most;) {
        size_t end = std::min(text.find(by, at), text.size());
        out.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

static bool readNumber(const std::string& s, float& out) {
    if (s.empty() || s.size() > 7) return false;
    char* end = nullptr;
    long v = strtol(s.c_str(), &end, 10);
    if (*end) return false;
    out = v / 1000.f;
    return true;
}
static void readTint(const std::string& s, Tint& out) {
    char* end = nullptr;
    unsigned long v = s.size() == 6 ? strtoul(s.c_str(), &end, 16) : 0;
    if (end && !*end) out = {(v >> 16 & 255) / 255.f, (v >> 8 & 255) / 255.f, (v & 255) / 255.f, 1};
}
static Marks readMarks(const std::string& s) {
    Marks out;
    for (auto& piece : split(s, '+', 24)) {
        size_t colon = piece.find(':');
        float strength = 1;
        if (colon == std::string::npos || !colon || !safeWord(piece.substr(0, colon)) || !readNumber(piece.substr(colon + 1), strength)) continue;
        out[piece.substr(0, colon)] = strength;
    }
    return out;
}

static std::vector<std::pair<const char*, float*>> numbersOf(Extras& e) {
    return {{"h", &e.height}, {"b", &e.build}, {"d", &e.definition}, {"s", &e.shoulders}, {"a", &e.arms}, {"c", &e.chest}, {"l", &e.legs}};
}
static std::vector<std::pair<const char*, float*>> numbersOf(Look& l) {
    return {{"weight", &l.weight}, {"pupil", &l.pupil}, {"upper", &l.upperLid}, {"lower", &l.lowerLid}, {"bscale", &l.browScale}, {"bthick", &l.browThickness}, {"bheight", &l.browHeight}, {"bangle", &l.browAngle}};
}

std::string packExtras(const Extras& source) {
    Extras e = source;
    std::string out;
    for (auto [key, value] : numbersOf(e)) out += std::string(key) + "=" + number(*value) + ";";
    return out + "m=" + marksText(e.marks);
}

template <class F> static void eachPair(const std::string& text, F take) {
    for (auto& piece : split(text, ';', 64)) {
        size_t equals = piece.find('=');
        if (equals != std::string::npos) take(piece.substr(0, equals), piece.substr(equals + 1));
    }
}

static bool readExtra(Extras& e, const std::string& key, const std::string& value) {
    if (key == "m") return e.marks = readMarks(value), true;
    for (auto [name, target] : numbersOf(e))
        if (key == name) return readNumber(value, *target), true;
    return false;
}

Extras unpackExtras(const std::string& text) {
    Extras e;
    if (text.size() > 600) return e;
    eachPair(text, [&](const std::string& key, const std::string& value) { readExtra(e, key, value); });
    clamp(e);
    return e;
}

std::string pack(const Look& source) {
    Look l = source;
    std::string out = "v=1;gender=" + std::to_string(l.gender) + ";";
    for (auto [key, value] : numbersOf(l)) out += std::string(key) + "=" + number(*value) + ";";
    out += "skin=" + tintText(l.skin) + ";hairc=" + tintText(l.hairColor) + ";eyes=" + tintText(l.eyes) + ";";
    out += "hair=" + l.hair + ";face=" + l.face + ";beard=" + l.beard + ";marks=" + marksText(l.marks) + ";";
    return out + packExtras(l.extras);
}

bool unpack(const std::string& text, Look& out) {
    if (text.size() > 4000 || text.rfind("v=1;", 0)) return false;
    Look l;
    eachPair(text, [&](const std::string& key, const std::string& value) {
        if (readExtra(l.extras, key, value)) return;
        for (auto [name, target] : numbersOf(l))
            if (key == name) return void(readNumber(value, *target));
        if (key == "gender") l.gender = value == "2" ? 2 : 1;
        else if (key == "skin") readTint(value, l.skin);
        else if (key == "hairc") readTint(value, l.hairColor);
        else if (key == "eyes") readTint(value, l.eyes);
        else if (key == "marks") l.marks = readMarks(value);
        else if (!safeWord(value)) return;
        else if (key == "hair") l.hair = value;
        else if (key == "face") l.face = value;
        else if (key == "beard") l.beard = value;
    });
    clamp(l);
    out = l;
    return true;
}

namespace fs = std::filesystem;
using Lines = std::vector<std::pair<std::string, std::string>>;
static fs::path looksFile() { return fs::path(gameDir()) / L"leet-looks.ini"; }
static fs::path extrasFile() { return fs::path(gameDir()) / L"leet-characters.ini"; }

static Lines readLines(const fs::path& path) {
    Lines out;
    std::ifstream f(path, std::ios::binary);
    for (std::string line; out.size() < 500 && std::getline(f, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t tab = line.find('\t');
        if (tab && tab != std::string::npos) out.push_back({line.substr(0, tab), line.substr(tab + 1)});
    }
    return out;
}

static bool writeLines(const fs::path& path, const Lines& lines) {
    fs::path fresh = path;
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::trunc | std::ios::binary);
        for (auto& [key, value] : lines) f << key << '\t' << value << '\n';
        f.flush();
        if (!f) return false;
    }
    std::error_code e;
    fs::rename(fresh, path, e);
    return !e;
}

std::vector<Saved> loadLooks() {
    std::vector<Saved> out;
    for (auto& [name, text] : readLines(looksFile()))
        if (Saved s{name.substr(0, 40), {}}; out.size() < 24 && unpack(text, s.look)) out.push_back(s);
    return out;
}

bool saveLooks(const std::vector<Saved>& all) {
    Lines lines;
    for (auto& s : all) {
        std::string name = s.name;
        std::erase_if(name, [](unsigned char c) { return c < 32; });
        if (!name.empty()) lines.push_back({name, pack(s.look)});
    }
    return writeLines(looksFile(), lines);
}

Extras loadExtras(const std::string& key) {
    for (auto& [name, text] : readLines(extrasFile()))
        if (name == key) return unpackExtras(text);
    return {};
}

bool saveExtras(const std::string& key, const Extras& e) {
    if (key.empty()) return false;
    Lines lines = readLines(extrasFile());
    std::erase_if(lines, [&](auto& l) { return l.first == key; });
    if (!e.plain()) lines.push_back({key, packExtras(e)});
    return writeLines(extrasFile(), lines);
}
}
