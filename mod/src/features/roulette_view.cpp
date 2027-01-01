#include "roulette_view.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace roulette {
static constexpr float pi = 3.14159265f, degree = pi / 180;
Measures made;

bool readMeasures(std::istream& in, Measures& out) {
    Measures m;
    const std::pair<const char*, std::vector<float*>> rows[] = {
        {"table", {&m.halfLong, &m.halfDeep, &m.turn}}, {"cloth", {&m.clothHigh, &m.clothLeft, &m.clothBack, &m.cell, &m.row}},
        {"wheel", {&m.wheelX, &m.wheelZ, &m.wheelHigh, &m.wheelTurn}}, {"track", {&m.track, &m.trackHigh}}, {"pocket", {&m.pocket, &m.pocketHigh}},
        {"croupier", {&m.croupierX, &m.croupierZ, &m.railHigh}}};
    size_t found = 0;
    for (std::string line, name; std::getline(in, line);) {
        std::istringstream s(line);
        s >> name;
        for (auto& [key, values] : rows) {
            if (name != key) continue;
            for (float* v : values)
                if (!(s >> *v) || !std::isfinite(*v) || std::fabs(*v) > 400) return false;
            found++;
        }
    }
    bool good = found == std::size(rows) && m.cell > 0.02f && m.row > 0.02f && m.halfLong > 0.4f && m.halfDeep > 0.2f && m.pocket > 0.02f && m.track > m.pocket;
    if (good) out = m;
    return good;
}

float dot(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P3 cross(P3 a, P3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(P3 a) { return std::sqrt(dot(a, a)); }
P3 unit(P3 a) {
    float l = length(a);
    return l < 1e-6f ? P3{0, 0, 1} : a * (1 / l);
}
P3 mix(P3 a, P3 b, float part) { return a + (b - a) * part; }
float ease(float p) {
    p = std::clamp(p, 0.f, 1.f);
    return p * p * (3 - 2 * p);
}

P3 onTable(float u, float v) { return {made.clothLeft + (u + 1) * made.cell, 0, made.clothBack - v * made.row}; }
bool clothUnits(P3 at, float& u, float& v) {
    u = (at.x - made.clothLeft) / made.cell - 1, v = (made.clothBack - at.z) / made.row;
    return u >= -1 && u < 13 && v >= 0 && v < 4.6f;
}
P3 spotPlace(int spot) {
    const Spot& s = spots()[(size_t)spot];
    return onTable(s.x, s.y);
}

static const std::vector<P3>& slotsOf(int spot) {
    static std::vector<std::vector<P3>> all;
    static float cell, row, left, back;
    if (all.empty() || cell != made.cell || row != made.row || left != made.clothLeft || back != made.clothBack) {
        cell = made.cell, row = made.row, left = made.clothLeft, back = made.clothBack;
        all.assign(spots().size(), {});
        float apart = 2 * (chipRadius + chipSway) + 0.0002f, edge = chipRadius + chipSway;
        std::vector<P3> taken;
        for (int i = 0; i < (int)spots().size(); i++) taken.push_back(spotPlace(i));
        for (size_t i = 0; i < spots().size(); i++) {
            const Spot& s = spots()[i];
            float wide = 0.5f, high = 0.5f;
            if (s.kind >= Kind::Split && s.kind <= Kind::Line) continue;
            if (s.numbers == 1) high = 1.5f;
            if (s.kind == Kind::Dozen) wide = 2, high = 0.4f;
            if (s.kind >= Kind::Red) wide = 1, high = 0.4f;
            std::vector<std::pair<float, P3>> free;
            for (int u = -8; u <= 8; u++)
                for (int v = -6; v <= 6; v++) {
                    float du = (float)u / 4, dv = (float)v / 4;
                    if ((wide - std::fabs(du)) * cell < edge || (high - std::fabs(dv)) * row < edge) continue;
                    free.push_back({std::hypot(du * cell, dv * row), onTable(s.x + du, s.y + dv)});
                }
            std::stable_sort(free.begin(), free.end(), [](auto& a, auto& b) { return a.first < b.first - 1e-5f; });
            for (auto& [away, p] : free)
                if (all[i].size() < 6 && std::none_of(taken.begin(), taken.end(), [&, at = p](P3 o) { return length(o - at) < apart; })) all[i].push_back(p), taken.push_back(p);
        }
    }
    return all[(size_t)spot];
}
int sideSlots(int spot) { return spot < 0 || spot >= (int)spots().size() ? 0 : (int)slotsOf(spot).size(); }
P3 sidePlace(int spot, int slot) { return slotsOf(spot)[(size_t)slot]; }

P3 croupierPost(float scale) { return {made.croupierX, 0, std::max(made.croupierZ, made.halfDeep + 0.23f / scale)}; }
std::vector<P3> standing(int desk, float scale) {
    float off = 0.34f / scale, step = 0.58f / scale;
    if (desk) return {{made.halfLong - 0.22f, 0, -made.halfDeep - off}, {-made.halfLong - off, 0, 0}};
    std::vector<P3> out;
    for (float z : {-0.5f, 0.5f}) out.push_back({made.halfLong + off, 0, z * step});
    for (float x = made.halfLong - 0.12f; x > made.croupierX + 0.72f / scale; x -= step) out.push_back({x, 0, made.halfDeep + 0.48f / scale});
    return out;
}

static P3 turned(P3 v, float yaw) {
    float s = std::sin(yaw * degree), c = std::cos(yaw * degree);
    return {v.x * c + v.z * s, v.y, v.z * c - v.x * s};
}
P3 Desk3::wayOut(P3 way) const { return turned(way, yaw); }
P3 Desk3::wayIn(P3 way) const { return turned(way, -yaw); }
P3 Desk3::out(P3 local) const { return at + P3{0, made.clothHigh, 0} + turned(local * scale, yaw); }
P3 Desk3::in(P3 world) const { return turned(world - at - P3{0, made.clothHigh, 0}, -yaw) * (1 / scale); }

struct Axes { P3 right, up, ahead; };
static Axes axes(const Eye& e) {
    P3 f = ahead(e), r{std::cos(e.yaw * degree), 0, -std::sin(e.yaw * degree)};
    return {r, cross(f, r), f};
}
P3 ahead(const Eye& e) {
    float y = e.yaw * degree, p = e.pitch * degree;
    return {std::sin(y) * std::cos(p), -std::sin(p), std::cos(y) * std::cos(p)};
}
P3 through(const Eye& e, float aspect, float sx, float sy) {
    Axes a = axes(e);
    float high = std::tan(e.field * degree / 2);
    return unit(a.ahead + a.right * ((sx * 2 - 1) * high * aspect) + a.up * ((1 - sy * 2) * high));
}
bool seen(const Eye& e, float aspect, P3 point, float& sx, float& sy) {
    Axes a = axes(e);
    P3 to = point - e.at;
    float deep = dot(to, a.ahead), high = std::tan(e.field * degree / 2);
    if (deep < 0.02f) return false;
    sx = 0.5f + dot(to, a.right) / (deep * high * aspect) / 2;
    sy = 0.5f - dot(to, a.up) / (deep * high) / 2;
    return true;
}
Eye between(const Eye& a, const Eye& b, float part) {
    float e = ease(part);
    return {mix(a.at, b.at, e), a.yaw + std::remainder(b.yaw - a.yaw, 360.f) * e, a.pitch + (b.pitch - a.pitch) * e, a.field + (b.field - a.field) * e};
}
Eye looking(P3 from, P3 to, float field) {
    P3 way = unit(to - from);
    return {from, std::atan2(way.x, way.z) / degree, -std::asin(std::clamp(way.y, -1.f, 1.f)) / degree, field};
}

Eye clothEye(float aspect, float top, float bottom) {
    static constexpr float pitch = 61, field = 40, side = 0.045f;
    P3 corners[] = {onTable(-1, 0), onTable(13, 0), onTable(-1, 4.6f), onTable(13, 4.6f)};
    P3 middle = onTable(6, 2.3f);
    Eye e{{}, 0, pitch, field};
    P3 way = ahead(e);
    float closest = 0.6f, furthest = 4;
    for (int i = 0; i < 24; i++) {
        float away = (closest + furthest) / 2, shift = 0, low = 0, high = 1, left = 1;
        for (int k = 0; k < 12; k++) {
            e.at = middle + P3{0, 0, shift} - way * away;
            low = 1, high = 0, left = 1;
            for (P3 c : corners) {
                float x = 0, y = 0;
                seen(e, aspect, c, x, y);
                low = std::min(low, y), high = std::max(high, y), left = std::min({left, x, 1 - x});
            }
            shift += ((top + 1 - bottom) / 2 - (low + high) / 2) * away * 0.8f;
        }
        bool fits = low >= top + 0.012f && high <= 1 - bottom - 0.012f && left >= side;
        (fits ? furthest : closest) = away;
    }
    return e;
}

Eye wheelEye(float aspect, const Sample& ball, float closer) {
    P3 follow{std::cos(ball.angle) * ball.radius * 0.1f, 0, std::sin(ball.angle) * ball.radius * 0.1f};
    float away = (1.2f - 0.2f * ease(closer)) * std::max(1.f, 1.45f / aspect);
    P3 aim = P3{made.wheelX + 0.03f, made.wheelHigh - 0.02f, made.wheelZ - 0.02f} + follow;
    return looking(P3{made.wheelX + 0.03f, made.wheelHigh, made.wheelZ - 0.02f} + P3{0.10f, 0.70f, -0.71f} * away + follow * 0.4f, aim, 40);
}

int spotUnder(const Eye& e, float aspect, float sx, float sy) {
    P3 way = through(e, aspect, sx, sy);
    if (way.y > -0.01f || e.at.y <= 0) return -1;
    float u = 0, v = 0;
    return clothUnits(e.at + way * (-e.at.y / way.y), u, v) ? spotAt(u, v) : -1;
}

Ask Hold::step(const Signs& s) {
    if (!s.wanted) spent = false;
    if (!on) {
        if (!s.wanted || spent || !s.camera || !s.healthy) return Ask::Nothing;
        on = true;
        return Ask::Take;
    }
    if (s.wanted && s.camera && s.mine && s.healthy) return Ask::Move;
    on = false, spent = s.wanted;
    return s.camera && s.mine && s.healthy ? Ask::GiveBack : Ask::LetGo;
}

static constexpr float stay = 2.4f, back = 0.8f, markAt = 2.9f, clearAt = 3.5f;
float roundLength(float landed) { return landed + clearAt + clearLength; }
Moment momentAt(bool spinning, float since, float landed) {
    if (!spinning || since >= roundLength(landed)) return {};
    Moment m;
    m.wheel = std::min(ease((since + leadIn) / 0.8f), 1 - ease((since - landed - stay) / back));
    m.sign = std::min(ease((since - landed - 0.3f) / 0.3f), 1 - ease((since - landed - stay) / 0.35f));
    m.marker = ease((since - landed - markAt) / 0.35f);
    if (since < letGo) m.stage = Stage::Throwing, m.part = (since + leadIn) / leadIn;
    else if (since < landed + stay) m.stage = Stage::Rolling, m.part = std::min(1.f, since / landed);
    else if (since < landed + clearAt) m.stage = Stage::Shown, m.part = (since - landed - stay) / (clearAt - stay);
    else m.stage = Stage::Clearing, m.part = (since - landed - clearAt) / clearLength;
    return m;
}

P3 ballAt(const Sample& s) {
    float part = (s.radius - pocketRadius) / (trackRadius - pocketRadius), r = made.pocket + (made.track - made.pocket) * part;
    float grow = made.track / trackRadius, low = bowl(pocketRadius), high = bowl(trackRadius);
    float ground = bowl(s.radius), as = made.pocketHigh + (made.trackHigh - made.pocketHigh) * (ground - low) / (high - low);
    float a = s.angle;
    return {made.wheelX + std::cos(a) * r, made.wheelHigh + as + (s.height - ground + ballRadius) * grow, made.wheelZ + std::sin(a) * r};
}
P3 trackPoint(float angle) { return ballAt({0, angle, trackRadius, bowl(trackRadius)}); }

P3 shoulderOf(const Croupier& c, float scale, float hand) {
    static constexpr float back[] = {0.1042f, 0.1216f, 0.139f, 0.1395f}, hips = 1.056f, half = 0.1497f;
    P3 at = croupierPost(scale) * scale + P3{0, hips - made.clothHigh, 0};
    for (int i = 0; i < 4; i++) {
        float tip = c.lean * (float)i / 3 * degree;
        at = at + turned({0, back[i] * std::cos(tip), -back[i] * std::sin(tip)}, c.twist * (float)i / 3);
    }
    return at + turned({-half * hand, 0, 0}, c.twist);
}
static float missing(const Croupier& c, float scale) {
    return std::max(length(c.right * scale - shoulderOf(c, scale, 1)), length(c.left * scale - shoulderOf(c, scale, -1))) - (armLong + palmLong - 0.012f);
}

static Croupier handsAt(const Moment& m, float since, float angle, float breath) {
    Croupier c;
    float sway = std::sin(breath * 1.3f) * 0.004f;
    float rail = made.railHigh;
    P3 restR{made.croupierX - 0.12f, rail + 0.09f + sway, made.halfDeep + 0.07f}, restL{made.croupierX + 0.13f, rail + 0.09f + sway, made.halfDeep + 0.07f};
    c.right = restR, c.left = restL, c.lean = 4 + std::sin(breath * 0.9f), c.holds = m.stage == Stage::Betting;
    if (m.stage == Stage::Throwing || (m.stage == Stage::Rolling && since < 1.2f)) {
        float t = since + leadIn, from = std::min(angle + 0.55f, std::max(angle + 0.1f, 2.15f));
        P3 ready = trackPoint(from) + P3{0, 0.05f, 0.02f}, end = trackPoint(angle - 0.5f) + P3{0, 0.13f, 0.03f};
        c.holds = since < letGo;
        if (t < 0.75f) c.right = mix(restR, ready, ease(t / 0.75f)) + P3{0, 0.10f * std::sin(pi * std::clamp(t / 0.75f, 0.f, 1.f)), 0};
        else if (since < letGo) {
            float p = std::clamp((since + 0.5f) / 0.5f, 0.f, 1.f);
            p *= p;
            c.right = trackPoint(from + (angle - from) * p) + P3{0, 0.05f - 0.015f * p, 0.02f * (1 - p)};
        } else if (since < 0.25f) c.right = mix(trackPoint(angle) + P3{0, 0.035f, 0}, end, ease(since / 0.25f));
        else c.right = mix(end, restR, ease((since - 0.25f) / 0.95f));
        float lean = std::min(ease(t / 0.8f), 1 - ease((since - 0.25f) / 0.9f));
        c.lean += 13 * lean, c.twist = 8 * lean, c.head = 12 * lean;
        float over = std::min(ease(t / 0.45f), 1 - ease((t - 0.95f) / 0.55f));
        P3 first{made.wheelX + 0.38f, 0.16f, 0.48f}, last{made.wheelX + 0.52f, 0.16f, 0.46f};
        c.left = mix(restL, mix(first, last, ease((t - 0.35f) / 0.6f)), over);
    } else if (m.stage == Stage::Rolling) c.head = 14 * std::min(1.f, (since - 1.2f) * 2);
    else if (m.stage == Stage::Clearing) {
        float t = m.part * clearLength;
        P3 out{made.wheelX + 0.42f, 0.09f, 0.50f}, home{made.wheelX + 0.28f, 0.09f, 0.52f};
        float go = std::min(ease(t / 0.45f), 1 - ease((t - 1.1f) / 0.5f));
        c.left = mix(restL, mix(out, home, ease((t - 0.3f) / 0.7f)), go);
        c.lean += 9 * go, c.twist = -7 * go, c.head = 6 * go;
    }
    return c;
}

Croupier croupierAt(const Moment& m, float since, float angle, float breath, float scale) {
    Croupier c = handsAt(m, since, angle, breath);
    if (missing(c, scale) <= 0) return c;
    float low = c.lean, high = mostLean;
    for (int i = 0; i < 14; i++) {
        c.lean = (low + high) / 2;
        (missing(c, scale) > 0 ? low : high) = c.lean;
    }
    return c.lean = high, c;
}

P3 ballBefore(float since, float angle, P3 hand, bool held) {
    P3 start = trackPoint(angle);
    if (held) return mix(hand, start, ease((since + 0.12f) / 0.12f));
    P3 notch{made.croupierX, made.railHigh - 0.0105f, made.halfDeep - 0.06f};
    float p = std::clamp((since + 0.55f) / 0.55f, 0.f, 1.f);
    P3 run = trackPoint(angle + 0.9f * (1 - p));
    return mix(notch, run, ease(p * 1.25f)) + P3{0, 0.16f * std::sin(pi * p), 0};
}

Arm reach(P3 shoulder, P3 hand, float upper, float fore, P3 elbowWay) {
    P3 to = hand - shoulder, way = unit(to);
    float away = std::clamp(length(to), std::fabs(upper - fore) + 0.01f, (upper + fore) * 0.995f);
    float along = (upper * upper - fore * fore + away * away) / (2 * away), out = std::sqrt(std::max(0.f, upper * upper - along * along));
    P3 side = unit(elbowWay - way * dot(elbowWay, way));
    P3 elbow = way * along + side * out;
    return {unit(elbow), unit(way * away - elbow)};
}

std::vector<int> lit(int spot) {
    std::vector<int> out;
    if (spot < 0) return out;
    const Spot& s = spots()[(size_t)spot];
    for (int i = 0; i < 37; i++)
        if (s.numbers & spots()[(size_t)i].numbers) out.push_back(i);
    if (s.kind >= Kind::Column) out.push_back(spot);
    return out;
}
}
