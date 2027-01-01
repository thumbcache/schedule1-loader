#include "police_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>

namespace crime {
const char* const deedNames[(int)Deed::Count] = {"robbery", "burglary", "heist", "gang fight", "raid", "drug deal"};

float flat(Spot a, Spot b) { return std::hypot(a.x - b.x, a.z - b.z); }

bool file(std::vector<Call>& calls, Call call) {
    call.stars = std::clamp(call.stars, 1, 4);
    call.left = std::clamp(call.left, 0.f, 600.f);
    for (auto& c : calls) {
        if (c.who != call.who || c.deed != call.deed || flat(c.at, call.at) > 40) continue;
        c.stars = std::max(c.stars, call.stars), c.left = std::min(c.left, call.left), c.seen |= call.seen;
        return false;
    }
    if (calls.size() >= 8) return false;
    calls.push_back(std::move(call));
    return true;
}

std::vector<Call> due(std::vector<Call>& calls, float dt) {
    std::vector<Call> out;
    std::erase_if(calls, [&](Call& c) {
        if ((c.left -= dt) > 0) return false;
        out.push_back(c);
        return true;
    });
    return out;
}

int officers(int stars, bool seen, int bounty) {
    int count = seen ? std::clamp(stars, 1, 4) : stars > 2 ? 3 : 2;
    return std::min(4, count + (bounty >= heavyFrom));
}

int blocks(int stars, bool seen, int bounty) {
    if (!seen) return stars >= 4;
    return std::clamp(stars - 2 + (bounty >= heavyFrom), 0, 2);
}

int worth(Deed deed, int stars) {
    static const int base[(int)Deed::Count] = {100, 80, 400, 60, 0, 120};
    return base[(int)deed] * (1 + std::clamp(stars, 1, 4)) / 2;
}

int owed(const Book& book, const std::string& who) {
    auto it = book.debts.find(who);
    return it == book.debts.end() ? 0 : it->second.amount;
}

void add(Book& book, const std::string& who, int amount, int day) {
    if (who.empty() || !amount) return;
    Debt& d = book.debts[who];
    if (amount > 0) d.day = day;
    d.amount = std::clamp(d.amount + std::clamp(amount, -bountyMost, bountyMost), 0, bountyMost);
    if (!d.amount) book.debts.erase(who);
}

bool cool(Book& book, int day) {
    bool changed = false;
    std::erase_if(book.debts, [&](auto& entry) {
        Debt& d = entry.second;
        if (d.day > day) d.day = day;
        for (; d.day < day && d.amount > 0; d.day++) d.amount = std::max(0, d.amount - std::max(25, d.amount / 10)), changed = true;
        return d.amount <= 0;
    });
    return changed;
}

void served(Book& book, const std::string& who) {
    auto it = book.debts.find(who);
    if (it != book.debts.end() && (it->second.amount /= 2) < 25) book.debts.erase(it);
}

int startPayment(Book& book, const std::string& who, int amount, float balance) {
    int price = std::min(amount, owed(book, who));
    if (price < 1 || balance < (float)price || !book.paying.empty()) return 0;
    book.paying.push_back({book.next++, who, price, balance});
    return book.paying.back().number;
}

std::string billOf(int number) { return "Police record " + std::to_string(number); }

static void paid(Book& book, const Payment& p) { add(book, p.who, -p.price, 0); }

bool settle(Book& book, const std::function<bool(const std::string&)>& billed) {
    return std::erase_if(book.paying, [&](const Payment& p) {
        if (!billed(billOf(p.number))) return false;
        paid(book, p);
        return true;
    }) > 0;
}

void cancel(Book& book, int number) {
    std::erase_if(book.paying, [&](const Payment& p) { return p.number == number; });
}

void resolve(Book& book, float balance) {
    for (auto& p : book.paying)
        if (balance <= p.before - p.price + 0.5f) paid(book, p);
    book.paying.clear();
}

const char* standing(int bounty) {
    if (bounty >= heavyFrom) return "Every officer in town knows your face.";
    if (bounty >= undercoverFrom) return "Undercover officers may pose as buyers.";
    if (bounty >= detectiveFrom) return "Detectives look into what you do.";
    return bounty ? "A small matter. It will blow over." : "The police want nothing from you.";
}

int rise(Watch& watch, int level) {
    static const int price[] = {0, 0, 25, 75, 200};
    level = std::clamp(level, 0, 4);
    watch.level = level;
    if (!level) return watch.top = 0;
    if (level <= watch.top) return 0;
    int more = price[level] - price[watch.top];
    watch.top = level;
    return more;
}

bool suspicious(Search& search, Spot player, bool seen, float dt) {
    bool close = flat(search.at, player) < 30 && std::fabs(search.at.y - player.y) < 8;
    search.noticed = close && seen ? search.noticed + dt : 0;
    return search.noticed >= 2;
}

Turn step(Case& c, bool standing, bool seesCulprit, float dt) {
    if (!c.here) {
        if ((c.wait -= dt) > 0) return Turn::None;
        c.here = true;
        return Turn::Come;
    }
    if (!standing || (c.left -= dt) <= 0) return Turn::Go;
    c.proof = std::max(0.f, c.proof + (seesCulprit ? dt / 8 : -dt / 40));
    return c.proof >= 1 ? Turn::Proven : Turn::None;
}

int count(unsigned signs) { return __builtin_popcount(signs); }

bool sendPolice(int bounty, int honestInARow, const Dice& dice) {
    if (bounty < undercoverFrom) return false;
    return honestInARow >= 2 || dice(bounty >= heavyFrom ? 2 : 3) == 0;
}

static std::string pick(const Dice& dice, const std::vector<const char*>& lines) { return lines[dice((int)lines.size())]; }

Visitor visitor(bool police, const Dice& dice) {
    static const unsigned all[] = {SignPay, SignSource, SignRadio, SignStiff};
    Visitor v;
    v.police = police;
    if (police) {
        unsigned first = all[dice(4)], second;
        do second = all[dice(4)];
        while (second == first);
        v.signs = first | second;
    } else if (dice(3) == 0) v.signs = all[1 + dice(3)];
    v.factor = v.signs & SignPay ? 1.5f + 0.1f * dice(4) : 0.75f + 0.05f * dice(5);
    if (v.signs & SignRadio) v.mutter = pick(dice, {"...yes, I see them now...", "...copy, going in...", "...stay on this channel..."});
    v.greeting = v.signs & SignStiff ? pick(dice, {"Good day. I would like to purchase narcotics from you.", "Hello, fellow customer. Do you sell illegal drugs here?"})
                                     : pick(dice, {"Hey. You holding?", "Heard you're the one to talk to.", "Got anything on you today?"});
    v.answer = v.signs & SignSource ? pick(dice, {"Never mind that. Who do you buy it from? I need a name.", "Just curious. Where do you make it? What street?"})
                                    : pick(dice, {"It's for the weekend. That's all.", "Rough week. You in or not?", "A friend told me. Come on, I'm freezing."});
    return v;
}

static std::string clean(const std::string& text, size_t limit) {
    std::string out;
    for (char c : text)
        if (out.size() < limit && (unsigned char)c >= 32 && c != '|') out += c;
    return out;
}
static bool named(const std::string& who) { return !who.empty() && who.size() <= 40 && who.find_first_of(" |\n\r") == std::string::npos; }
static bool sane(Spot s) { return std::isfinite(s.x + s.y + s.z) && std::fabs(s.x) < 5000 && std::fabs(s.y) < 5000 && std::fabs(s.z) < 5000; }
static void put(std::ostream& s, Spot at) { s << ' ' << at.x << ' ' << at.y << ' ' << at.z; }
static bool take(std::istream& s, Spot& at) { return (s >> at.x >> at.y >> at.z) && sane(at); }
static bool take(std::istream& s, Deed& deed) {
    int n;
    if (!(s >> n) || n < 0 || n >= (int)Deed::Count) return false;
    deed = (Deed)n;
    return true;
}

std::string pack(const Book& book) {
    std::ostringstream s;
    s.precision(12);
    s << "book 1 " << book.next << ';';
    for (auto& [who, d] : book.debts) s << "debt " << who << ' ' << d.amount << ' ' << d.day << ';';
    for (auto& p : book.paying) s << "pay " << p.number << ' ' << p.who << ' ' << p.price << ' ' << p.before << ';';
    return s.str();
}

bool unpack(const std::string& text, Book& out) {
    std::istringstream all(text);
    Book book;
    bool known = false;
    for (std::string line; std::getline(all, line, ';');) {
        std::istringstream s(line);
        std::string word, who;
        s >> word;
        if (word == "book") {
            int version;
            known = s >> version >> book.next && version == 1 && book.next > 0;
        } else if (word == "debt") {
            Debt d;
            if (!(s >> who >> d.amount >> d.day) || !named(who) || d.amount < 1 || d.amount > bountyMost) return false;
            book.debts[who] = d;
        } else if (word == "pay") {
            Payment p;
            if (!(s >> p.number >> p.who >> p.price >> p.before) || !named(p.who) || p.price < 1) return false;
            book.paying.push_back(p);
        }
    }
    if (!known) return false;
    out = std::move(book);
    return true;
}

std::string pack(const Shared& shared) {
    std::ostringstream s;
    for (auto& [who, amount] : shared.debts) s << "debt " << who << ' ' << amount << '\n';
    for (auto& o : shared.orders) {
        s << "order " << o.serial << ' ' << o.who << ' ' << o.level << ' ' << (int)o.deed;
        put(s, o.at);
        s << '\n';
    }
    for (auto& n : shared.news) s << "news " << n.serial << ' ' << n.who << ' ' << clean(n.text, 160) << '\n';
    return s.str();
}

Shared read(const std::string& text) {
    Shared out;
    std::istringstream all(text);
    for (std::string line; std::getline(all, line);) {
        std::istringstream s(line);
        std::string word, who;
        s >> word;
        if (word == "debt") {
            int amount;
            if (s >> who >> amount && named(who)) out.debts[who] = std::clamp(amount, 0, bountyMost);
        } else if (word == "order") {
            Order o;
            if (s >> o.serial >> o.who >> o.level && named(o.who) && o.level >= 1 && o.level <= 4 && take(s, o.deed) && take(s, o.at)) out.orders.push_back(o);
        } else if (word == "news") {
            News n;
            if (!(s >> n.serial >> n.who) || !named(n.who)) continue;
            s.get();
            std::getline(s, n.text);
            n.text = clean(n.text, 160);
            out.news.push_back(n);
        }
    }
    return out;
}

std::string pack(const Request& r) {
    std::ostringstream s;
    if (r.what == Request::Tell) {
        s << "tell " << (int)r.call.deed << ' ' << r.call.stars << ' ' << r.call.left << ' ' << r.call.seen;
        put(s, r.call.at);
    }
    if (r.what == Request::Raise) s << "raise " << r.amount;
    if (r.what == Request::Pay) s << "pay " << r.amount;
    return s.str();
}

Request ask(const std::string& text) {
    Request r;
    std::istringstream s(text);
    std::string word;
    s >> word;
    if (word == "tell" && take(s, r.call.deed) && s >> r.call.stars >> r.call.left >> r.call.seen && std::isfinite(r.call.left) && take(s, r.call.at)) r.what = Request::Tell;
    if (word == "raise" && s >> r.amount && r.amount > 0 && r.amount <= 2000) r.what = Request::Raise;
    if (word == "pay" && s >> r.amount && r.amount > 0 && r.amount <= bountyMost) r.what = Request::Pay;
    return r;
}
}
