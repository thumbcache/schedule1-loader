#include "outfits.hpp"
#include <algorithm>

namespace outfits {
const std::vector<Preset>& readyMade() {
    enum { White, LightGrey, DarkGrey, Charcoal, Black, LightRed, Red, Crimson, Orange, Tan, Brown, Coral, Beige, Yellow, Lime, LightGreen, DarkGreen, Cyan, SkyBlue, Blue, DeepBlue, Navy, DeepPurple };
    static const std::vector<Preset> all = {
        {"Plain", {{Top, "tshirt", White}, {Bottom, "jeans", Blue}, {Feet, "sneakers", White}}},
        {"Street", {{Top, "leet_hoodie", Charcoal}, {Bottom, "leet_ripped_jeans", SkyBlue}, {Feet, "leet_street_sneakers"}, {Head, "leet_snapback"}, {Neck, "silverchain", White}}},
        {"Business", {{Top, "buttonup", White}, {Bottom, "jeans", Black}, {Outerwear, "blazer", Black}, {Feet, "dressshoes", Black}, {Neck, "redtie"}, {Waist, "belt", Black}}},
        {"Workwear", {{Top, "flannelshirt", Red}, {Bottom, "overalls", Navy}, {Feet, "combatboots", Brown}, {Hands, "gloves", Tan}, {Head, "cap", Yellow}}},
        {"Tracksuit", {{Top, "leet_sweatshirt", Navy}, {Bottom, "leet_track_trousers", Navy}, {Feet, "leet_retro_sneakers"}, {Head, "leet_headphones"}}},
        {"Biker", {{Top, "vneck", Black}, {Bottom, "jeans", Black}, {Outerwear, "bikerjacket"}, {Feet, "combatboots", Black}, {Hands, "fingerlessgloves", Black}, {Eyes, "silveraviators"}}},
        {"Chemist", {{Top, "buttonup", LightGrey}, {Bottom, "jeans", Charcoal}, {Outerwear, "apron", White}, {Feet, "sneakers", White}, {Hands, "gloves", White}, {Eyes, "smallroundglasses", Black}}},
        {"Beach", {{Top, "aquatiedyeshirt"}, {Bottom, "leet_sport_shorts", SkyBlue}, {Feet, "sandals", Brown}, {Head, "buckethat", Beige}, {Eyes, "leet_square_shades"}}},
        {"Winter", {{Top, "leet_sweatshirt", Crimson}, {Bottom, "jeans", DarkGrey}, {Outerwear, "collarjacket", Navy}, {Feet, "combatboots", Brown}, {Hands, "gloves", Black}, {Head, "beanie", Crimson}}},
        {"Night out", {{Top, "vneck", Black}, {Bottom, "jeans", Black}, {Outerwear, "blazer", DeepPurple}, {Feet, "dressshoes", Black}, {Neck, "goldchain", Yellow}, {Eyes, "roundtintedglasses"}}},
        {"Security", {{Top, "tshirt", Black}, {Bottom, "cargopants", Black}, {Outerwear, "tacticalvest", Black}, {Feet, "combatboots", Black}, {Waist, "belt", Black}, {Head, "cap", Black}}},
        {"Skater", {{Top, "leet_striped_tee", White}, {Bottom, "jorts", SkyBlue}, {Feet, "sneakers", Black}, {Head, "leet_snapback_cream"}}},
    };
    return all;
}

const Preset* find(const std::vector<Preset>& in, const std::string& name) {
    for (auto& p : in)
        if (p.name == name) return &p;
    return nullptr;
}

std::string cleanName(const std::string& text) {
    std::string out;
    for (unsigned char c : text)
        if (c >= 32 && c != 127) out += (char)c;
    size_t end = std::min<size_t>(out.size(), 36);
    while (end < out.size() && end && ((unsigned char)out[end] & 0xC0) == 0x80) end--;
    out.resize(end);
    size_t from = out.find_first_not_of(' ');
    return from == std::string::npos ? "" : out.substr(from, out.find_last_not_of(' ') - from + 1);
}

std::string whyNotName(const std::vector<Preset>& own, const std::string& name, int except) {
    if (name.empty()) return "Type a name first.";
    if (find(readyMade(), name)) return "A ready-made outfit already has this name.";
    for (int i = 0; i < (int)own.size(); i++)
        if (i != except && own[i].name == name) return "Another outfit already has this name.";
    return "";
}

static bool safeId(const std::string& id) {
    return !id.empty() && id.size() < 48 && std::all_of(id.begin(), id.end(), [](unsigned char c) { return isalnum(c) || c == '_' || c == '-'; });
}

static bool readNumber(const std::string& text, int lo, int hi, int& out) {
    if (text.empty() || text.size() > 3 || !std::all_of(text.begin(), text.end(), [](unsigned char c) { return isdigit(c); })) return false;
    out = atoi(text.c_str());
    return out >= lo && out < hi;
}

std::string pack(const Preset& preset) {
    std::string out = "v=1";
    for (auto& p : preset.pieces) out += ";" + std::to_string(p.part) + ":" + p.id + ":" + (p.colour < 0 ? "any" : std::to_string(p.colour));
    return out;
}

static bool readPiece(const std::string& text, Piece& out) {
    size_t a = text.find(':'), b = a == std::string::npos ? a : text.find(':', a + 1);
    if (b == std::string::npos || !readNumber(text.substr(0, a), 0, PartCount, out.part)) return false;
    out.id = text.substr(a + 1, b - a - 1);
    std::string colour = text.substr(b + 1);
    out.colour = anyColour;
    return safeId(out.id) && (colour == "any" || readNumber(colour, 0, colourCount, out.colour));
}

bool unpack(const std::string& name, const std::string& text, Preset& out) {
    if (text.size() > 1200 || (text != "v=1" && text.rfind("v=1;", 0))) return false;
    Preset p{cleanName(name), {}};
    unsigned seen = 0;
    for (size_t at = 4; at < text.size();) {
        size_t end = std::min(text.find(';', at), text.size());
        Piece piece;
        if (readPiece(text.substr(at, end - at), piece) && !(seen >> piece.part & 1)) seen |= 1u << piece.part, p.pieces.push_back(piece);
        at = end + 1;
    }
    if (p.name.empty() || p.pieces.empty()) return false;
    out = p;
    return true;
}

std::string pack(const Given& given) { return "v=1;" + given.stamp + ";" + given.name; }

bool unpack(const std::string& who, const std::string& text, Given& out) {
    size_t second = text.find(';', 4);
    out = {who, "", ""};
    if (!text.rfind("v=1;", 0) && second != std::string::npos) out.stamp = text.substr(4, second - 4), out.name = text.substr(second + 1);
    return !who.empty();
}

bool mayGive(const std::vector<Given>& all, const std::string& who, const std::string& stamp) {
    if (who.empty()) return false;
    for (auto& g : all)
        if (g.who == who && (g.stamp.empty() || g.stamp != stamp)) return false;
    return true;
}
}
