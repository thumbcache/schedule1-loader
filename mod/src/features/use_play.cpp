#include "use_play.hpp"

namespace use {
using substances::Kind;
using substances::Way;
static constexpr float lowerTime = 0.28f, longestStep = 0.1f, rushSpeed = 8;

bool Play::start(const Look& look) {
    if (active() || !supported(look.way)) return false;
    *this = {};
    shown = look, clip = clipFor(look), stage = Playing;
    return true;
}

Beat Play::step(float dt) {
    Beat beat;
    if (!active() || !(dt > 0)) return beat;
    dt = std::min(dt, longestStep);
    if (stage == Lowering) {
        down += dt / lowerTime;
        beat.ended = down >= 1;
    } else {
        float before = clock;
        bool quick = rushing && clock < clip.ready;
        clock = quick ? std::min(clock + dt * rushSpeed, clip.ready) : clock + dt;
        for (int i = 0; i < clip.cueCount; i++)
            if (!quick && before < clip.cues[i].at && clock >= clip.cues[i].at) beat.sounds[beat.soundCount++] = clip.cues[i].sound;
        beat.hit = !done && clock >= clip.hit;
        done |= beat.hit;
        beat.ended = clock >= clip.length;
    }
    if (beat.ended) stop();
    return beat;
}

bool Play::rush() { return preparing() && !clip.steady && (rushing = true); }

float Play::untilHit() const {
    float ahead = rushing ? std::max(0.f, clip.ready - clock) : 0;
    return ahead / rushSpeed + std::max(0.f, clip.hit - clock - ahead);
}

void Play::cancel() {
    if (stage == Playing) stage = Lowering, down = 0;
}

void Play::stop() { stage = Idle; }

Scene Play::scene() const {
    Scene s = sceneAt(shown, clock);
    if (stage == Lowering) lower(s, down);
    return s;
}

Tracker::Event Tracker::finish(bool consumed) {
    forget();
    return consumed ? Done : Cancel;
}

Tracker::Event Tracker::see(const Seen& now, float delay, float dt) {
    if (!following) {
        if (!now.product || (now.held <= 0 && !now.busy)) return None;
        product = now.product, had = now.left, wasBusy = now.busy, following = true, busyFor = 0;
        return Begin;
    }
    bool same = now.product == product, waited = busyFor >= delay - 0.35f;
    if (same && now.busy) {
        wasBusy = true, busyFor += dt, had = now.left;
        return None;
    }
    if (wasBusy) return finish(now.left < had && waited);
    if (same && now.held > 0) return None;
    return finish(false);
}

V Tilt::angles(V seen, V want) {
    float base = std::remainder(seen.x, 360.f) - given, most = std::max(80.f, std::fabs(base));
    float pitch = std::clamp(base + want.x, -most, most);
    given = pitch - base;
    return {pitch, want.y, want.z};
}

substances::Dose usual(int drugType, const std::string& item) {
    substances::Dose d;
    d.item = item;
    switch (drugType) {
    case 1: d.kind = Kind::Meth, d.way = Way::Pipe, d.strength = 0.65f; break;
    case 2: d.kind = Kind::Cocaine, d.way = Way::Snort, d.strength = 0.6f; break;
    case 3: d.kind = Kind::Mdma, d.way = Way::Swallow, d.strength = 0.6f; break;
    case 4: d.kind = Kind::Mushroom, d.way = Way::Eat, d.strength = 0.55f; break;
    default: d.kind = Kind::Weed, d.way = Way::Joint, d.strength = 0.5f;
    }
    return d;
}

Way smokeWay(const substances::Dose& d, int choice, float roll) {
    if (d.kind != Kind::Weed || d.way != Way::Joint) return d.way;
    return choice == SmokeBong || (choice == SmokeMixed && roll < 1 / 3.f) ? Way::Bong : Way::Joint;
}
}
