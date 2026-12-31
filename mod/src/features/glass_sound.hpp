#pragma once
#include "glass_cut.hpp"

namespace panes {
inline constexpr int soundRate = 44100;
struct Ping { float at, loud, pitch, fade; };

inline std::vector<float> voices(cut::Dice& dice, float seconds, const std::vector<Ping>& pings, float hiss, float hissFade) {
    std::vector<float> out(size_t(seconds * soundRate));
    float slow = 0, last = 0;
    for (size_t i = 0; i < out.size(); i++) {
        float t = float(i) / soundRate, noise = dice.range(-1, 1);
        slow += (noise - slow) * 0.35f;
        float bright = noise - slow;
        last = last * 0.25f + bright * 0.75f;
        out[i] = last * hiss * std::exp(-t / hissFade) * std::min(1.f, t * 2500);
    }
    static constexpr float over[] = {1, 1.63f, 2.41f, 3.17f}, share[] = {1, 0.62f, 0.4f, 0.22f};
    for (auto& p : pings) {
        size_t from = size_t(p.at * soundRate), many = size_t(p.fade * 7 * soundRate);
        for (int k = 0; k < 4; k++) {
            float pitch = p.pitch * over[k] * dice.range(0.985f, 1.015f);
            if (pitch > soundRate * 0.45f) continue;
            float step = 6.2831853f * pitch / soundRate, phase = dice.range(0, 6.28f), fade = p.fade / (1 + k * 0.7f);
            for (size_t i = 0; i < many && from + i < out.size(); i++) {
                float t = float(i) / soundRate;
                out[from + i] += p.loud * share[k] * std::exp(-t / fade) * std::min(1.f, t * 4000) * std::sin(phase + step * i);
            }
        }
    }
    float peak = 0.001f;
    for (float v : out) peak = std::max(peak, std::fabs(v));
    size_t tail = std::min<size_t>(out.size(), 2000);
    for (size_t i = 0; i < out.size(); i++) out[i] = std::tanh(out[i] / peak * 1.5f) * 0.92f * std::min(1.f, float(out.size() - i) / tail);
    return out;
}

inline std::vector<float> crackSound(uint32_t seed) {
    cut::Dice dice(seed);
    std::vector<Ping> pings;
    for (int i = 0; i < 9; i++) pings.push_back({dice.unit() * dice.unit() * 0.12f, dice.range(0.15f, 0.5f), dice.range(2300, 6200), dice.range(0.008f, 0.03f)});
    return voices(dice, 0.35f, pings, 0.9f, 0.018f);
}

inline std::vector<float> shatterSound(uint32_t seed) {
    cut::Dice dice(seed);
    std::vector<Ping> pings;
    for (int i = 0; i < 46; i++) {
        float at = dice.unit() * dice.unit() * 0.75f;
        pings.push_back({at, dice.range(0.1f, 0.42f) * (1 - at), dice.range(1700, 7400), dice.range(0.02f, 0.09f)});
    }
    return voices(dice, 1.3f, pings, 1.5f, 0.11f);
}

inline std::vector<float> tinkleSound(uint32_t seed) {
    cut::Dice dice(seed);
    std::vector<Ping> pings;
    for (int i = 0; i < 26; i++) {
        float at = dice.unit() * 0.8f;
        pings.push_back({at, dice.range(0.08f, 0.4f) * (1.1f - at), dice.range(2600, 8200), dice.range(0.015f, 0.07f)});
    }
    return voices(dice, 1.1f, pings, 0.03f, 0.3f);
}
}
