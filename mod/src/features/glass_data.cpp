#include "glass_break.hpp"
#include <utility>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace panes {
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(Vec3 v) { return std::sqrt(dot(v, v)); }
Vec3 unit(Vec3 v) {
    float l = length(v);
    return l > 1e-9f ? v * (1 / l) : Vec3{0, 1, 0};
}
Quat times(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
Vec3 turned(Quat q, Vec3 v) {
    Vec3 a{q.x, q.y, q.z}, t = cross(a, v) * 2;
    return v + t * q.w + cross(a, t);
}
Vec3 unturned(Quat q, Vec3 v) { return turned({-q.x, -q.y, -q.z, q.w}, v); }

struct Reader {
    const char *at, *end;
    bool ok = true;
    template <class T> T take() {
        T value{};
        if (size_t(end - at) < sizeof(T)) return ok = false, value;
        memcpy(&value, at, sizeof(T));
        at += sizeof(T);
        return value;
    }
    Vec3 vec() {
        float x = take<float>(), y = take<float>(), z = take<float>();
        ok = ok && std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
        return {x, y, z};
    }
    std::string text(size_t n) {
        if (size_t(end - at) < n) return ok = false, "";
        at += n;
        return {at - n, n};
    }
};

static Pane readPane(Reader& r) {
    Pane p;
    p.flags = r.take<uint8_t>();
    p.owner = r.take<uint8_t>();
    p.normal = r.vec();
    p.depth = r.take<float>();
    int rim = r.take<uint8_t>(), skin = r.take<uint16_t>(), tris = r.take<uint16_t>();
    r.ok = r.ok && rim >= 3 && skin <= 4000 && tris <= 8000;
    for (int i = 0; r.ok && i < rim; i++) {
        p.rim.push_back(r.vec());
        float u = r.take<float>(), v = r.take<float>();
        p.uv.push_back({u, v});
    }
    for (int i = 0; r.ok && i < skin; i++) p.skin.push_back(r.vec());
    for (int i = 0; r.ok && i < tris * 3; i++) {
        p.tris.push_back(r.take<uint16_t>());
        r.ok = r.ok && p.tris.back() < skin;
    }
    return p;
}

static Ref readRef(Reader& r, size_t names) {
    Ref f;
    int depth = r.take<uint8_t>();
    f.slot = r.take<uint8_t>();
    f.materials = r.take<uint8_t>();
    f.moves = r.take<uint8_t>() != 0;
    f.at = r.vec();
    for (int i = 0; r.ok && i < depth; i++) {
        Step s = r.take<Step>();
        r.ok = r.ok && s.name < names;
        f.path.push_back(s);
    }
    r.ok = r.ok && depth > 0;
    return f;
}

bool parse(const std::vector<char>& file, Data& out) {
    Reader r{file.data(), file.data() + file.size()};
    if (r.text(4) != "LGLS" || r.take<uint32_t>() != 1) return false;
    uint32_t names = r.take<uint32_t>();
    for (uint32_t i = 0; r.ok && i < names; i++) out.names.push_back(r.text(r.take<uint8_t>()));
    uint32_t groups = r.take<uint32_t>();
    for (uint32_t i = 0; r.ok && i < groups; i++) {
        Group g;
        int refs = r.take<uint8_t>(), count = r.take<uint8_t>();
        g.centre = r.vec();
        g.radius = r.take<float>();
        for (int k = 0; r.ok && k < refs; k++) g.refs.push_back(readRef(r, names));
        for (int k = 0; r.ok && k < count; k++) {
            g.panes.push_back(readPane(r));
            r.ok = r.ok && g.panes.back().owner < refs;
        }
        out.groups.push_back(std::move(g));
    }
    uint32_t moulds = r.take<uint32_t>();
    for (uint32_t i = 0; r.ok && i < moulds; i++) {
        Mould m;
        uint16_t name = r.take<uint16_t>();
        if (name >= names) return false;
        m.mesh = out.names[name];
        m.vertices = r.take<int32_t>();
        int slots = r.take<uint8_t>(), count = r.take<uint8_t>();
        for (int k = 0; r.ok && k < slots; k++) m.slots.push_back(r.take<uint8_t>());
        for (int k = 0; r.ok && k < count; k++) m.panes.push_back(readPane(r));
        out.moulds.push_back(std::move(m));
    }
    uint32_t print = 2166136261u;
    for (unsigned char c : file) print = (print ^ c) * 16777619u;
    out.print = print;
    return r.ok && r.at == r.end;
}

static Data& store();
const Data& data() {
    return store();
}

void letThrough(const std::vector<std::pair<int, int>>& panes) {
    for (auto [g, k] : panes)
        if (g >= 0 && g < (int)store().groups.size() && k >= 0 && k < (int)store().groups[g].panes.size()) store().groups[g].panes[k].flags |= Open;
}

static Data& store() {
    static Data loaded = [] {
        Data d;
        std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"glass" / L"windows.bin", std::ios::binary);
        std::vector<char> file((std::istreambuf_iterator<char>(in)), {});
        if (file.empty() || !parse(file, d)) {
            logf("glass: assets/glass/windows.bin is missing or broken, windows stay whole");
            return Data{};
        }
        logf("glass: %d window groups, %d shapes for vehicles and furniture", (int)d.groups.size(), (int)d.moulds.size());
        return d;
    }();
    return loaded;
}

Vec3 Flat::at(cut::P p, float out) const { return origin + u * p.x + v * p.y + n * (lift(p) + out); }

cut::P Flat::flatten(Vec3 p) const {
    Vec3 d = p - origin;
    return {dot(d, u), dot(d, v)};
}

float Flat::lift(cut::P p) const {
    float best = -1e30f, height = 0;
    for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        Vec3 a = skin[tris[i]], b = skin[tris[i + 1]], c = skin[tris[i + 2]];
        float whole = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::fabs(whole) < 1e-9f) continue;
        float s = ((b.x - p.x) * (c.y - p.y) - (b.y - p.y) * (c.x - p.x)) / whole;
        float t = ((c.x - p.x) * (a.y - p.y) - (c.y - p.y) * (a.x - p.x)) / whole;
        float w = 1 - s - t, least = std::min({s, t, w});
        if (least <= best) continue;
        best = least;
        float x = std::max(s, 0.f), y = std::max(t, 0.f), z = std::max(w, 0.f);
        height = (a.z * x + b.z * y + c.z * z) / (x + y + z);
        if (least >= 0) break;
    }
    return height;
}

Flat flatten(const Pane& pane, Vec3 scale) {
    auto sized = [&](Vec3 p) { return Vec3{p.x * scale.x, p.y * scale.y, p.z * scale.z}; };
    auto safe = [](float s) { return std::fabs(s) < 1e-6f ? 1e-6f : s; };
    Flat f;
    bool mirrored = scale.x * scale.y * scale.z < 0;
    f.n = unit({pane.normal.x / safe(scale.x), pane.normal.y / safe(scale.y), pane.normal.z / safe(scale.z)});
    if (dot(f.n, f.n) < 0.5f) f.n = {0, 0, 1};
    f.depth = pane.depth;
    f.origin = sized(pane.rim[0]);
    Vec3 up = std::fabs(f.n.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    f.v = unit(up - f.n * dot(up, f.n));
    f.u = cross(f.v, f.n);
    for (Vec3 p : pane.rim) f.rim.push_back(f.flatten(sized(p)));
    f.uv = pane.uv;
    if (mirrored) std::reverse(f.rim.begin(), f.rim.end()), std::reverse(f.uv.begin(), f.uv.end());
    for (Vec3 p : pane.skin) {
        Vec3 q = sized(p);
        cut::P flat = f.flatten(q);
        f.skin.push_back({flat.x, flat.y, dot(q - f.origin, f.n)});
    }
    f.tris = pane.tris;
    if (mirrored)
        for (size_t i = 0; i + 2 < f.tris.size(); i += 3) std::swap(f.tris[i], f.tris[i + 1]);
    return f;
}
}
