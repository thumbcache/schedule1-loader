#include "use_swig.hpp"

namespace use {
static constexpr float raiseTime = 0.45f, lowerTime = 0.5f, putTime = 0.4f, awayTime = 0.28f, gulpTime = 0.62f, swallowAt = 0.3f, openTime = 1.6f, takeTime = 0.35f;

float burnOf(float abv, int gulps) { return abv < 15 ? 0 : clamp01((abv - 8) / 62) * std::min(0.62f + 0.13f * gulps, 1.4f); }

float reactionLength(const Swig& s) {
    if (s.taste == Taste::Wine) return 1.5f;
    if (s.taste == Taste::Beer) return 1.15f;
    return 0.75f + 0.5f * coughsOf(s.burn) + 0.75f + (s.burn > 0.75f ? 0.6f : 0);
}

void Swigger::start(const Look& look, int has, int most, float abv, bool sealed) {
    *this = {};
    shown = look, left = has, full = std::max(most, 1);
    state.taste = abv < 9 ? Taste::Beer : abv < 15 ? Taste::Wine : Taste::Spirit;
    state.sealed = sealed, state.abv = abv;
    state.level = share();
    to(Take);
}

void Swigger::leftNow(int now) { left = std::max(now, 0); }

void Swigger::drinkOn(float dt, bool held, SwigBeat& beat) {
    if (!armed) armed = true, counted = false, sinceGulp = 0, beat.add(SoundSlurp);
    sinceGulp += dt;
    if (!counted && sinceGulp >= swallowAt) counted = true, state.gulps++, left--, beat.swallowed = true;
    if (sinceGulp < gulpTime) return;
    armed = false;
    if (!held || left <= 0) state.burn = burnOf(state.abv, state.gulps), to(Lower);
}

void Swigger::react(float before, bool held, SwigBeat& beat) {
    for (int i = 0; i < coughsOf(state.burn); i++)
        if (float at = coughAt(i); before < at && clock >= at) beat.add(SoundCough);
    if (state.taste == Taste::Wine && before < 0.25f && clock >= 0.25f) beat.add(SoundSigh);
    float length = reactionLength(state);
    if (held && left > 0 && clock > length * 0.6f) state.gulps = 0, state.burn = 0, to(Raise);
    else if (clock >= length) to(Put);
}

SwigBeat Swigger::step(float dt, bool held) {
    SwigBeat beat;
    if (!active() || !(dt > 0)) return beat;
    dt = std::min(dt, 0.1f);
    float before = clock;
    clock += dt, taken += dt;
    switch (stage) {
    case Take:
        if (state.sealed && before < 0.95f && clock >= 0.95f) beat.add(SoundOpen);
        if (clock >= (state.sealed ? openTime : takeTime)) to(Raise);
        break;
    case Raise:
        if (clock >= raiseTime) to(Drink);
        break;
    case Drink: drinkOn(dt, held, beat); break;
    case Lower:
        if (clock >= lowerTime) to(React);
        break;
    case React: react(before, held, beat); break;
    case Put: beat.ended = clock >= putTime; break;
    case Away: down += dt / awayTime, beat.ended = down >= 1; break;
    default: break;
    }
    float settle = 1 - std::exp(-dt * 7);
    state.level += (share() - state.level) * settle;
    if (beat.ended) stop();
    return beat;
}

void Swigger::cancel() {
    if (active() && stage != Away) state.raise = scene().raise, to(Away);
}

Scene Swigger::scene() const {
    Swig s = state;
    s.taken = taken;
    s.raise = stage == Raise ? ramp(clock, 0, raiseTime) : stage == Drink ? 1 : stage == Lower ? 1 - ramp(clock, 0, lowerTime) : stage == Away ? state.raise : 0;
    s.gulp = stage == Drink ? pulse(sinceGulp, 0.05f, swallowAt, gulpTime) : 0;
    s.after = stage == React ? clock : -1;
    s.leave = stage == Put ? ramp(clock, 0, putTime) : 0;
    Scene out = swigAt(shown, s);
    out.raise = s.raise;
    if (stage == Away) lower(out, down);
    return out;
}
}
