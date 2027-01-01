#include "layout.hpp"
#include <algorithm>
#include <cmath>

namespace layout {
static constexpr float gapPart = 8, edge = 18, settle = 14, patience = 0.3f;

void Board::drop(Item& i) { i.placed = false, i.shown = i.stuck = 0; }

bool Board::open(const Rect& r, const Item* self) const {
    if (r.x < 0 || r.y < 0 || r.x + r.w > now.w || r.y + r.h > now.h) return false;
    for (auto& b : blocked)
        if (r.hits(b)) return false;
    for (auto& i : all)
        if (&i != self && i.placed && r.hits(i.at)) return false;
    return true;
}

void Board::range(Place place, float& from, float& to) const {
    from = edge * now.scale, to = now.h - from;
    if (place == Place::Top || (place == Place::Notice && !now.covered)) to = now.h * 0.47f;
    if (place == Place::Middle) from = now.h * 0.28f, to = now.h * 0.47f;
    if (place == Place::Lower) from = now.h * 0.6f;
    if (place == Place::Corner) from = now.h * 0.6f, to = now.h - 150 * now.scale;
}

float Board::room(Place place) const {
    float from, to, gap = gapPart * now.scale, middle = now.w / 2;
    range(place, from, to);
    for (auto& b : gameHud(now)) {
        if (b.x > middle || b.x + b.w < middle) continue;
        if (b.y < now.h / 2) from = std::max(from, b.y + b.h + gap);
        else to = std::min(to, b.y - gap);
    }
    return std::max(0.f, to - from - 1);
}

void Board::aim() {
    std::vector<Item*> line;
    for (auto& i : all) line.push_back(&i);
    std::stable_sort(line.begin(), line.end(), [](const Item* a, const Item* b) { return a->rank != b->rank ? a->rank > b->rank : a->order < b->order; });
    std::vector<Rect> taken = blocked;
    float gap = gapPart * now.scale, side = edge * now.scale;
    for (Item* i : line) {
        i->fits = false;
        if (!allowed(*i)) continue;
        bool up = i->place == Place::Corner;
        float from, to;
        range(i->place, from, to);
        Rect r{up ? side : (now.w - i->w) / 2, up ? to - i->h : from, i->w, i->h};
        for (bool moved = true; moved;) {
            moved = false;
            for (auto& t : taken)
                if (r.hits(t, gap)) r.y = up ? t.y - gap - r.h - 0.01f : t.y + t.h + gap + 0.01f, moved = true;
        }
        if (r.x < 0 || r.x + r.w > now.w || r.y < from - 0.5f || r.y + r.h > to + 0.5f) continue;
        i->fits = true, i->target = r;
        taken.push_back(r);
    }
}

void Board::frame(int number, const Screen& screen, float dt) {
    if (number == current) return;
    bool resized = std::fabs(screen.w - now.w) > 0.5f || std::fabs(screen.h - now.h) > 0.5f || std::fabs(screen.scale - now.scale) > 0.001f;
    std::erase_if(all, [&](const Item& i) { return i.asked != number - 1; });
    if (number - 1 != current) coming.clear();
    now = screen, current = number;
    blocked = gameHud(screen);
    blocked.insert(blocked.end(), coming.begin(), coming.end());
    coming.clear();
    aim();
    for (auto& i : all) {
        if (!i.placed) continue;
        if (resized || !allowed(i)) drop(i);
        for (auto& b : blocked)
            if (i.placed && i.at.hits(b)) drop(i);
    }
    float part = 1 - std::exp(-settle * dt);
    std::vector<Item*> left;
    for (auto& i : all) {
        if (!i.placed) continue;
        if (!i.fits) {
            i.shown -= dt * 8;
            if (i.shown <= 0) drop(i);
        } else left.push_back(&i);
    }
    for (bool moved = true; moved && !left.empty();) {
        moved = false;
        std::erase_if(left, [&](Item* i) {
            float rest = i->target.y - i->at.y, step = std::fabs(rest) < 0.6f ? rest : rest * part;
            Rect want{i->target.x, i->at.y + step, i->w, i->h};
            if (!open(want, i)) return false;
            i->at = want, i->stuck = 0;
            return moved = true;
        });
    }
    for (Item* i : left)
        if ((i->stuck += dt) > patience) drop(*i);
    for (auto& i : all) {
        if (!i.placed && i.fits && open(i.target, &i)) i.placed = true, i.at = i.target, i.shown = 0;
        if (i.placed && i.fits) i.shown = std::min(1.f, i.shown + dt * 8);
    }
}

const Item& Board::ask(const std::string& id, Place place, float w, float h, int rank) {
    std::string name = id;
    auto find = [&] { return std::find_if(all.begin(), all.end(), [&](const Item& i) { return i.id == name; }); };
    auto it = find();
    while (it != all.end() && it->asked == current) name += '+', it = find();
    if (it == all.end()) {
        all.emplace_back();
        it = all.end() - 1;
        it->id = name, it->order = counter++;
    }
    if (it->place != place) drop(*it);
    it->place = place, it->w = std::ceil(w), it->h = std::ceil(h), it->rank = rank, it->asked = current;
    return *it;
}

void Board::keep(const Rect& area) { coming.push_back(area); }

bool Board::clear(const Rect& area) const {
    for (auto& i : all)
        if (i.placed && i.at.hits(area)) return false;
    return true;
}

std::vector<Rect> gameHud(const Screen& s) {
    float k = s.scale, middle = s.w / 2;
    std::vector<Rect> out = {{middle - 400 * k, 0, 800 * k, 46 * k}, {middle - 450 * k, s.h - 140 * k, 900 * k, 140 * k}, {0, s.h * 0.25f, 290 * k, s.h * 0.34f}, {s.w - 230 * k, 98 * k, 230 * k, 180 * k}};
    auto put = [&](float wide, float top, float bottom) { out.push_back({middle - wide / 2 * k, top, wide * k, bottom - top}); };
    if (s.hud & Alerts) put(460, 46 * k, std::max(112 * k, s.h * 0.1f + 22 * k));
    if (s.hud & Wanted) put(350, 94 * k, 146 * k);
    if (s.hud & Popup) put(420, 100 * k, 280 * k);
    if (s.hud & Talking) put(710, s.h * 0.6f, s.h - 130 * k), put(410, s.h * 0.5f - 15 * k, s.h * 0.5f + 95 * k);
    if (s.hud & Cuffing) put(510, s.h - 220 * k, s.h - 140 * k);
    return out;
}
}
