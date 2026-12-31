#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace throat {
inline constexpr int rate = 44100;

struct Noise {
    uint32_t state;
    float next() {
        state ^= state << 13, state ^= state >> 17, state ^= state << 5;
        return float(state) / 2147483648.f - 1;
    }
};
struct Ring {
    float a, b, gain, y1 = 0, y2 = 0;
    Ring(float hertz, float wide) {
        float r = std::exp(-3.14159265f * wide / rate);
        a = 2 * r * std::cos(6.2831853f * hertz / rate), b = -r * r, gain = (1 - r) * 1.6f;
    }
    float step(float x) {
        float y = gain * x + a * y1 + b * y2;
        y2 = y1, y1 = y;
        return y;
    }
};

inline void level(std::vector<float>& wave, float loud) {
    float peak = 0.001f;
    for (float v : wave) peak = std::max(peak, std::fabs(v));
    size_t tail = std::min<size_t>(wave.size(), 1500);
    for (size_t i = 0; i < wave.size(); i++) wave[i] = std::tanh(wave[i] / peak * 1.6f) * loud * std::min(1.f, float(wave.size() - i) / tail);
}

inline std::vector<float> cough(uint32_t seed) {
    Noise noise{seed * 2654435761u + 7};
    std::vector<float> wave(size_t(0.42f * rate));
    Ring low(560 + seed % 3 * 40, 180), middle(1350 + seed % 5 * 45, 260), high(2700, 520);
    float phase = 0, pitch = 128 + seed % 4 * 7.f;
    for (size_t i = 0; i < wave.size(); i++) {
        float t = float(i) / rate;
        float burst = std::min(1.f, t * 700) * std::exp(-t / 0.028f), body = std::min(1.f, std::max(0.f, t - 0.012f) * 90) * std::exp(-t / 0.085f), close = 0.55f * std::exp(-std::pow((t - 0.245f) / 0.035f, 2.f));
        phase += (pitch * (1 + 0.35f * std::exp(-t / 0.05f)) + 9 * noise.next()) / rate;
        phase -= std::floor(phase);
        float buzz = (phase < 0.32f ? std::sin(phase / 0.32f * 3.14159f) : -0.18f), air = noise.next();
        float source = air * (burst * 1.5f + body * 0.55f + close * 0.6f) + buzz * (body * 0.95f + close * 0.35f);
        wave[i] = low.step(source) + 0.8f * middle.step(source) + 0.45f * high.step(source) + 0.06f * air * burst;
    }
    level(wave, 0.85f);
    return wave;
}

inline std::vector<float> sigh(uint32_t seed) {
    Noise noise{seed * 2654435761u + 91};
    std::vector<float> wave(size_t(0.9f * rate));
    Ring low(620, 300), high(1650, 700);
    for (size_t i = 0; i < wave.size(); i++) {
        float t = float(i) / rate, shape = std::min(1.f, t * 6) * std::exp(-t / 0.3f), air = noise.next() * shape;
        wave[i] = low.step(air) + 0.7f * high.step(air);
    }
    level(wave, 0.4f);
    return wave;
}
}
