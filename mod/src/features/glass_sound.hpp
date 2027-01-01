#pragma once
#include "glass_cut.hpp"

namespace panes {
inline constexpr int soundRate = 44100;
struct Ping { float at, loud, pitch, fade; };
struct Wash { float at, loud, fade, bright; };

inline void addWash(std::vector<float>& out, cut::Dice& dice, const Wash& w) {
    float low = 0, last = 0, fall = std::exp(-1 / (w.fade * soundRate)), level = w.loud;
    size_t from = size_t(w.at * soundRate);
    for (size_t i = from; i < out.size() && level > w.loud * 0.0008f; i++, level *= fall) {
        float noise = dice.range(-1, 1);
        low += (noise - low) * w.bright;
        last = last * 0.25f + (noise - low) * 0.75f;
        out[i] += last * level * std::min(1.f, (i - from) / (soundRate * 0.0004f));
    }
}

inline void addPing(std::vector<float>& out, cut::Dice& dice, const Ping& p) {
    static constexpr float over[] = {1, 1.51f, 2.32f, 2.87f, 3.93f}, share[] = {1, 0.7f, 0.5f, 0.3f, 0.2f};
    size_t from = size_t(p.at * soundRate);
    for (int k = 0; k < 5; k++) {
        float pitch = p.pitch * over[k] * dice.range(0.97f, 1.03f);
        if (pitch > soundRate * 0.42f) continue;
        float step = 6.2831853f * pitch / soundRate, phase = dice.range(0, 6.28f), turn = 2 * std::cos(step);
        float fall = std::exp(-1 / (p.fade / (1 + k * 0.6f) * soundRate)), a = std::sin(phase - step), b = std::sin(phase), level = p.loud * share[k];
        for (size_t i = from; i < out.size() && level > 0.0004f; i++, level *= fall) {
            out[i] += level * b * std::min(1.f, (i - from) / (soundRate * 0.00025f));
            float next = turn * b - a;
            a = b, b = next;
        }
    }
}

inline std::vector<float> finish(std::vector<float> out, float drive) {
    float peak = 0.001f;
    for (float v : out) peak = std::max(peak, std::fabs(v));
    size_t tail = std::min<size_t>(out.size(), 2500);
    for (size_t i = 0; i < out.size(); i++) out[i] = std::tanh(out[i] / peak * drive) / std::tanh(drive) * 0.94f * std::min(1.f, float(out.size() - i) / tail);
    return out;
}

inline std::vector<float> silence(float seconds) { return std::vector<float>(size_t(seconds * soundRate)); }

inline void addClinks(std::vector<float>& out, cut::Dice& dice, int many, float from, float span, float bend, float low, float high, float loud, float fade) {
    for (int i = 0; i < many; i++) {
        float part = std::pow(dice.unit(), bend), size = dice.unit();
        float pitch = high * std::pow(low / high, size * size);
        addPing(out, dice, {from + part * span, loud * dice.range(0.2f, 1.f) * (1 - 0.75f * part), pitch, fade * dice.range(0.4f, 1.3f) * (0.5f + size)});
        if (i % 3 == 0) addWash(out, dice, {from + part * span, loud * dice.range(0.2f, 0.8f) * (1 - 0.7f * part), 0.004f, 0.5f});
    }
}

inline std::vector<float> holeSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.55f);
    addWash(out, dice, {0, 1.4f, 0.007f, 0.2f});
    addWash(out, dice, {0.002f, 0.5f, 0.04f, 0.55f});
    addClinks(out, dice, 7, 0, 0.03f, 1.5f, 1900, 6800, 0.45f, 0.018f);
    addClinks(out, dice, 9, 0.08f, 0.36f, 1.4f, 3800, 9000, 0.09f, 0.02f);
    return finish(std::move(out), 1.5f);
}

inline std::vector<float> crackSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.4f);
    addWash(out, dice, {0, 0.7f, 0.012f, 0.12f});
    for (int i = 0; i < 9; i++) addWash(out, dice, {0.004f + 0.13f * dice.unit() * dice.unit(), dice.range(0.3f, 1.f), dice.range(0.002f, 0.006f), dice.range(0.3f, 0.6f)});
    addClinks(out, dice, 8, 0, 0.12f, 1.8f, 1700, 5600, 0.32f, 0.015f);
    return finish(std::move(out), 1.4f);
}

inline std::vector<float> smallSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(1.1f);
    addWash(out, dice, {0, 1.3f, 0.02f, 0.25f});
    addWash(out, dice, {0.003f, 0.7f, 0.1f, 0.5f});
    addClinks(out, dice, 60, 0, 0.7f, 2.4f, 2100, 8600, 0.3f, 0.028f);
    return finish(std::move(out), 1.6f);
}

inline std::vector<float> bigSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(1.9f);
    addWash(out, dice, {0, 1.5f, 0.03f, 0.08f});
    addWash(out, dice, {0.004f, 0.9f, 0.19f, 0.4f});
    addPing(out, dice, {0, 0.8f, 170, 0.05f});
    for (int i = 0; i < 7; i++) addWash(out, dice, {0.05f + 0.5f * dice.unit(), dice.range(0.3f, 0.7f), dice.range(0.015f, 0.05f), 0.35f});
    addClinks(out, dice, 110, 0, 1.4f, 2.1f, 1200, 7800, 0.3f, 0.045f);
    return finish(std::move(out), 1.7f);
}

inline std::vector<float> fallSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.95f);
    addWash(out, dice, {0, 0.8f, 0.014f, 0.25f});
    for (int i = 0; i < 6; i++) addWash(out, dice, {0.01f + 0.22f * dice.unit(), dice.range(0.2f, 0.6f), 0.008f, 0.4f});
    addClinks(out, dice, 34, 0, 0.65f, 1.9f, 1800, 8400, 0.32f, 0.034f);
    return finish(std::move(out), 1.4f);
}

inline std::vector<float> crunchSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.34f);
    addWash(out, dice, {0, 0.18f, 0.05f, 0.2f});
    for (int i = 0; i < 34; i++) {
        float at = 0.2f * dice.unit();
        addWash(out, dice, {at, dice.range(0.15f, 1.f) * (at < 0.12f ? 1 : 0.5f), dice.range(0.0012f, 0.005f), dice.range(0.2f, 0.65f)});
    }
    addClinks(out, dice, 10, 0, 0.2f, 1, 3200, 9000, 0.12f, 0.008f);
    return finish(std::move(out), 1.3f);
}

inline void addKnock(std::vector<float>& out, cut::Dice& dice, float at, float loud, float pitch, float fade) {
    static constexpr float over[] = {1, 1.72f, 2.61f, 3.9f}, share[] = {1, 0.55f, 0.32f, 0.16f};
    for (int k = 0; k < 4; k++) addPing(out, dice, {at, loud * share[k] * 0.6f, pitch * over[k] * dice.range(0.95f, 1.05f), fade / (1 + 0.6f * k)});
    addWash(out, dice, {at, loud * 0.8f, 0.006f, 0.06f});
    addWash(out, dice, {at, loud * 0.35f, 0.022f, 0.04f});
}

inline std::vector<float> knockSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.4f);
    addKnock(out, dice, 0, 1, dice.range(118, 150), 0.045f);
    addKnock(out, dice, dice.range(0.02f, 0.035f), 0.3f, dice.range(210, 290), 0.02f);
    return finish(std::move(out), 1.5f);
}

inline std::vector<float> splinterSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(1.1f);
    addKnock(out, dice, 0, 1.2f, dice.range(95, 125), 0.06f);
    for (int i = 0; i < 26; i++) {
        float at = 0.42f * dice.unit() * dice.unit();
        addWash(out, dice, {at, dice.range(0.3f, 1.1f) * (1 - at), dice.range(0.002f, 0.012f), dice.range(0.08f, 0.35f)});
    }
    for (int i = 0; i < 5; i++) addKnock(out, dice, 0.05f + 0.5f * dice.unit(), dice.range(0.2f, 0.5f), dice.range(180, 520), 0.025f);
    return finish(std::move(out), 1.7f);
}

inline std::vector<float> thumpSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.6f);
    addKnock(out, dice, 0, 1, dice.range(140, 190), 0.05f);
    addKnock(out, dice, dice.range(0.06f, 0.1f), 0.5f, dice.range(170, 240), 0.035f);
    addKnock(out, dice, dice.range(0.15f, 0.2f), 0.22f, dice.range(190, 260), 0.03f);
    return finish(std::move(out), 1.4f);
}

inline std::vector<float> ripSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.55f);
    addWash(out, dice, {0, 0.7f, 0.03f, 0.07f});
    for (int i = 0; i < 90; i++) {
        float at = 0.3f * dice.unit();
        addWash(out, dice, {at, dice.range(0.1f, 0.5f) * (1 - 2 * at), dice.range(0.001f, 0.005f), dice.range(0.1f, 0.45f)});
    }
    addWash(out, dice, {0.05f, 0.4f, 0.09f, 0.3f});
    return finish(std::move(out), 1.3f);
}
}
