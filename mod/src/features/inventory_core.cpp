#include "inventory_core.hpp"
#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>

namespace inv {
static bool putInto(Slot& slot, const Item& item, int amount) {
    if (slot.held()) return false;
    Item fresh = slot.copy(item, amount);
    if (!fresh) return false;
    slot.put(fresh);
    return slot.held() && slot.count() == amount;
}

static bool changeBy(Slot& slot, int by) {
    int before = slot.count();
    slot.change(by);
    return slot.count() == before + by;
}

static bool empty(Slot& slot) {
    if (slot.held()) slot.clear();
    return !slot.held();
}

struct Journal {
    struct Entry { Slot* slot; Item item; int count; };
    std::vector<Entry> entries;
    bool kept = false;

    void note(Slot& slot) {
        for (auto& e : entries)
            if (e.slot == &slot) return;
        Item item = slot.held();
        entries.push_back({&slot, item ? slot.copy(item, slot.count()) : nullptr, slot.count()});
    }
    void undo() {
        for (auto& e : entries) {
            if (!e.item) empty(*e.slot);
            else if (e.slot->count() != e.count || !e.slot->stacks(e.item)) {
                empty(*e.slot);
                if (!putInto(*e.slot, e.item, e.count)) putInto(*e.slot, e.item, e.count);
            }
        }
        entries.clear();
    }
};

static Moved swap(Slot& from, Slot& to) {
    if (!to.canGive() || !from.canTake() || !from.allows(to.held())) return {Outcome::Refused};
    int a = from.count(), b = to.count();
    Item one = from.held(), two = to.held();
    Journal journal;
    journal.note(from);
    journal.note(to);
    if (empty(to) && empty(from) && putInto(to, one, a) && putInto(from, two, b)) return {Outcome::Done, a};
    journal.undo();
    return {Outcome::Failed};
}

Moved transfer(Slot& from, Slot& to, int amount) {
    Item item = from.held();
    if (&from == &to || !item || amount <= 0 || from.count() <= 0) return {};
    amount = std::min(amount, from.count());
    bool fresh = !to.held();
    if (!from.canGive() || !to.canTake() || !to.allows(item)) return {Outcome::Refused};
    if (fresh) {
        amount = std::min(amount, std::max(1, from.limit(item)));
        if (!putInto(to, item, amount)) {
            empty(to);
            return {Outcome::Failed};
        }
    } else if (to.stacks(item)) {
        amount = std::min(amount, to.limit(item) - to.count());
        if (amount <= 0) return {Outcome::Full};
        int before = to.count();
        if (!changeBy(to, amount)) {
            if (to.count() != before) to.change(before - to.count());
            return {Outcome::Failed};
        }
    } else {
        return amount == from.count() ? swap(from, to) : Moved{Outcome::Refused};
    }
    int before = from.count();
    if (changeBy(from, -amount)) return {Outcome::Done, amount};
    if (from.count() == before) {
        if (fresh) empty(to);
        else to.change(-amount);
    }
    return {Outcome::Failed};
}

int room(const Item& item, const Slots& to) {
    if (!item) return 0;
    long long sum = 0;
    for (Slot* s : to) {
        if (!s->canTake() || !s->allows(item)) continue;
        if (!s->held()) sum += std::max(1, s->limit(item));
        else if (s->stacks(item)) sum += std::max(0, s->limit(item) - s->count());
    }
    return (int)std::min<long long>(sum, INT_MAX);
}

int place(const Item& item, int amount, const Slots& to) {
    int left = item ? amount : 0;
    for (int pass = 0; pass < 2; pass++)
        for (Slot* s : to) {
            if (left <= 0) return amount;
            if (!s->canTake() || !s->allows(item) || !!s->held() == (pass == 1)) continue;
            if (pass == 0 && !s->stacks(item)) continue;
            int n = std::min(left, pass ? std::max(1, s->limit(item)) : s->limit(item) - s->count());
            if (n <= 0) continue;
            int before = s->count();
            if (pass ? putInto(*s, item, n) : changeBy(*s, n)) left -= n;
            else left -= std::clamp(s->count() - before, 0, left);
        }
    return amount - std::max(0, left);
}

Moved quick(Slot& from, int amount, const Slots& to) {
    Item item = from.held();
    if (!item) return {};
    int left = std::min(amount, from.count()), done = 0;
    Moved last{Outcome::Full};
    for (int pass = 0; pass < 2; pass++)
        for (Slot* s : to) {
            if (left <= 0 || !from.held()) break;
            if (s == &from || !!s->held() == (pass == 1) || (pass == 0 && !s->stacks(item))) continue;
            if (!s->canTake() || !s->allows(item)) continue;
            Moved m = transfer(from, *s, left);
            left -= m.amount;
            done += m.amount;
            if (m.outcome == Outcome::Failed || m.outcome == Outcome::Refused) last = m;
            if (m.outcome == Outcome::Failed) return {Outcome::Failed, done};
        }
    return done ? Moved{Outcome::Done, done} : last;
}

void sort(const Slots& slots) {
    Slots use;
    for (Slot* s : slots)
        if (s->canTake() && (!s->held() || s->canGive())) use.push_back(s);
    for (size_t i = 0; i < use.size(); i++)
        for (size_t j = i + 1; j < use.size() && use[i]->held(); j++)
            if (Item other = use[j]->held(); other && use[i]->stacks(other)) transfer(*use[j], *use[i], use[j]->count());
    auto rank = [](Slot* s) { return s->held() ? "0" + s->order() : std::string("1"); };
    for (size_t i = 0; i < use.size(); i++) {
        size_t best = i;
        for (size_t j = i + 1; j < use.size(); j++)
            if (rank(use[j]) < rank(use[best])) best = j;
        if (best != i) transfer(*use[best], *use[i], use[best]->count());
    }
}

int total(const Slots& slots, const std::string& id) {
    int n = 0;
    for (Slot* s : slots)
        if (s->held() && s->canGive() && s->id() == id) n += s->count();
    return n;
}

std::string dropFrom(Slot& from, int amount, const Spawn& spawn) {
    Item item = from.held();
    if (!item || amount <= 0 || from.count() <= 0 || !from.canGive() || !spawn) return "That item cannot be dropped.";
    amount = std::min(amount, from.count());
    Item copy = from.copy(item, amount);
    if (!copy) return "The game refused the drop. Nothing was changed.";
    Journal journal;
    journal.note(from);
    std::string problem = changeBy(from, -amount) ? spawn(copy) : "The game refused the drop. Nothing was changed.";
    if (!problem.empty()) journal.undo();
    return problem;
}

std::string receive(const Item& item, int amount, const Slots& to) {
    if (!item || amount <= 0) return "That item cannot be picked up.";
    if (room(item, to) < amount) return "There is no room for that.";
    Journal journal;
    for (Slot* s : to) journal.note(*s);
    if (place(item, amount, to) == amount) return "";
    journal.undo();
    return "The game refused the item.";
}

static Slot* at(Sets& sets, Ref ref) {
    if (ref.area < 0 || ref.area >= AreaCount || ref.index < 0 || ref.index >= (int)sets.area[ref.area].size()) return nullptr;
    return sets.area[ref.area][ref.index];
}

static Slots targets(Sets& sets, int area) {
    auto join = [&](std::initializer_list<int> order) {
        Slots out;
        for (int a : order) out.insert(out.end(), sets.area[a].begin(), sets.area[a].end());
        return out;
    };
    bool box = !sets.area[Box].empty();
    if (area == Box || area == Wear) return join({Back, Bar});
    if (box) return join({Box});
    return area == Back ? join({Wear, Bar}) : join({Back});
}

static std::string explain(Moved m) {
    if (m.outcome == Outcome::Refused) return "That item does not go there.";
    if (m.outcome == Outcome::Full) return "There is no room for that.";
    if (m.outcome == Outcome::Failed) return "The game refused the move. Nothing was changed.";
    return "";
}

std::string perform(const Action& action, Sets& sets, const Spawn& spawn) {
    if (action.verb == Verb::Sort) {
        if (action.from.area >= 0 && action.from.area < AreaCount) sort(sets.area[action.from.area]);
        return "";
    }
    if (action.verb == Verb::TakeAll) {
        Moved worst;
        for (Slot* s : sets.area[Box])
            if (s->held() && s->canGive()) {
                Moved m = quick(*s, s->count(), targets(sets, Box));
                if (m.outcome != Outcome::Done) worst = m;
            }
        return explain(worst);
    }
    Slot* from = at(sets, action.from);
    if (!from || !from->held()) return "That item is no longer there.";
    if (from->key() != action.key) return "That item has changed. Try again.";
    if (action.verb == Verb::Drop) return dropFrom(*from, action.amount, spawn);
    if (action.verb == Verb::Quick) return explain(quick(*from, action.amount, targets(sets, action.from.area)));
    Slot* to = at(sets, action.to);
    return to ? explain(transfer(*from, *to, action.amount)) : "That place is no longer there.";
}

std::vector<float> spreadCash(float amount, const std::vector<float>& held) {
    std::vector<float> out(held.size());
    for (bool empty : {false, true})
        for (size_t i = 0; i < held.size(); i++) {
            if (held[i] < 0 || (held[i] == 0) != empty) continue;
            out[i] = std::clamp(cashPerSlot - held[i], 0.f, std::max(amount, 0.f));
            amount -= out[i];
        }
    return out;
}

const Recipe* recipeOf(const std::vector<Recipe>& all, const std::string& id) {
    for (auto& r : all)
        if (r.id == id) return &r;
    return nullptr;
}

int possible(const Recipe& recipe, const Slots& from) {
    int most = INT_MAX;
    for (auto& p : recipe.parts) most = std::min(most, total(from, p.id) / p.amount);
    return recipe.parts.empty() ? 0 : most;
}

Craft craft(const Recipe& recipe, const Item& output, const Slots& from, const Slots& to) {
    if (!output) return Craft::Failed;
    if (possible(recipe, from) < 1) return Craft::Missing;
    Journal journal;
    for (auto* set : {&from, &to})
        for (Slot* s : *set) journal.note(*s);
    for (auto& p : recipe.parts) {
        int left = p.amount;
        for (auto i = from.rbegin(); i != from.rend() && left > 0; ++i) {
            Slot* s = *i;
            if (!s->held() || !s->canGive() || s->id() != p.id) continue;
            int n = std::min(left, s->count());
            if (!changeBy(*s, -n)) {
                journal.undo();
                return Craft::Failed;
            }
            left -= n;
        }
    }
    if (room(output, to) < recipe.amount) {
        journal.undo();
        return Craft::Full;
    }
    if (place(output, recipe.amount, to) == recipe.amount) return Craft::Done;
    journal.undo();
    return Craft::Failed;
}

bool advance(std::vector<Job>& queue, float dt, const std::function<std::string(const std::string&)>& finish) {
    if (queue.empty()) return false;
    Job& job = queue.front();
    job.elapsed += dt;
    job.retry -= dt;
    if (job.retry > 0) return false;
    std::string problem = finish(job.id);
    job.waiting = problem == "wait" ? "" : problem;
    if (problem == "wait") return false;
    if (!problem.empty()) {
        job.retry = 1;
        return false;
    }
    job.elapsed = 0;
    if (--job.left <= 0) queue.erase(queue.begin());
    return true;
}

static std::vector<std::string> split(const std::string& text, char mark) {
    std::vector<std::string> out;
    std::istringstream s(text);
    for (std::string part; std::getline(s, part, mark);) out.push_back(part);
    return out;
}

static bool pair(const std::string& text, Part& out) {
    std::istringstream s(text);
    std::string extra;
    out = {};
    if (!(s >> out.id)) return false;
    if (!(s >> out.amount)) out.amount = 1, s.clear();
    return !(s >> extra) && out.amount > 0 && out.amount <= 1000;
}

std::vector<Recipe> readRecipes(const std::string& text, std::vector<std::string>* problems) {
    std::vector<Recipe> out;
    int number = 0;
    for (std::string line : split(text, '\n')) {
        number++;
        line = line.substr(0, line.find('#'));
        if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
        auto cols = split(line, '|');
        Recipe r;
        Part product;
        bool good = cols.size() == 3 && pair(cols[0], product) && sscanf(cols[1].c_str(), "%f", &r.seconds) == 1;
        r.id = product.id;
        r.amount = product.amount;
        if (good)
            for (auto& each : split(cols[2], ',')) {
                Part p;
                good &= pair(each, p) && p.id != r.id;
                r.parts.push_back(p);
            }
        r.seconds = std::clamp(r.seconds, 1.f, 3600.f);
        good = good && !r.parts.empty() && !recipeOf(out, r.id);
        if (good) out.push_back(r);
        else if (problems) problems->push_back("line " + std::to_string(number));
    }
    return out;
}

static unsigned long long checksum(const std::string& text) {
    unsigned long long h = 1469598103934665603ull;
    for (unsigned char c : text) h = (h ^ c) * 1099511628211ull;
    return h;
}

static std::string escape(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out += c;
    }
    return out;
}

static std::string unescape(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] != '\\' || i + 1 >= text.size()) out += text[i];
        else {
            char c = text[++i];
            out += c == 'n' ? '\n' : c == 'r' ? '\r' : c;
        }
    }
    return out;
}

std::string encode(const Stored& s) {
    std::string out = "leet-inventory 1\nnumber " + std::to_string(s.number) + "\nplayer " + escape(s.player) + "\nstamp " + escape(s.stamp) + "\nhotbar " + escape(s.hotbar) + "\nwhen " + escape(s.when) + "\n";
    for (auto& [index, json] : s.items) out += "item " + std::to_string(index) + " " + escape(json) + "\n";
    for (auto& [id, left] : s.queue) out += "queue " + std::to_string(left) + " " + escape(id) + "\n";
    for (auto& drop : s.drops) out += "drop " + escape(drop) + "\n";
    if (!s.ages.empty()) out += "ages " + escape(s.ages) + "\n";
    char end[40];
    snprintf(end, sizeof end, "end %016llx\n", checksum(out));
    return out + end;
}

std::optional<Stored> decode(const std::string& text) {
    size_t end = text.rfind("\nend ");
    if (end == std::string::npos || text.rfind("leet-inventory 1\n", 0) != 0) return {};
    char want[40];
    snprintf(want, sizeof want, "end %016llx\n", checksum(text.substr(0, end + 1)));
    if (text.substr(end + 1) != want) return {};
    Stored s;
    for (auto& line : split(text.substr(0, end), '\n')) {
        size_t gap = line.find(' ');
        std::string word = line.substr(0, gap), rest = gap == std::string::npos ? "" : line.substr(gap + 1);
        if (word == "number") s.number = atoi(rest.c_str());
        if (word == "player") s.player = unescape(rest);
        if (word == "stamp") s.stamp = unescape(rest);
        if (word == "hotbar") s.hotbar = unescape(rest);
        if (word == "when") s.when = unescape(rest);
        if (word == "drop") s.drops.push_back(unescape(rest));
        if (word == "ages") s.ages = unescape(rest);
        if (word != "item" && word != "queue") continue;
        size_t next = rest.find(' ');
        if (next == std::string::npos) continue;
        int n = atoi(rest.c_str());
        std::string value = unescape(rest.substr(next + 1));
        if (word == "item") s.items.push_back({n, value});
        else s.queue.push_back({value, n});
    }
    return s;
}

int choose(const std::vector<Stored>& files, const std::string& stamp, const std::string& hotbar) {
    int best = -1, bestScore = -1;
    for (int i = 0; i < (int)files.size(); i++) {
        int score = (files[i].hotbar == hotbar ? 4 : 0) + (!stamp.empty() && files[i].stamp == stamp ? 2 : 0);
        if (score > bestScore || (score == bestScore && files[i].number > files[best].number)) best = i, bestScore = score;
    }
    return best;
}

std::string safeName(const std::string& text) {
    std::string out;
    for (unsigned char c : text) out += isalnum(c) || c == '_' || c == '-' ? (char)c : '_';
    return out.substr(0, 60);
}

std::string stampOf(const std::string& file) {
    std::string out;
    for (auto name : {"\"ElapsedDays\"", "\"TimeOfDay\"", "\"Playtime\""}) {
        size_t p = file.find(name);
        if (p == std::string::npos || (p = file.find(':', p)) == std::string::npos) return "";
        out += (out.empty() ? "" : "-") + std::to_string(atoi(file.c_str() + p + 1));
    }
    return out;
}

static std::string restOf(std::istringstream& s) {
    if (s.peek() == ' ') s.get();
    return std::string(std::istreambuf_iterator<char>(s), {});
}

std::string encodeDrop(const Drop& d) {
    char text[200];
    snprintf(text, sizeof text, "%u %.3f %.3f %.3f %.1f %.3f %.3f %.3f ", d.id, d.at[0], d.at[1], d.at[2], d.yaw, d.speed[0], d.speed[1], d.speed[2]);
    return text + d.item;
}

static bool sane(const Drop& d) {
    for (int i = 0; i < 3; i++)
        if (!(std::fabs(d.at[i]) < 100000) || !(std::fabs(d.speed[i]) < 30)) return false;
    return std::fabs(d.yaw) < 100000 && !d.item.empty() && d.item.size() < 4000;
}

std::optional<Drop> decodeDrop(const std::string& text) {
    std::istringstream s(text);
    Drop d;
    if (!(s >> d.id >> d.at[0] >> d.at[1] >> d.at[2] >> d.yaw >> d.speed[0] >> d.speed[1] >> d.speed[2])) return {};
    d.item = restOf(s);
    return sane(d) ? std::optional(d) : std::nullopt;
}

std::string encodeAsk(const Ask& a) {
    return std::to_string(a.seq) + (a.take ? " take " + std::to_string(a.drop.id) : (a.drop.kept ? " spill " : " put ") + encodeDrop(a.drop));
}

std::optional<Ask> decodeAsk(const std::string& text) {
    std::istringstream s(text);
    Ask a;
    std::string verb;
    if (!(s >> a.seq >> verb)) return {};
    a.take = verb == "take";
    if (a.take) return s >> a.drop.id ? std::optional(a) : std::nullopt;
    auto drop = verb == "put" || verb == "spill" ? decodeDrop(restOf(s)) : std::nullopt;
    if (!drop) return {};
    a.drop = *drop;
    a.drop.kept = verb == "spill";
    return a;
}

std::string encodeAnswer(const Answer& a) { return std::to_string(a.seq) + (a.ok ? " ok " : " no ") + a.item; }

std::optional<Answer> decodeAnswer(const std::string& text) {
    std::istringstream s(text);
    Answer a;
    std::string word;
    if (!(s >> a.seq >> word) || (word != "ok" && word != "no")) return {};
    a.ok = word == "ok";
    a.item = restOf(s);
    return a;
}

Drop* Ground::find(unsigned id) {
    for (auto& d : all)
        if (d.id == id) return &d;
    return nullptr;
}

unsigned Ground::add(Drop drop) {
    if (full()) return 0;
    drop.id = next++;
    all.push_back(drop);
    return drop.id;
}

std::optional<Drop> Ground::remove(unsigned id) {
    for (auto i = all.begin(); i != all.end(); ++i)
        if (i->id == id) {
            Drop out = *i;
            all.erase(i);
            return out;
        }
    return {};
}

std::optional<Answer> Ground::serve(unsigned long long who, const std::string& text, const std::function<bool(const std::string&)>& valid) {
    auto ask = decodeAsk(text);
    if (!ask || served[who] == ask->seq) return {};
    served[who] = ask->seq;
    if (!ask->take) return Answer{ask->seq, valid(ask->drop.item) && add(ask->drop) != 0, ""};
    auto taken = remove(ask->drop.id);
    return Answer{ask->seq, taken.has_value(), taken ? taken->item : ""};
}
}
