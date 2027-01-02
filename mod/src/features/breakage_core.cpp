#include "breakage_core.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace breakage {
static std::vector<std::string> cut(const std::string& line, char at) {
    std::vector<std::string> out;
    std::istringstream in(line);
    for (std::string one; std::getline(in, one, at);) out.push_back(one);
    return out;
}
static bool three(std::istream& in, V& v) { return bool(in >> v.x >> v.y >> v.z); }

bool parse(std::istream& in, Kind& k) {
    bool named = false, noded = false;
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        auto space = line.find(' ');
        if (space == std::string::npos) continue;
        std::string word = line.substr(0, space);
        auto part = cut(line.substr(space + 1), '|');
        if (word == "kind" && part.size() >= 3) k.name = part[0], k.hits = std::clamp(std::atoi(part[1].c_str()), 1, 20), k.sound = part[2], k.inside = part.size() > 3 ? part[3] : "", named = true;
        else if (word == "node" && part.size() >= 3) {
            std::istringstream m(part[1]), s(part[2]);
            for (float& v : k.fit)
                if (!(m >> v)) return false;
            noded = three(s, k.size);
        } else if (word == "piece" && part.size() >= 5) {
            Piece p;
            p.mesh = part[0];
            std::istringstream m(part[1]), paints(part[4]);
            if (!three(m, p.at) || !three(m, p.size)) return false;
            p.mass = std::clamp((float)std::atof(part[2].c_str()), 0.02f, 80.f), p.stays = part[3] == "1";
            for (std::string one; paints >> one;) p.paints.push_back(one);
            if (p.paints.empty()) return false;
            k.pieces.push_back(p);
        }
    }
    if (!named || k.pieces.empty()) return false;
    if (noded) return true;
    V lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (auto& p : k.pieces) {
        V h = p.size * 0.5f, a = p.at - h, b = p.at + h;
        lo = {std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)}, hi = {std::max(hi.x, b.x), std::max(hi.y, b.y), std::max(hi.z, b.z)};
    }
    for (auto& p : k.pieces) p.at = p.at - V{(lo.x + hi.x) / 2, lo.y, (lo.z + hi.z) / 2};
    k.size = hi - lo, k.fit[0] = k.fit[5] = k.fit[10] = 1;
    return true;
}

std::vector<Thing> things(std::istream& in, const std::vector<Kind>& kinds) {
    std::vector<Thing> out;
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        auto part = cut(line, '|');
        if (part.size() != 7) continue;
        Thing t;
        for (size_t i = 0; i < kinds.size(); i++)
            if (kinds[i].name == part[0]) t.kind = (int)i;
        std::istringstream at(part[2]);
        if (!three(at, t.at)) continue;
        t.yaw = (float)std::atof(part[3].c_str()), t.size = (float)std::atof(part[5].c_str()), t.path = part[6];
        out.push_back(t);
    }
    return out;
}

std::vector<Thing> indoors(std::istream& in, const std::vector<Kind>& kinds) {
    std::vector<Thing> out;
    int turn = 0;
    for (std::string line; std::getline(in, line);) {
        auto part = cut(line, '|');
        if (part.size() != 5) continue;
        Thing t;
        std::istringstream box(part[2]);
        if (!three(box, t.at) || !three(box, t.box)) continue;
        static const char* glasses[] = {"beer", "wine", "spirit"};
        t.path = part[0] + "|" + part[1], t.triangles = std::atoi(part[3].c_str()), t.yaw = (float)std::atof(part[4].c_str());
        std::string name = part[1] == "bottles" ? glasses[turn++ % 3] : part[1];
        for (size_t i = 0; i < kinds.size(); i++)
            if (kinds[i].name == name) t.kind = (int)i;
        out.push_back(t);
    }
    return out;
}

static bool several(const Thing& t) { return t.path.ends_with("|bottles"); }
Pose inBox(const Thing& t, V k) {
    float a = t.yaw * 0.01745329f, c = std::cos(a), s = std::sin(a);
    bool across = std::fabs(s) > 0.7f;
    V size{across ? t.box.z : t.box.x, t.box.y, across ? t.box.x : t.box.z}, scale{size.x / k.x, size.y / k.y, size.z / k.z};
    if (several(t)) scale = {scale.y, scale.y, scale.y};
    return {t.at - V{0, t.box.y / 2, 0}, V{c, 0, -s} * scale.x, V{0, scale.y, 0}, V{s, 0, c} * scale.z};
}
std::vector<V> copies(const Thing& t, V k) {
    if (!several(t)) return {{}};
    float wide = k.x * t.box.y / k.y;
    bool along = t.box.x > t.box.z;
    float room = std::max(0.f, std::max(t.box.x, t.box.z) - wide);
    int count = std::clamp((int)(room / wide) + 1, 1, 4);
    std::vector<V> out;
    for (int i = 0; i < count; i++) {
        float off = count == 1 ? 0 : room * ((float)i / (float)(count - 1) - 0.5f);
        out.push_back(along ? V{off, 0, 0} : V{0, 0, off});
    }
    return out;
}
std::vector<int> cutOut(const std::vector<V>& points, std::vector<int>& corners, V mid, V size) {
    V half = size * 0.5f + V{0.0042f, 0.0042f, 0.0042f};
    auto inside = [&](int i) {
        if (i < 0 || i >= (int)points.size()) return false;
        V d = points[(size_t)i] - mid;
        return std::fabs(d.x) <= half.x && std::fabs(d.y) <= half.y && std::fabs(d.z) <= half.z;
    };
    std::vector<int> out;
    size_t keep = 0;
    for (size_t i = 0; i + 2 < corners.size(); i += 3) {
        if (inside(corners[i]) && inside(corners[i + 1]) && inside(corners[i + 2])) { out.insert(out.end(), {corners[i], corners[i + 1], corners[i + 2]}); continue; }
        for (int k = 0; k < 3; k++) corners[keep++] = corners[i + (size_t)k];
    }
    corners.resize(keep);
    return out;
}

V to(const Pose& p, V in) { return p.at + p.x * in.x + p.y * in.y + p.z * in.z; }
Pose fitted(const Pose& n, const float (&m)[12]) {
    auto way = [&](int c) { return n.x * m[c] + n.y * m[4 + c] + n.z * m[8 + c]; };
    return {to(n, {m[3], m[7], m[11]}), way(0), way(1), way(2)};
}
static V inverse(const Pose& p, V d) {
    V yz = use::cross(p.y, p.z), zx = use::cross(p.z, p.x), xy = use::cross(p.x, p.y);
    float det = use::dot(p.x, yz);
    if (std::fabs(det) < 1e-9f) return {1e6f, 1e6f, 1e6f};
    return V{use::dot(d, yz), use::dot(d, zx), use::dot(d, xy)} * (1 / det);
}
V from(const Pose& p, V at) { return inverse(p, at - p.at); }
V turnInto(const Pose& p, V way) { return inverse(p, way); }

bool hit(const Pose& p, V size, V eye, V way, float range, float& away) {
    V o = from(p, eye) - V{0, size.y / 2, 0}, d = turnInto(p, way);
    float near_ = 0, far_ = range, a[3] = {o.x, o.y, o.z}, w[3] = {d.x, d.y, d.z}, h[3] = {size.x / 2 + 0.03f, size.y / 2 + 0.03f, size.z / 2 + 0.03f};
    for (int i = 0; i < 3; i++) {
        if (std::fabs(w[i]) < 1e-7f) {
            if (std::fabs(a[i]) > h[i]) return false;
            continue;
        }
        float s = (-h[i] - a[i]) / w[i], e = (h[i] - a[i]) / w[i];
        near_ = std::max(near_, std::min(s, e)), far_ = std::min(far_, std::max(s, e));
    }
    return near_ <= far_ ? (away = near_, true) : false;
}
bool touches(const Pose& p, V size, V middle, float radius) {
    V in = from(p, middle) - V{0, size.y / 2, 0}, close{std::clamp(in.x, -size.x / 2, size.x / 2), std::clamp(in.y, -size.y / 2, size.y / 2), std::clamp(in.z, -size.z / 2, size.z / 2)};
    return use::length(to(p, close + V{0, size.y / 2, 0}) - middle) < radius;
}

V thrown(V piece, V blow, V way, float strength, unsigned roll) {
    V out = piece - blow;
    float size = use::length(out);
    out = size > 0.02f ? out * (1 / size) : V{0, 1, 0};
    auto some = [&](int shift) { return (float)((roll >> shift) % 100) / 100 - 0.5f; };
    float push = std::clamp(strength, 0.3f, 6.f);
    return out * (0.9f * push) + way * (1.1f * push) + V{some(0) * 0.8f, 0.7f + some(8) * 0.5f, some(16) * 0.8f};
}
int hitsOf(float strength) { return strength >= 2.5f ? 99 : strength >= 1.3f ? 2 : 1; }

std::string pack(int day, int most, const std::set<int>& broken) {
    std::string bits((size_t)(most + 3) / 4, '0');
    std::vector<int> value(bits.size());
    for (int i : broken)
        if (i >= 0 && i < most) value[(size_t)i / 4] |= 1 << i % 4;
    for (size_t i = 0; i < bits.size(); i++) bits[i] = "0123456789abcdef"[value[i]];
    return std::to_string(day) + "/" + std::to_string(most) + ":" + bits;
}
bool read(const std::string& text, int most, int& day, std::set<int>& broken) {
    auto slash = text.find('/'), colon = text.find(':');
    if (slash == std::string::npos || colon == std::string::npos || colon < slash || std::atoi(text.c_str() + slash + 1) != most || text.size() - colon - 1 != (size_t)(most + 3) / 4) return false;
    std::set<int> all;
    for (size_t i = colon + 1; i < text.size(); i++) {
        char c = text[i];
        int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) return false;
        for (int b = 0; b < 4; b++)
            if (int at = (int)(i - colon - 1) * 4 + b; v >> b & 1 && at < most) all.insert(at);
    }
    return day = std::atoi(text.c_str()), broken = all, true;
}
}
