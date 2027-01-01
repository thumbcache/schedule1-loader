#pragma once
#include "throat.hpp"

namespace throat {
inline std::vector<float> hiccup(uint32_t seed) {
    Noise noise{seed * 2654435761u + 31};
    std::vector<float> wave(size_t(0.24f * rate));
    Ring low(480 + seed % 3 * 45, 130), middle(1180 + seed % 4 * 70, 240);
    float phase = 0;
    for (size_t i = 0; i < wave.size(); i++) {
        float t = float(i) / rate, open = std::min(1.f, t * 130) * std::exp(-t / 0.038f), shut = std::exp(-std::pow((t - 0.075f) / 0.008f, 2.f)) * 0.5f;
        phase += (185 + 260 * std::min(1.f, t / 0.06f) + 5 * noise.next()) / rate;
        phase -= std::floor(phase);
        float voice = phase < 0.4f ? std::sin(phase / 0.4f * 3.14159f) : -0.2f, source = voice * open + noise.next() * (open * 0.22f + shut * 0.6f);
        wave[i] = low.step(source) + 0.55f * middle.step(source);
    }
    level(wave, 0.55f);
    return wave;
}

inline std::vector<float> retch(uint32_t seed) {
    Noise noise{seed * 2654435761u + 77};
    std::vector<float> wave(size_t(1.15f * rate));
    Ring low(430, 150), middle(980 + seed % 3 * 60, 260), high(2300, 600);
    float phase = 0;
    for (size_t i = 0; i < wave.size(); i++) {
        float t = float(i) / rate, first = std::exp(-std::pow((t - 0.16f) / 0.085f, 2.f)), second = std::exp(-std::pow((t - 0.62f) / 0.17f, 2.f));
        phase += (96 + 34 * first + 22 * second + 11 * noise.next()) / rate;
        phase -= std::floor(phase);
        float voice = phase < 0.3f ? std::sin(phase / 0.3f * 3.14159f) : -0.16f, rough = 0.7f + 0.3f * std::sin(t * 6.2831853f * 27);
        float source = voice * (first * 0.7f + second) * rough + noise.next() * (first * 0.25f + second * 0.4f);
        wave[i] = low.step(source) + 0.7f * middle.step(source) + 0.25f * high.step(source);
    }
    level(wave, 0.6f);
    return wave;
}

inline std::vector<float> slowBreath(uint32_t seed) {
    Noise noise{seed * 2654435761u + 13};
    std::vector<float> wave(size_t(3.1f * rate));
    Ring low(380, 260), high(1250, 620);
    for (size_t i = 0; i < wave.size(); i++) {
        float t = float(i) / rate, in = std::pow(std::max(0.f, std::sin(std::min(t / 1.25f, 1.f) * 3.14159f)), 1.4f), out = t > 1.5f ? std::pow(std::max(0.f, std::sin((t - 1.5f) / 1.55f * 3.14159f)), 1.2f) : 0;
        float flutter = 1 - 0.45f * in * (0.5f + 0.5f * std::sin(t * 6.2831853f * 23)), air = noise.next();
        wave[i] = low.step(air * (out + in * 0.45f)) + (0.35f * out + 0.9f * in) * flutter * high.step(air);
    }
    level(wave, 0.45f);
    return wave;
}
}
