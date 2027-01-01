#pragma once
#include <string>
#include <vector>

namespace layout {
enum class Place { Top, Notice, Middle, Lower, Corner, Board };

enum Hud : unsigned { Alerts = 1, Wanted = 2, Popup = 4, Talking = 8, Cuffing = 16, Unknown = Alerts | Wanted };

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool hits(const Rect& o, float gap = 0) const { return x < o.x + o.w + gap && o.x < x + w + gap && y < o.y + o.h + gap && o.y < y + h + gap; }
};

struct Screen {
    float w = 0, h = 0, scale = 1;
    bool covered = false;
    unsigned hud = Unknown;
};

struct Item {
    std::string id;
    Place place = Place::Top;
    float w = 0, h = 0;
    int rank = 0, asked = -1;
    long order = 0;
    Rect at, target;
    bool placed = false, fits = false;
    float shown = 0, stuck = 0;
};

class Board {
public:
    void frame(int number, const Screen& screen, float dt);
    const Item& ask(const std::string& id, Place place, float w, float h, int rank);
    void keep(const Rect& area);
    bool clear(const Rect& area) const;
    float room(Place place) const;
    const std::vector<Item>& items() const { return all; }
    const std::vector<Rect>& kept() const { return blocked; }

private:
    bool allowed(const Item& i) const { return !now.covered || i.place == Place::Notice; }
    void range(Place place, float& from, float& to) const;
    void aim();
    bool open(const Rect& r, const Item* self) const;
    void drop(Item& i);
    std::vector<Item> all;
    std::vector<Rect> blocked, coming;
    Screen now;
    int current = -1;
    long counter = 0;
};

std::vector<Rect> gameHud(const Screen& screen);
}
