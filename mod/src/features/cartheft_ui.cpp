#include "cartheft.hpp"
#include "hook.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace cartheft {
using namespace ui;

static unsigned shade(Colour c, float light) {
    static constexpr unsigned base[] = {0xB3211C, 0x1F4FB0, 0xD9A916, 0x2C8A3A, 0x1E1E20, 0xD8D6CF};
    unsigned rgb = base[(int)c], out = 0;
    for (int i = 0; i < 3; i++) {
        float v = (float)(rgb >> (i * 8) & 255);
        v = light >= 0 ? v + (255 - v) * light : v * (1 + light);
        out |= (unsigned)std::clamp(v, 0.f, 255.f) << (i * 8);
    }
    return out;
}

static void centred(ImDrawList* d, ImVec2 at, const std::string& text, float px, unsigned rgb, float a) {
    ImVec2 size = measure(text.c_str(), px);
    d->AddText(semi, em(px), {at.x - size.x / 2, at.y - size.y / 2}, tone(rgb, a), text.c_str());
}

struct Strand { ImVec2 p[4]; };
static ImVec2 along(const Strand& s, float t) {
    float u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, e = t * t * t;
    return {s.p[0].x * a + s.p[1].x * b + s.p[2].x * c + s.p[3].x * e, s.p[0].y * a + s.p[1].y * b + s.p[2].y * c + s.p[3].y * e};
}

static void cable(ImDrawList* d, const Strand& s, Colour c, float wide, float shown, bool lit) {
    auto line = [&](float dx, float dy, unsigned rgb, float a, float w) {
        d->AddBezierCubic({s.p[0].x + dx, s.p[0].y + dy}, {s.p[1].x + dx, s.p[1].y + dy}, {s.p[2].x + dx, s.p[2].y + dy}, {s.p[3].x + dx, s.p[3].y + dy}, tone(rgb, a * shown), w, 40);
    };
    line(3 * G, 6 * G, 0x000000, 0.45f, wide * 1.15f);
    if (lit) line(0, 0, 0xFFFFFF, 0.55f, wide + 5 * G);
    for (int i = 0; i < 6; i++) {
        float k = (float)i / 5;
        line(-wide * 0.16f * k, -wide * 0.2f * k, shade(c, -0.55f + 0.62f * k), 1, wide * (1 - 0.72f * k));
    }
    line(-wide * 0.2f, -wide * 0.25f, shade(c, 0.6f), 0.55f, wide * 0.1f);
}

static void copper(ImDrawList* d, ImVec2 at, float wide, float shown, float lean) {
    static constexpr unsigned tones[] = {0x7A3E1C, 0xC77A3F, 0xE8A766, 0xB0662F, 0x8C4A22};
    for (int i = 0; i < 9; i++) {
        float x = ((float)i - 4) / 4.5f * wide * 0.42f, end = (float)(13 + i * 7 % 5) * G, bend = x * 0.5f + lean * G;
        d->AddBezierCubic({at.x + x, at.y}, {at.x + x, at.y + end * 0.4f}, {at.x + bend, at.y + end * 0.7f}, {at.x + bend * 1.3f, at.y + end}, tone(tones[i % 5], shown), 1.6f * G, 8);
    }
}

static void spark(ImDrawList* d, ImVec2 at, float age, int seed, float shown) {
    if (age > 0.45f) return;
    float fade = 1 - age / 0.45f;
    for (int i = 0; i < 5; i++) d->AddCircleFilled(at, (34 - i * 6) * G * fade, tone(i > 3 ? 0xFFFFFF : 0x9CC8FF, shown * 0.12f * fade * (float)(i + 1)), 24);
    unsigned r = (unsigned)seed * 7919u + 17;
    for (int i = 0; i < 26; i++) {
        r = r * 1664525u + 1013904223u;
        float a = (float)(r >> 8 & 1023) / 163.f, fast = 70 + (float)(r >> 18 & 255), t = age, x = std::cos(a) * fast * t, y = std::sin(a) * fast * t + 260 * t * t;
        float bx = std::cos(a) * fast * std::max(0.f, t - 0.03f), by = std::sin(a) * fast * std::max(0.f, t - 0.03f) + 260 * (t - 0.03f) * (t - 0.03f);
        d->AddLine({at.x + bx * G, at.y + by * G}, {at.x + x * G, at.y + y * G}, tone(i % 3 ? 0xFFC873 : 0xFFF3D6, shown * fade), 1.5f * G);
    }
}

void wirePanel(const View& v, float shown) {
    static int seen = -1;
    static float age = 9;
    static ImVec2 where;
    const Wiring& w = v.wiring;
    float wide = 560, high = 470, now = (float)ImGui::GetTime();
    gamePanel("wires", "Ignition wires", wide, high, shown, Look::Red);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 a = inside(24, 84), b = inside(wide - 24, 372);
    d->AddRectFilledMultiColor(a, b, tone(0x26272A, shown), tone(0x1D1E20, shown), tone(0x0D0D0E, shown), tone(0x131315, shown));
    d->PushClipRect(a, b, true);
    for (int i = 0; i < 26; i++) {
        float x = a.x + (float)i * 22 * G;
        d->AddLine({x, a.y}, {x - 60 * G, b.y}, tone(0xFFFFFF, 0.012f * shown), 5 * G);
    }
    ImVec2 lo = inside(70, 92), hi = inside(wide - 70, 134);
    d->AddRectFilled({lo.x + 3 * G, lo.y + 6 * G}, {hi.x + 3 * G, hi.y + 8 * G}, tone(0x000000, 0.5f * shown), 7 * G);
    d->AddRectFilled(lo, hi, tone(0x2F3033, shown), 6 * G);
    d->AddRectFilledMultiColor({lo.x + 4 * G, lo.y + 3 * G}, {hi.x - 4 * G, lo.y + 20 * G}, tone(0x56585D, shown), tone(0x56585D, shown), tone(0x38393D, shown), tone(0x38393D, shown));
    for (int i = 0; i < wires; i++) {
        float x = lo.x + (hi.x - lo.x) * ((float)i + 0.5f) / wires;
        d->AddRectFilled({x - 17 * G, lo.y + 22 * G}, {x + 17 * G, hi.y + 3 * G}, tone(0x121214, shown), 3 * G);
        d->AddRect({x - 17 * G, lo.y + 22 * G}, {x + 17 * G, hi.y + 3 * G}, tone(0x5A5C61, 0.6f * shown), 3 * G);
    }
    ImVec2 mouse = ImGui::GetIO().MousePos, joint = inside(wide / 2, 322);
    bool inside_ = ImGui::IsWindowHovered() && shown > 0.9f && !w.over();
    std::array<Strand, wires> s;
    int over = -1;
    float best = 16 * G;
    for (int i = 0; i < wires; i++) {
        float x = lo.x + (hi.x - lo.x) * ((float)i + 0.5f) / wires, sway = std::sin(now * 1.3f + (float)i * 1.9f) * 3 * G, end = (float)(292 + (i * 37) % 31);
        ImVec2 tip{x + (float)((i * 53) % 29 - 14) * G + sway, inside(0, end).y};
        if (w.bare[(size_t)i]) tip = {joint.x + (w.order[(size_t)i] == w.power ? -7.f : 7.f) * G, joint.y - 14 * G};
        else if (w.first == i) tip.y += 10 * G;
        s[(size_t)i] = {{{x, hi.y}, {x + (float)(i % 2 ? 16 : -14) * G, hi.y + 70 * G}, {tip.x + (float)(i % 2 ? -18 : 20) * G, tip.y - 70 * G}, tip}};
        for (int k = 0; inside_ && !w.bare[(size_t)i] && k <= 24; k++)
            if (ImVec2 p = along(s[(size_t)i], (float)k / 24); std::hypot(p.x - mouse.x, p.y - mouse.y) < best) best = std::hypot(p.x - mouse.x, p.y - mouse.y), over = i;
    }
    for (int i = 0; i < wires; i++) {
        ImVec2 tip = s[(size_t)i].p[3];
        copper(d, {tip.x, tip.y - 2 * G}, 13 * G, shown, w.bare[(size_t)i] ? (w.order[(size_t)i] == w.power ? 9.f : -9.f) : 0);
        cable(d, s[(size_t)i], w.order[(size_t)i], 13 * G, shown, over == i || w.first == i);
    }
    bool starting = w.part == Part::Starter;
    if (starting || w.part == Part::Running)
        for (int i = 0; i < 7; i++) {
            float y = joint.y - 8 * G + (float)i * 3.4f * G;
            d->AddBezierCubic({joint.x - 7 * G, y}, {joint.x - 2 * G, y + 4 * G}, {joint.x + 2 * G, y - 3 * G}, {joint.x + 7 * G, y + 2 * G}, tone(i % 2 ? 0xE8A766 : 0xA85F2C, shown), 2.4f * G, 8);
        }
    if (v.pulse != seen) {
        if (seen >= 0) age = 0, where = over >= 0 ? along(s[(size_t)over], 1) : joint;
        seen = v.pulse;
    }
    bool down = starting && shown > 0.9f && hook::focused() && ((GetAsyncKeyState(VK_SPACE) & 0x8000) || (ImGui::IsWindowHovered() && mouse.y < b.y && mouse.y > a.y && ImGui::IsMouseDown(0)));
    if (down && std::fmod(now, 0.09f) < 0.03f) spark(d, joint, 0.05f + std::fmod(now * 3, 0.2f), (int)(now * 30), shown);
    spark(d, where, age, seen, shown);
    age += ImGui::GetIO().DeltaTime;
    d->PopClipRect();
    d->AddRect(a, b, tone(0x000000, 0.6f * shown), 0, 0, 2 * G);
    hold(down);
    if (inside_ && over >= 0 && ImGui::IsMouseClicked(0)) pick(over);
    std::string help = w.part == Part::Running ? "It runs" : w.part == Part::Fried ? "The wiring is burnt" : starting ? "Hold left mouse to turn the starter, let go when it catches" : w.first < 0 ? std::string("Click the ") + nameOf(w.power) + " and the " + nameOf(w.hot) + " wire to twist them" : std::string("Now click the other wire");
    centred(d, inside(wide / 2, 392), help, 15, w.part == Part::Running ? 0x54E717 : w.part == Part::Fried ? 0xFF6161 : 0xFFFFFF, shown);
    if (starting) {
        ImVec2 p = inside(wide / 2 - 130, 410);
        float all = w.catchAt + w.slack, at = std::min(1.f, w.spin / all), from = w.catchAt / all;
        d->AddRectFilled(p, {p.x + 260 * G, p.y + 9 * G}, tone(0xFFFFFF, 0.16f * shown));
        d->AddRectFilled({p.x + 260 * G * from, p.y}, {p.x + 260 * G, p.y + 9 * G}, tone(0x3BB727, 0.6f * shown));
        d->AddRectFilled(p, {p.x + 260 * G * at, p.y + 9 * G}, tone(0xFFFFFF, 0.9f * shown));
    }
    centred(d, inside(wide / 2, 436), std::to_string(w.misses) + " of " + std::to_string(mistakes) + " mistakes" + (v.alarm > 0 ? ", the alarm is on" : ""), 13, w.misses || v.alarm > 0 ? 0xFF6161 : 0xBCBCBC, shown);
    ImGui::SetCursorScreenPos(inside(wide - 114, high - 42));
    if (ui::press("Leave", {96 * G, 30 * G}, Press::Plain)) stopLooking();
    endGamePanel();
}
}
