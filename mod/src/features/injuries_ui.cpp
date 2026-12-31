#include "injuries.hpp"
#include "module.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <chrono>
#include <mutex>

namespace injuries {
using Clock = std::chrono::steady_clock;
static std::mutex lock;
static View shared;
static Clock::time_point changedAt;
static float seen = 0;
static constexpr unsigned grey = 0x9A9A9A, red = 0xD0453B, amber = 0xD9A441, white = 0xFFFFFF;

void show(View view) {
    std::lock_guard hold(lock);
    shared = std::move(view);
}

void changed() {
    std::lock_guard hold(lock);
    changedAt = Clock::now();
}

static unsigned colorOf(const Wound& w) { return !w.on() ? grey : w.treated ? amber : red; }

static void limb(ImDrawList* d, ImVec2 a, ImVec2 b, float thick, unsigned color, float alpha) {
    ImU32 c = ui::tone(color, alpha);
    d->AddLine(a, b, c, thick);
    d->AddCircleFilled(a, thick / 2, c, 16);
    d->AddCircleFilled(b, thick / 2, c, 16);
}

static void doll(ImDrawList* d, ImVec2 at, float u, const Body& b, float alpha) {
    auto p = [&](float x, float y) { return ImVec2{at.x + x * u, at.y + y * u}; };
    const Wound* w = b.wounds;
    unsigned chest = w[Ribs].on() ? colorOf(w[Ribs]) : colorOf(w[Bruise]);
    d->AddCircleFilled(p(20, 7), 5.5f * u, ui::tone(grey, alpha), 24);
    d->AddRectFilled(p(13, 15), p(27, 35), ui::tone(chest, alpha), 4 * u);
    limb(d, p(9.5f, 18), p(6.5f, 34), 4.6f * u, colorOf(w[Arm]), alpha);
    limb(d, p(30.5f, 18), p(33.5f, 34), 4.6f * u, grey, alpha);
    limb(d, p(16.2f, 38), p(15.2f, 57), 5.4f * u, grey, alpha);
    limb(d, p(23.8f, 38), p(24.8f, 57), 5.4f * u, colorOf(w[Leg]), alpha);
    if (!w[Bleeding].on()) return;
    ImVec2 drop = p(36, 6);
    d->AddCircleFilled(drop, 3.4f * u, ui::tone(red, alpha), 20);
    d->AddTriangleFilled({drop.x - 3.1f * u, drop.y - 1.4f * u}, {drop.x, drop.y - 8 * u}, {drop.x + 3.1f * u, drop.y - 1.4f * u}, ui::tone(red, alpha));
}

static std::string stateOf(const Body& b, int k) {
    const Wound& w = b.wounds[k];
    if (!w.treated) return k == Arm || k == Leg ? "needs a splint" : k == Bruise ? remaining(w, Bruise) : "needs a bandage";
    return (k == Arm || k == Leg ? "splinted, " : "bandaged, ") + remaining(w, (Kind)k);
}

static void lines(ImDrawList* d, ImVec2 at, const Body& b, float alpha) {
    auto line = [&](const std::string& name, const std::string& state, unsigned color) {
        ImVec2 size = ui::measure(name.c_str(), 13);
        d->AddText(ui::semi, ui::em(13), at, ui::tone(color, alpha), name.c_str());
        d->AddText(ui::semi, ui::em(13), {at.x + size.x + 7 * ui::G, at.y}, ui::tone(0xC8C8C8, alpha), state.c_str());
        at.y += 17 * ui::G;
    };
    for (int k : {Bleeding, Leg, Arm, Ribs, Bruise})
        if (b.wounds[k].on()) line(courses[k].name, stateOf(b, k), colorOf(b.wounds[k]));
    if (b.pills > 0) line("Painkillers", remaining({b.pills, false}, Bruise), white);
}

static float widest(const Body& b) {
    float most = 0;
    for (int k = 0; k < KindCount; k++)
        if (b.wounds[k].on()) most = std::max(most, ui::measure(courses[k].name, 13).x + ui::measure(stateOf(b, k).c_str(), 13).x);
    if (b.pills > 0) most = std::max(most, ui::measure("Painkillers 23h", 13).x);
    return most + 7 * ui::G;
}

static void status(const View& v, float age) {
    ImGuiIO& io = ImGui::GetIO();
    seen = std::clamp(seen + io.DeltaTime * (v.shown && v.body.any() ? 4.f : -4.f), 0.f, 1.f);
    if (seen <= 0 || !v.body.any()) return;
    int rows = v.body.pills > 0;
    for (auto& w : v.body.wounds) rows += w.on();
    float open = std::clamp(9 - age, 0.f, 1.f), G = ui::G, tall = std::max(74.f, rows * 17 + 14.f) * G;
    float wide = 54 * G + open * (widest(v.body) + 14 * G);
    ImVec2 at{18 * G, io.DisplaySize.y - 150 * G - tall};
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    d->AddRectFilled(at, {at.x + wide, at.y + tall}, ui::tone(0, 0.72f * seen), 4 * G);
    doll(d, {at.x + 7 * G, at.y + (tall - 60 * G) / 2}, G, v.body, seen);
    if (open > 0) lines(d, {at.x + 54 * G, at.y + (tall - rows * 17 * G) / 2}, v.body, seen * open);
}

static void prompt(const View& v) {
    if (!v.shown || v.prompt.empty() || v.promptAge > 5) return;
    ImGuiIO& io = ImGui::GetIO();
    float alpha = std::clamp(std::min(v.promptAge * 5, (5 - v.promptAge) * 2), 0.f, 1.f), G = ui::G;
    ImVec2 size = ui::measure(v.prompt.c_str(), 14), at{(io.DisplaySize.x - size.x) / 2, io.DisplaySize.y - 128 * G};
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddText(ui::semi, ui::em(14), {at.x + G, at.y + G}, ui::tone(0, 0.7f * alpha), v.prompt.c_str());
    d->AddText(ui::semi, ui::em(14), at, ui::tone(white, alpha), v.prompt.c_str());
}

void drawStatus() {
    View v;
    float age;
    {
        std::lock_guard hold(lock);
        v = shared;
        age = std::chrono::duration<float>(Clock::now() - changedAt).count();
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    status(v, age);
    prompt(v);
}
}
