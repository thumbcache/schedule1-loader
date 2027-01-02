#include "insides_core.hpp"
#include "touch_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace insides {
static const Goods goods[] = {
    {"door", "Force the door", 5, 0, 0, 1, 45},
    {"coins", "Break open the coin box", 4, 15, 60, 2, 20},
    {"cashbox", "Break open the change machine", 6, 80, 220, 4, 40},
    {"till", "Empty the till", 3.5f, 60, 260, 2, 35},
    {"prize", "Take the prize", 0.9f, 5, 30, 3, 6},
    {"drawer", "Search the drawers", 2.5f, 0, 90, 3, 5},
    {"papers", "Look through the papers", 2, 0, 40, 3, 3},
    {"safe", "Crack the safe", 12, 400, 1100, 7, 60},
    {"bottle", "Take the bottle", 0.9f, 10, 45, 3, 6},
    {"jewels", "Take the jewellery", 1.5f, 60, 240, 5, 15},
    {"device", "Take it", 1.6f, 40, 160, 5, 12},
    {"wallet", "Take the wallet", 1, 10, 120, 3, 10},
    {"medicine", "Take the medicine", 1.4f, 30, 160, 4, 15},
    {"picture", "Take the painting", 2.5f, 70, 320, 6, 12},
    {"tools", "Take the tools", 1.8f, 25, 120, 4, 8},
};

std::vector<Inside>& rooms() {
    static auto& all = *new std::vector<Inside>;
    return all;
}

int behind(robbery::Spot pane, robbery::Spot normal, bool listed) {
    for (int i = 0; i < (int)rooms().size(); i++) {
        const Inside& r = rooms()[i];
        auto within = [&](float far_) {
            places::Spot p = places::toLocal(r.place, {pane.x + normal.x * far_, pane.y + normal.y * far_, pane.z + normal.z * far_});
            return std::fabs(p.x - r.span.at.x) < r.span.size.x / 2 && std::fabs(p.y - r.span.at.y) < r.span.size.y / 2 && std::fabs(p.z - r.span.at.z) < r.span.size.z / 2;
        };
        for (float side : {1.f, -1.f})
            if (!within(side * 0.55f) && (within(-side * 0.3f) || within(-side * 0.55f))) return i;
    }
    for (int i = 0; listed && i < (int)rooms().size(); i++) {
        const Inside& r = rooms()[i];
        places::Spot p = places::toLocal(r.place, {pane.x, pane.y, pane.z});
        if (std::fabs(p.x - r.span.at.x) < r.span.size.x / 2 && std::fabs(p.y - r.span.at.y) < r.span.size.y / 2 && std::fabs(p.z - r.span.at.z) < r.span.size.z / 2) return i;
    }
    return -1;
}

bool hides(const Inside& r, const std::string& above, const std::string& name) {
    return std::any_of(r.hide.begin(), r.hide.end(), [&](auto& h) { return h.find('/') != std::string::npos ? above + "/" + name == h : name.rfind(h, 0) == 0 || above.rfind(h, 0) == 0; });
}

const Goods* goodsOf(const std::string& kind) {
    for (auto& g : goods)
        if (kind == g.kind) return &g;
    return nullptr;
}

static bool row(const std::string& word, const std::string& rest, Inside& r) {
    std::istringstream s(rest);
    places::Spot p;
    if (word == "root") return r.root = rest, !rest.empty();
    if (word == "away") return r.away.push_back(rest), rest.find('/') != std::string::npos && r.away.size() <= 24;
    if (word == "shared") return r.shared = true;
    if (word == "glow") return r.glow = true;
    if (word == "hide") return r.hide.push_back(rest), !rest.empty();
    if (word == "hours") return bool(s >> r.opens >> r.closes);
    if (word == "home") return s >> r.home && r.home >= 0;
    if (word == "off") return s >> p.x >> p.y >> p.z ? (r.off.push_back(p), true) : false;
    if (word == "span") return bool(s >> r.span.at.x >> r.span.at.y >> r.span.at.z >> r.span.size.x >> r.span.size.y >> r.span.size.z);
    if (word == "door") return bool(s >> r.door.x >> r.door.y >> r.door.z >> r.doorSize.x >> r.doorSize.y >> r.doorSize.z);
    if (word == "front") return s >> r.front.x >> r.front.z && std::fabs(std::hypot(r.front.x, r.front.z) - 1) < 0.01f;
    if (word == "leaf") {
        Leaf l;
        if (!(s >> l.hinge.x >> l.hinge.y >> l.hinge.z >> l.yaw >> l.swing)) return false;
        s >> l.paint;
        r.leaves.push_back(l);
        return r.leaves.size() <= 4;
    }
    std::string kind;
    if (!(s >> kind >> p.x >> p.y >> p.z) || !goodsOf(kind)) return false;
    r.takes.push_back({goodsOf(kind), {p.x, p.y, p.z}});
    return (int)r.takes.size() <= mostTakes;
}

bool parse(std::istream& in, Inside& out) {
    Inside r;
    std::stringstream rest;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t gap = line.find(' ');
        std::string word = line.substr(0, gap);
        static const char* own[] = {"root", "shared", "glow", "hide", "away", "hours", "home", "off", "door", "front", "span", "leaf", "take"};
        if (std::none_of(std::begin(own), std::end(own), [&](auto* w) { return word == w; })) rest << line << '\n';
        else if (gap == std::string::npos || !row(word, line.substr(gap + 1), r)) return false;
    }
    if (!places::parse(rest, r.place) || r.root.empty()) return false;
    for (auto& t : r.takes) {
        places::Spot p = places::toWorld(r.place, {t.at.x, t.at.y, t.at.z});
        t.at = {p.x, p.y, p.z};
    }
    out = std::move(r);
    return true;
}

bool within(const Inside& r, places::Spot l) {
    return std::fabs(l.x - r.span.at.x) < r.span.size.x / 2 && std::fabs(l.z - r.span.at.z) < r.span.size.z / 2 && l.y > r.span.at.y - r.span.size.y / 2 - 0.5f && l.y < r.span.at.y + r.span.size.y / 2;
}

places::Spot outward(const Inside& r) {
    if (r.leaves.empty()) return {};
    const Leaf& leaf = r.leaves[0];
    float turn = leaf.yaw * 0.01745329f, x = std::sin(turn), z = std::cos(turn);
    bool given = r.front.x != 0 || r.front.z != 0;
    float side = given ? r.front.x * x + r.front.z * z : (leaf.hinge.x - r.span.at.x) * x + (leaf.hinge.z - r.span.at.z) * z;
    return side < 0 ? places::Spot{-x, 0, -z} : places::Spot{x, 0, z};
}

bool indoors(const Inside& r, places::Spot l) {
    if (!within(r, l)) return false;
    if (r.leaves.empty() || std::hypot(l.x - r.door.x, l.z - r.door.z) > 3) return true;
    places::Spot out = outward(r), hinge = r.leaves[0].hinge;
    return (l.x - hinge.x) * out.x + (l.z - hinge.z) * out.z < 0.2f;
}

bool openAt(const Inside& r, int minute) {
    int from = r.opens / 100 * 60 + r.opens % 100, to = r.closes / 100 * 60 + r.closes % 100;
    return from <= to ? minute >= from && minute < to : minute >= from || minute < to;
}

int keyOf(int room, int take) { return (room + 1) * step + take; }

const Take* takeOf(int key) {
    int room = key / step - 1, take = key % step;
    return room >= 0 && room < (int)rooms().size() && take < (int)rooms()[room].takes.size() ? &rooms()[room].takes[take] : nullptr;
}

bool rested(const robbery::Ledger& l, int key, int day) {
    const Take* t = takeOf(key);
    auto it = l.taken.find(key);
    return t && (it == l.taken.end() || day - it->second >= t->goods->rest || day < it->second);
}

static bool isDoor(const Take& t) { return !std::strcmp(t.goods->kind, "door"); }

int roomOf(int home) {
    for (int i = 0; i < (int)rooms().size(); i++)
        if (home >= 0 && rooms()[i].home == home) return i;
    return -1;
}

bool forced(const robbery::Ledger& l, int room, int day) {
    if (room >= 0 && room < (int)rooms().size() && rooms()[room].home >= 0) {
        auto it = l.homes.find(rooms()[room].home);
        return it != l.homes.end() && it->second == day;
    }
    for (int i = 0; room >= 0 && room < (int)rooms().size() && i < (int)rooms()[room].takes.size(); i++)
        if (isDoor(rooms()[room].takes[i]) && !rested(l, keyOf(room, i), day)) return true;
    return false;
}

int aimed(const robbery::Ledger& l, robbery::Spot eye, robbery::Spot way, int day, int minute) {
    int best = 0;
    float closest = 1.9f * 1.9f;
    for (int r = 0; r < (int)rooms().size(); r++) {
        const Inside& room = rooms()[r];
        if (std::abs(room.place.at.x - eye.x) > 40 || std::abs(room.place.at.z - eye.z) > 40) continue;
        for (int i = 0; i < (int)room.takes.size(); i++) {
            const Take& t = room.takes[i];
            if ((isDoor(t) && openAt(room, minute)) || !rested(l, keyOf(r, i), day)) continue;
            float x = t.at.x - eye.x, y = t.at.y - eye.y, z = t.at.z - eye.z, along = x * way.x + y * way.y + z * way.z, far_ = x * x + y * y + z * z;
            float beside = far_ - along * along;
            if (along < 0 || far_ > 1.9f * 1.9f || beside > 0.3f * 0.3f || beside * 6 + far_ * 0.1f > closest) continue;
            closest = beside * 6 + far_ * 0.1f, best = keyOf(r, i);
        }
    }
    return best;
}

void tidy(robbery::Ledger& l, int day) {
    std::erase_if(l.taken, [&](auto& e) { return rested(l, e.first, day); });
}
}
