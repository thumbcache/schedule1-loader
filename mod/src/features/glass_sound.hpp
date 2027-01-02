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

inline void addGlass(std::vector<float>& out, cut::Dice& dice, float at, float loud, float pitch, float fade) {
    static constexpr float over[] = {1, 1.83f, 2.41f, 3.17f, 4.36f, 5.62f}, share[] = {1, 0.62f, 0.5f, 0.28f, 0.16f, 0.08f};
    size_t from = size_t(at * soundRate);
    for (int k = 0; k < 6; k++) {
        float tone = pitch * over[k] * dice.range(0.94f, 1.06f);
        if (tone > 11000) break;
        float step = 6.2831853f * tone / soundRate, phase = dice.range(0, 6.28f), turn = 2 * std::cos(step);
        float fall = std::exp(-1 / (fade / (1 + k * 0.9f) * soundRate)), a = std::sin(phase - step), b = std::sin(phase), level = loud * share[k] * dice.range(0.5f, 1.2f);
        for (size_t i = from; i < out.size() && level > 0.0003f; i++, level *= fall) {
            out[i] += level * b * std::min(1.f, (i - from) / (soundRate * 0.00015f));
            float next = turn * b - a;
            a = b, b = next;
        }
    }
    addWash(out, dice, {at, loud * 0.5f, 0.0011f, 0.3f});
}

inline void addRain(std::vector<float>& out, cut::Dice& dice, int many, float from, float span, float low, float high, float loud, float fade) {
    for (int i = 0; i < many; i++) {
        float part = dice.unit(), at = from + span * part * part, size = dice.unit();
        addGlass(out, dice, at, loud * dice.range(0.12f, 1.f) * dice.range(0.3f, 1.f) * (1 - 0.8f * part), high * std::pow(low / high, size), fade * (0.4f + size) * dice.range(0.5f, 1.3f));
    }
}

inline void addRoom(std::vector<float>& out, float much) {
    static constexpr float late[] = {0.0113f, 0.0191f, 0.0297f, 0.0433f, 0.0612f}, share[] = {0.5f, 0.42f, 0.33f, 0.24f, 0.16f};
    std::vector<float> dry = out;
    float soft = 0;
    for (size_t i = 0; i < out.size(); i++) {
        float sum = 0;
        for (int k = 0; k < 5; k++)
            if (size_t back = size_t(late[k] * soundRate); i >= back) sum += dry[i - back] * share[k];
        soft += (sum - soft) * 0.33f;
        out[i] += soft * much;
    }
}

inline std::vector<float> settle(std::vector<float> out, float top, float drive, float room) {
    addRoom(out, room);
    float keep = 1 - std::exp(-6.2831853f * top / soundRate), one = 0, two = 0;
    for (float& v : out) one += (v - one) * keep, two += (one - two) * keep, v = two;
    return finish(std::move(out), drive);
}

inline std::vector<float> holeSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.6f);
    addWash(out, dice, {0, 1.1f, 0.005f, 0.2f});
    addGlass(out, dice, 0, 1.1f, dice.range(1500, 1900), 0.014f);
    addGlass(out, dice, 0.002f, 0.8f, dice.range(2300, 3100), 0.02f);
    addRain(out, dice, 11, 0.02f, 0.45f, 2200, 5200, 0.26f, 0.022f);
    return settle(std::move(out), 9500, 1.15f, 0.35f);
}

inline std::vector<float> crackSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.45f);
    addWash(out, dice, {0, 0.9f, 0.006f, 0.12f});
    addGlass(out, dice, 0, 1, dice.range(1000, 1400), 0.012f);
    for (int i = 0; i < 10; i++) {
        float at = 0.16f * dice.unit() * dice.unit();
        addWash(out, dice, {at, dice.range(0.15f, 0.6f), dice.range(0.001f, 0.003f), dice.range(0.2f, 0.4f)});
        addGlass(out, dice, at, dice.range(0.1f, 0.4f), dice.range(1700, 3900), 0.008f);
    }
    return settle(std::move(out), 8500, 1.1f, 0.4f);
}

inline std::vector<float> smallSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(1.3f);
    addWash(out, dice, {0, 1.5f, 0.009f, 0.16f});
    addWash(out, dice, {0.002f, 0.28f, 0.045f, 0.22f});
    for (int i = 0; i < 9; i++) addGlass(out, dice, 0.02f * dice.unit(), dice.range(0.5f, 1.f), dice.range(1300, 3600), dice.range(0.012f, 0.03f));
    addRain(out, dice, 42, 0.03f, 1.0f, 1700, 4800, 0.34f, 0.032f);
    return settle(std::move(out), 9000, 1.2f, 0.4f);
}

inline std::vector<float> bigSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(2.3f);
    addWash(out, dice, {0, 2.4f, 0.016f, 0.07f});
    addWash(out, dice, {0.002f, 0.42f, 0.08f, 0.2f});
    addPing(out, dice, {0, 1.1f, dice.range(120, 165), 0.045f});
    addPing(out, dice, {0.001f, 0.6f, dice.range(340, 480), 0.03f});
    for (int i = 0; i < 16; i++) addGlass(out, dice, 0.05f * dice.unit(), dice.range(0.5f, 1.f), dice.range(780, 2700), dice.range(0.015f, 0.045f));
    for (int i = 0; i < 5; i++) {
        float at = dice.range(0.18f, 0.85f);
        addWash(out, dice, {at, dice.range(0.2f, 0.5f) * (1.1f - at), 0.006f, 0.15f});
        for (int k = 0; k < 4; k++) addGlass(out, dice, at + 0.02f * dice.unit(), dice.range(0.2f, 0.55f) * (1.1f - at), dice.range(1000, 2900), 0.026f);
    }
    addRain(out, dice, 90, 0.04f, 1.9f, 1300, 4600, 0.36f, 0.036f);
    return settle(std::move(out), 8500, 1.25f, 0.45f);
}

inline std::vector<float> fallSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(1.0f);
    addWash(out, dice, {0, 0.5f, 0.005f, 0.14f});
    for (int i = 0; i < 4; i++) addGlass(out, dice, 0.03f * dice.unit(), dice.range(0.4f, 1.f), dice.range(1500, 3200), 0.026f);
    addRain(out, dice, 24, 0.01f, 0.75f, 1900, 5000, 0.5f, 0.03f);
    return settle(std::move(out), 9000, 1.1f, 0.35f);
}

inline std::vector<float> crunchSound(uint32_t seed) {
    cut::Dice dice(seed);
    auto out = silence(0.34f);
    for (int i = 0; i < 30; i++) {
        float at = 0.2f * dice.unit(), loud = dice.range(0.15f, 1.f) * (at < 0.12f ? 1 : 0.5f);
        addWash(out, dice, {at, loud, dice.range(0.001f, 0.004f), dice.range(0.1f, 0.3f)});
        if (i % 2) addGlass(out, dice, at, loud * 0.35f, dice.range(2000, 4800), 0.005f);
    }
    return settle(std::move(out), 7500, 1.15f, 0.2f);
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
