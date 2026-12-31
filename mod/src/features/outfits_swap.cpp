#include "outfits.hpp"
#include <algorithm>
#include <map>

namespace outfits {
using namespace inv;

int colourOf(const std::string& key) {
    size_t at = key.rfind("|c");
    return at == std::string::npos ? anyColour : atoi(key.c_str() + at + 2);
}

int Plan::missing() const { return (int)std::count(states.begin(), states.end(), State::Missing); }

struct Draft {
    const Closet& closet;
    Plan out;
    std::map<Slot*, int> left;
    Slots freed;
    struct Off { Slot* worn; Slot* source; };
    std::vector<Off> off;

    int count(Slot* s) const {
        auto it = left.find(s);
        return it == left.end() ? s->count() : it->second;
    }
    Slot* seek(const Piece& p, bool exact) const {
        for (auto* from : {&closet.bar, &closet.pack})
            for (Slot* s : *from)
                if (s && count(s) > 0 && s->canGive() && s->id() == p.id && (!exact || p.colour < 0 || colourOf(s->key()) == p.colour)) return s;
        return nullptr;
    }
    bool leaves(Slot* worn, Slot* source) {
        if (!worn->count()) return true;
        if (!worn->canGive()) return false;
        off.push_back({worn, source});
        return true;
    }
    void write(Slot* slot, const Item& item, int amount, const std::string& key = "") { out.changes.push_back({slot, amount > 0 ? item : nullptr, amount, key}); }
};

static State swap(Draft& d, const Piece& p) {
    Slot* worn = d.closet.worn[p.part];
    if (!worn) return State::Missing;
    bool same = worn->count() && worn->id() == p.id, exact = same && (p.colour < 0 || colourOf(worn->key()) == p.colour);
    if (exact) return State::Worn;
    Slot* from = d.seek(p, true);
    State found = from ? State::Ready : State::OtherColour;
    if (!from && same) return State::OtherColour;
    if (!from) from = d.seek(p, false);
    if (!from || !worn->canTake() || !worn->allows(from->held()) || !d.leaves(worn, from)) return State::Missing;
    int rest = d.count(from) - 1;
    d.left[from] = rest;
    d.write(worn, from->held(), 1, from->key());
    if (!rest) d.freed.push_back(from);
    return found;
}

static Slot* spotFor(Draft& d, Slots& spots, const Draft::Off& off) {
    Item item = off.worn->held();
    auto fits = [&](Slot* s) { return s->canTake() && s->allows(item); };
    auto own = std::find(spots.begin(), spots.end(), off.source);
    if (own == spots.end() || !fits(*own)) own = std::find_if(spots.begin(), spots.end(), fits);
    if (own == spots.end()) return nullptr;
    Slot* out = *own;
    spots.erase(own);
    d.left.erase(out);
    return out;
}

static void stow(Draft& d) {
    Slots spots = d.freed;
    for (Slot* s : d.closet.pack)
        if (s && !s->count()) spots.push_back(s);
    for (auto& off : d.off) {
        Slot* to = spotFor(d, spots, off);
        if (to) d.write(to, off.worn->held(), off.worn->count(), off.worn->key());
        else d.out.lacking++;
    }
    for (auto& [slot, rest] : d.left) d.write(slot, slot->held(), rest, slot->key());
    if (d.out.lacking) d.out.changes.clear();
}

Plan plan(const Preset& preset, const Closet& closet) {
    Draft d{closet, {}, {}, {}, {}};
    unsigned listed = 1u << Top | 1u << Bottom;
    for (auto& p : preset.pieces) {
        listed |= 1u << p.part;
        d.out.states.push_back(swap(d, p));
    }
    for (int i = 0; i < PartCount && d.out.missing() < (int)preset.pieces.size(); i++) {
        Slot* worn = closet.worn[i];
        if (listed >> i & 1 || !worn || !worn->count() || !d.leaves(worn, nullptr)) continue;
        d.write(worn, nullptr, 0);
    }
    stow(d);
    return d.out;
}

Plan gift(const Closet& closet, const std::vector<std::pair<int, Item>>& made) {
    Draft d{closet, {}, {}, {}, {}};
    for (auto& [part, item] : made) {
        Slot* worn = closet.worn[part];
        if (item && worn && worn->canTake() && worn->allows(item) && d.leaves(worn, nullptr)) d.write(worn, item, 1);
    }
    stow(d);
    return d.out;
}

static void write(const Change& c) {
    if (c.item) c.slot->put(c.item);
    else if (c.slot->count()) c.slot->clear();
}

static bool holds(const Change& c) { return c.slot->count() == c.count && (!c.count || c.key.empty() || c.slot->key() == c.key); }

static bool copies(std::vector<Change>& changes) {
    for (auto& c : changes)
        if (c.count && !(c.item = c.slot->copy(c.item, c.count))) return false;
    return true;
}

static bool restore(const std::vector<Change>& before) {
    for (int round = 0; round < 3; round++) {
        for (auto& c : before)
            if (!holds(c)) write(c);
        if (std::all_of(before.begin(), before.end(), holds)) return true;
    }
    return false;
}

Result apply(const Plan& plan) {
    if (!plan.possible()) return Result::Undone;
    std::vector<Change> before, after = plan.changes;
    for (auto& c : after) {
        int count = c.slot->count();
        before.push_back({c.slot, c.slot->held(), count, count ? c.slot->key() : ""});
    }
    if (!copies(before) || !copies(after)) return Result::Undone;
    for (auto& c : after) {
        write(c);
        if (!holds(c)) return restore(before) ? Result::Undone : Result::Broken;
    }
    return Result::Done;
}
}
