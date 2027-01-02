#include "npcs_internal.hpp"

namespace npcs {
static constexpr int fullTown = 60;
struct Pace {
    float quiet = 0, before = 0, began = 0, restUntil = 0;
    double sum = 0;
    int frames = 0, slow = 0, good = 0, useless = 0, cap = fullTown;
    bool warm = false;
};
static Pace pace;

void paceReset() { pace = {}, pace.began = now; }
int paceCap() { return pace.cap; }
bool paceReady() { return pace.quiet > 0 || now - pace.began > 40; }

static void lower(float mean, int out) {
    if (pace.before > 0 && mean > pace.before * 0.97f) pace.useless++;
    else pace.useless = 0;
    pace.slow = 0;
    if (pace.useless >= 2) {
        logf("npcs: fewer people did not help the frame time (%.1f ms), something else is slow", mean);
        pace.cap = fullTown, pace.before = 0, pace.useless = 0, pace.restUntil = now + 900;
        return;
    }
    pace.cap = std::max(0, out - 4), pace.before = mean;
    logf("npcs: frames take %.1f ms with %d people and %.1f ms without, lowering to %d", mean, out, pace.quiet, pace.cap);
}

static void judge(float mean, int out) {
    if (out <= 2) {
        pace.quiet = pace.quiet > 0 ? (pace.quiet + mean) / 2 : mean;
        pace.slow = 0;
        if (pace.cap <= 2 && ++pace.good >= 30) pace.cap = 6, pace.good = 0, pace.before = 0;
        return;
    }
    if (pace.quiet <= 0 || now < pace.restUntil) return;
    bool high = mean > 22 && mean > pace.quiet * 1.15f;
    pace.slow = high ? pace.slow + 1 : 0, pace.good = high ? 0 : pace.good + 1;
    if (pace.slow >= 3 && out <= pace.cap + 1) lower(mean, out);
    if (pace.good >= 18 && pace.cap < fullTown) pace.cap = std::min(fullTown, pace.cap + 2), pace.good = 0, pace.before = 0;
}

void paceFrame(float milliseconds, int out, bool counts) {
    if (!counts || milliseconds <= 0 || milliseconds > 250) return;
    pace.sum += milliseconds, pace.frames++;
    if (pace.sum < 10000) return;
    float mean = float(pace.sum / pace.frames);
    pace.sum = 0, pace.frames = 0;
    if (pace.warm) judge(mean, out);
    pace.warm = true;
}
}
