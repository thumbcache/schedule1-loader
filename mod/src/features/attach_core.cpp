#include "attach_core.hpp"
#include "gunpose_data.hpp"
#include <algorithm>
#include <cmath>

namespace attach {
const char* const slotNames[SlotCount] = {"Sight", "Muzzle", "Magazine", "Grip", "Laser", "Stock", "Finish"};
static constexpr char mark = '~';

const Part* partOf(const std::string& id) {
    for (auto& p : parts())
        if (id == p.id) return &p;
    return nullptr;
}

const Part* partOf(Slot slot, char letter) {
    for (auto& p : parts())
        if (p.slot == slot && p.letter == letter) return &p;
    return nullptr;
}

const Seat* seatOf(const std::string& gun, Slot slot) {
    std::string known = gun == "goldenm1911" ? "m1911" : gun;
    for (auto& s : seats())
        if (s.slot == slot && known == s.gun) return &s;
    return nullptr;
}

const Look* lookOf(const Seat& seat, char letter) {
    for (auto& l : seat.looks)
        if (l.letter == letter) return &l;
    return nullptr;
}

const Skin* skinOf(const std::string& gun) {
    for (auto& s : skins())
        if (gun == s.gun) return &s;
    return nullptr;
}

Layer over(const Layer& wanted, const float (&bare)[3]) {
    Layer l = wanted;
    l.r = std::min(l.r / std::max(bare[0], 0.02f), 8.f), l.g = std::min(l.g / std::max(bare[1], 0.02f), 8.f), l.b = std::min(l.b / std::max(bare[2], 0.02f), 8.f);
    return l;
}

bool fits(const std::string& gun, const Part& part) {
    if (part.slot == Finish) {
        const Skin* skin = skinOf(gun);
        const Coat* coat = coatOf(part.letter);
        return skin && coat && (!coat->wood || skin->wood);
    }
    const Seat* seat = seatOf(gun, part.slot);
    return seat && lookOf(*seat, part.letter);
}

bool Build::bare() const {
    return std::all_of(has.begin(), has.end(), [](char c) { return c == '0'; });
}

std::string gunOf(const std::string& id) { return id.substr(0, id.find(mark)); }

Build read(const std::string& id) {
    Build b;
    b.gun = gunOf(id);
    for (size_t i = b.gun.size() + 1, slot = 0; i < id.size() && slot < SlotCount; i++, slot++) b.has[slot] = id[i];
    return b;
}

std::string write(const Build& b) { return b.bare() ? b.gun : b.gun + mark + std::string(b.has.begin(), b.has.end()); }

bool valid(const Build& b) {
    for (int s = 0; s < SlotCount; s++) {
        if (b.has[s] == '0') continue;
        const Part* p = partOf((Slot)s, b.has[s]);
        if (!p || !fits(b.gun, *p)) return false;
    }
    return true;
}

bool fitted(const std::string& id) {
    if (id.find(mark) == std::string::npos) return false;
    Build b = read(id);
    return !b.bare() && id == write(b) && valid(b);
}

std::vector<const Part*> partsIn(const Build& b) {
    std::vector<const Part*> found;
    for (int s = 0; s < SlotCount; s++)
        if (const Part* p = partOf((Slot)s, b.has[s])) found.push_back(p);
    return found;
}

Effect sum(const Build& b) {
    Effect all;
    for (const Part* p : partsIn(b)) {
        const Effect& e = p->effect;
        all.aimedSpread *= e.aimedSpread, all.hipSpread *= e.hipSpread;
        all.climb *= e.climb, all.side *= e.side, all.kick *= e.kick, all.sway *= e.sway;
        all.aimTime *= e.aimTime, all.reload *= e.reload;
        all.damage *= e.damage, all.range *= e.range, all.noise *= e.noise, all.zoom *= e.zoom;
        all.laser |= e.laser;
        if (p->slot == Magazine)
            if (const Seat* seat = seatOf(b.gun, Magazine)) all.magazine += seat->rounds;
    }
    const Seat* seat = seatOf(b.gun, Sight);
    if (const Look* look = seat ? lookOf(*seat, b.has[Sight]) : nullptr) {
        all.sightUp = seat->at[1] + look->up;
        all.sightRear = seat->at[2] + look->rear;
    }
    return all;
}

Effect effectOf(const std::string& id) { return fitted(id) ? sum(read(id)) : Effect{}; }

static float adsZoomFor(float times) { return times <= 1 ? 0 : times < 3 ? 1.9f : 3.2f; }

Numbers with(Numbers n, const Effect& e) {
    n.magazine += e.magazine;
    n.damage *= e.damage, n.range *= e.range;
    n.minSpread *= e.aimedSpread, n.maxSpread *= e.hipSpread;
    n.aimTime *= e.aimTime, n.reload *= e.reload;
    n.feel.climb *= e.climb, n.feel.side *= e.side;
    n.feel.kickBack *= e.kick, n.feel.kickUp *= e.kick, n.feel.shake *= e.kick;
    n.feel.swaySpread *= e.sway;
    if (e.sightUp > 0) n.feel.sightUp = e.sightUp, n.feel.adsZoom = 1;
    if (e.zoom > 1) n.feel.adsZoom = adsZoomFor(e.zoom);
    return n;
}

gunpose::Hold holdFor(const std::string& id, const gunpose::Hold& bare) {
    gunpose::Hold hold = bare;
    if (!fitted(id)) return hold;
    Build b = read(id);
    Effect e = sum(b);
    if (e.sightUp > 0) hold.sight = e.sightUp, hold.sightRear = e.sightRear;
    if (const Seat* seat = seatOf(b.gun, Stock); seat && b.has[Stock] != '0') hold.rear = seat->reach;
    if (const Seat* seat = seatOf(b.gun, Magazine); seat && b.has[Magazine] != '0' && hold.magazine) {
        feel::V along = hold.magLow - hold.magTop;
        hold.magLow = hold.magLow + along * (seat->reach / std::max(feel::size(along), 0.001f));
    }
    const Seat* grip = seatOf(b.gun, Grip);
    if (const Look* look = grip ? lookOf(*grip, b.has[Grip]) : nullptr) {
        hold.under = true;
        hold.support = {grip->at[0], grip->at[1] + look->up, grip->at[2] + look->rear};
        hold.supportWide = 0.028f;
    }
    return hold;
}

static const Joint joints[] = {
    {"1911", {0, 0, 0}, {0, 1, 0, 0}},
    {"Slide", {0, 0.0351f, 0.063f}, {0, 0.70710678f, 0.70710678f, 0}},
    {"Magazine", {0, -0.0688f, -0.0848f}, {0, 0.70710678f, 0.70710678f, 0}},
    {"shotty", {0, 0, 0}, {0, 0.70710678f, 0, 0.70710678f}},
    {"leet mag", {0, 0, 0}, {0, 0.70710678f, 0, 0.70710678f}},
    {"leet barrel", {0, 0, 0}, {0, 0.70710678f, 0, 0.70710678f}},
    {"Revolver", {0, -0.0078f, -0.0686f}, {0, 0, 0, 1}},
};

const Joint* jointOf(const char* node) {
    for (auto& j : joints)
        if (!strcmp(j.node, node)) return &j;
    return nullptr;
}

Placed placedOn(const char* node, const float (&at)[3], float roll) {
    using namespace feel;
    Placed p{{at[0], at[1], at[2]}, {0, 0, 0, 1}};
    for (auto& f : joints) {
        if (strcmp(f.node, node)) continue;
        Q back = inverse(Q{f.turn[0], f.turn[1], f.turn[2], f.turn[3]});
        V local = turn(back, V{at[0] - f.at[0], at[1] - f.at[1], at[2] - f.at[2]});
        Q spin = unit(back * euler({0, 0, roll}));
        return {{local.x, local.y, local.z}, {spin.x, spin.y, spin.z, spin.w}};
    }
    return p;
}
}
