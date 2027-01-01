#include "roulette_view.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace roulette {
static constexpr double turn = 6.283185307179586, slice = turn / pockets, dt = 1 / 480.0, gravity = 9.81;
static constexpr double lipRadius = 0.327, coneEnd = 0.237, ringOut = 0.212, ringIn = 0.178, fretTop = 0.002, floorHeight = -0.010;
static constexpr double deflectors = 0.285, fastWheel = 1.5;

float bowl(float radius) {
    static constexpr float line[][2] = {{0, 0.034f}, {0.06f, 0.032f}, {(float)ringIn, 0.002f}, {(float)ringIn + 0.0005f, (float)floorHeight}, {(float)ringOut - 0.0005f, (float)floorHeight}, {(float)ringOut, 0.004f}, {(float)coneEnd, 0.010f}, {(float)lipRadius, 0.048f}, {(float)trackRadius, 0.050f}, {0.36f, 0.062f}};
    for (size_t i = 1; i < std::size(line); i++)
        if (radius <= line[i][0]) {
            float part = (radius - line[i - 1][0]) / (line[i][0] - line[i - 1][0]);
            return line[i - 1][1] + (line[i][1] - line[i - 1][1]) * std::max(0.f, part);
        }
    return 0.062f;
}

struct Dice {
    uint64_t state;
    double roll() {
        state ^= state << 13, state ^= state >> 7, state ^= state << 17;
        return (double)(state >> 11) * 0x1p-53;
    }
};

struct Ball {
    double rotor, speed = idleSpeed;
    double angle, spin, radius = trackRadius, slide = 0, height = 0, lift = 0;
    double seconds = 0, landed = -1, calm = 0, wait = 0, leaves;
    Dice dice;
};

static int cellOf(double angle, double rotor) { return (int)std::floor((angle - rotor) / slice + 0.5); }
static int pocketOf(int cell) { return ((-cell) % pockets + pockets) % pockets; }
int pocketUnder(const Sample& s) { return wheel[pocketOf(cellOf(s.angle, s.rotor))]; }

static void turnWheel(Ball& b) {
    double wanted = b.landed >= 0 ? idleSpeed : fastWheel;
    b.speed += (wanted - b.speed) * std::min(1.0, 1.6 * dt);
    b.rotor += b.speed * dt;
}

static void onTrack(Ball& b) {
    double fast = -b.spin;
    fast -= (0.24 + 0.036 * fast * fast) * dt;
    b.spin = -fast, b.angle += b.spin * dt;
    b.height = bowl(trackRadius);
    if (fast < b.leaves) b.radius = trackRadius - 1e-4, b.slide = -0.01;
}

static void deflect(Ball& b) {
    if ((b.wait -= dt) > 0 || std::fabs(b.radius - deflectors) > 0.008) return;
    double eighth = turn / 8, place = b.angle / eighth, line = std::round(place);
    bool wide = std::llround(line) % 2 == 0;
    if (std::fabs(place - line) * eighth * deflectors > (wide ? 0.024 : 0.009)) return;
    b.wait = 0.2;
    b.spin *= 0.35 + 0.4 * b.dice.roll();
    b.slide = b.slide * 0.3 + 0.3 * (b.dice.roll() - 0.6);
    b.lift = 0.25 + 0.4 * b.dice.roll();
}

static void frets(Ball& b, int before) {
    if (b.radius < ringIn || b.radius > ringOut || b.height >= fretTop) return;
    int now = cellOf(b.angle, b.rotor);
    if (now == before) return;
    double rub = b.spin - b.speed, hit = std::fabs(rub) * b.radius;
    b.angle = b.rotor + slice * (before + (now > before ? 0.499 : -0.499));
    b.spin = b.speed - rub * (0.3 + 0.3 * b.dice.roll());
    if (hit < 0.12) return;
    b.lift = std::max(b.lift, 0.0) + hit * (0.3 + 0.5 * b.dice.roll());
    b.slide += hit * (b.dice.roll() - 0.5) * 0.5;
}

static void walls(Ball& b) {
    if (b.height < fretTop && b.radius >= ringIn - 0.012 && b.radius < ringIn + 0.001 && b.slide < 0) b.radius = ringIn + 0.001, b.slide *= -0.4;
    if (b.height < fretTop && b.radius > ringOut - 0.001 && b.radius < ringOut + 0.004 && b.slide > 0) b.radius = ringOut - 0.001, b.slide *= -0.4;
    if (b.radius > trackRadius) b.radius = trackRadius, b.slide = -0.2 * std::fabs(b.slide);
    if (b.radius < 0.06) b.radius = 0.06, b.slide = std::fabs(b.slide) * 0.5;
}

static bool grounded(Ball& b) {
    double ground = bowl((float)b.radius);
    bool rolling = b.lift <= 0 && b.height <= ground + 0.0012 && b.height > ground - 0.004;
    if (rolling && b.lift > -0.12) return b.height = ground, b.lift = 0, true;
    b.lift -= gravity * dt, b.height += b.lift * dt;
    if (b.height > ground) return false;
    b.height = ground;
    b.lift = b.lift < -0.12 ? -b.lift * 0.42 : 0;
    return true;
}

static void falling(Ball& b) {
    int before = cellOf(b.angle, b.rotor - b.speed * dt);
    bool down = grounded(b);
    double push = b.spin * b.spin * b.radius;
    bool ring = b.radius > ringIn && b.radius < ringOut;
    if (down && !ring) {
        double rise = (bowl((float)b.radius + 0.002f) - bowl((float)b.radius - 0.002f)) / 0.004;
        push -= gravity * std::clamp(rise, -0.5, 0.5);
    }
    if (down && ring) push = 0;
    b.slide += push * dt;
    if (down) b.slide *= std::exp(-(ring ? 8 : 0.6) * dt);
    b.radius += b.slide * dt;
    b.spin -= 2 * b.slide * b.spin / b.radius * dt;
    double grip = !down ? 0 : ring ? 12 : b.radius < coneEnd ? 3 : 0;
    b.spin += (b.speed - b.spin) * std::min(1.0, grip * dt);
    if (down && !grip) b.spin *= std::exp(-0.5 * dt);
    b.angle += b.spin * dt;
    deflect(b), walls(b), frets(b, before);
    ring = b.radius > ringIn && b.radius < ringOut;
    bool still = down && ring && b.lift <= 0 && b.height < fretTop && std::fabs(b.spin - b.speed) * b.radius < 0.02 && std::fabs(b.slide) < 0.02;
    b.calm = still ? b.calm + dt : 0;
    if (b.calm > 0.05) b.landed = b.seconds;
}

static void resting(Ball& b) {
    double before = b.rotor - b.speed * dt, place = slice * cellOf(b.angle, before), ease = std::exp(-6 * dt);
    b.angle = b.rotor + place + (b.angle - before - place) * ease;
    b.radius = pocketRadius + (b.radius - pocketRadius) * ease;
    b.height = floorHeight;
}

static void step(Ball& b) {
    b.seconds += dt;
    turnWheel(b);
    if (b.landed >= 0) resting(b);
    else if (b.radius >= trackRadius && b.slide == 0) onTrack(b);
    else falling(b);
}

static Ball thrown(uint64_t seed, float rotor) {
    Ball b{};
    b.speed = idleSpeed, b.radius = trackRadius, b.landed = -1, b.rotor = rotor;
    b.dice.state = seed | 1;
    for (int i = 0; i < 4; i++) b.dice.roll();
    b.angle = throwFrom + throwSpread * (2 * b.dice.roll() - 1), b.spin = -(8.6 + 1.8 * b.dice.roll()), b.leaves = 2.55 + 0.15 * b.dice.roll();
    b.height = bowl(trackRadius);
    return b;
}

static bool lands(Ball& b) {
    while (b.landed < 0 && b.seconds < 20) step(b);
    return b.landed >= 0;
}

static Path record(Ball b, int number) {
    Path p;
    p.number = number;
    double stop = 1e9;
    auto note = [&] { p.samples.push_back({(float)b.rotor, (float)b.angle, (float)b.radius, (float)b.height}); };
    note();
    for (int i = 1; b.seconds < stop && b.seconds < 24; i++) {
        step(b);
        if (b.landed >= 0 && stop > 1e8) stop = b.landed + 2.6, p.landed = (float)b.landed;
        if (i % 4 == 0) note();
    }
    p.end = (float)(p.samples.size() - 1) * sampleStep;
    return p;
}

Path run(int number, uint64_t seed, float rotor) {
    rotor = std::fmod(rotor, (float)turn);
    Ball spare = thrown(seed, rotor);
    bool found = false;
    for (int attempt = 0; attempt < 420; attempt++) {
        Ball start = thrown(seed + (uint64_t)attempt * 0x9E3779B97F4A7C15ull, rotor), b = start;
        if (!lands(b)) continue;
        if (wheel[pocketOf(cellOf(b.angle, b.rotor))] == number) return record(start, number);
        if (!std::exchange(found, true)) spare = start;
    }
    Path p = record(spare, number);
    double middle = -slice * (double)(std::find(std::begin(wheel), std::end(wheel), number) - std::begin(wheel));
    double off = std::remainder(middle - (p.samples.back().angle - p.samples.back().rotor), turn);
    for (size_t i = 0; i < p.samples.size(); i++) p.samples[i].angle += (float)off * ease((float)i * sampleStep / (p.landed * 0.55f));
    return p;
}

Sample Path::at(float seconds) const {
    if (samples.empty()) return {idleSpeed * seconds, 0, pocketRadius, (float)floorHeight};
    if (seconds >= end) {
        Sample s = samples.back();
        float more = idleSpeed * (seconds - end);
        s.rotor += more, s.angle += more;
        return s;
    }
    if (seconds < 0) {
        Sample s = samples.front();
        s.rotor += idleSpeed * seconds;
        return s;
    }
    float at = seconds / sampleStep;
    size_t i = std::min((size_t)at, samples.size() - 1), j = std::min(i + 1, samples.size() - 1);
    float part = at - (float)i;
    auto mix = [&](float a, float b) { return a + (b - a) * part; };
    const Sample &a = samples[i], &b = samples[j];
    return {mix(a.rotor, b.rotor), mix(a.angle, b.angle), mix(a.radius, b.radius), mix(a.height, b.height)};
}
}
