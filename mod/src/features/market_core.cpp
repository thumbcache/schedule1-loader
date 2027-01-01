#include "market_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace market {
static constexpr const char* mark = "market1";

static unsigned mix(unsigned long long v) {
    v += 0x9E3779B97F4A7C15ull;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ull;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBull;
    return (unsigned)(v ^ (v >> 31));
}
static unsigned draw(const Board& b, const Good& g, unsigned salt) {
    unsigned long long name = 1469598103934665603ull;
    for (unsigned char c : g.id) name = (name ^ c) * 1099511628211ull;
    return mix(name ^ mix(((unsigned long long)b.seed << 32) | (unsigned)(b.period * 8 + (int)salt)));
}

const Good* goodOf(const std::string& id) {
    for (auto& g : goods())
        if (g.id == id) return &g;
    return nullptr;
}

int periodOf(int day) { return std::max(day, 0) / periodDays; }
int daysLeft(int day) { return periodDays - std::max(day, 0) % periodDays; }

bool roll(Board& b, int day) {
    if (b.period == periodOf(day)) return false;
    b.period = periodOf(day);
    b.sold.clear();
    return true;
}

std::vector<Offer> offers(const Board& b) {
    std::vector<Offer> out;
    for (auto& g : goods()) {
        if ((int)(draw(b, g, 1) % 100) >= g.chance) continue;
        int stock = 1 + (int)(draw(b, g, 2) % g.most);
        auto sold = b.sold.find(g.id);
        float price = std::round(g.price * (0.9f + 0.05f * (draw(b, g, 3) % 7)) / 5) * 5;
        out.push_back({&g, std::max(0, stock - (sold == b.sold.end() ? 0 : sold->second)), price});
    }
    return out;
}

static std::vector<Pile> crate(unsigned luck) {
    std::vector<const Good*> pool;
    int total = 0;
    for (auto& g : goods())
        if (g.kind == Kind::Part || g.kind == Kind::Ammo) pool.push_back(&g), total += g.chance;
    std::vector<Pile> out;
    for (unsigned i = 0; i < 3 && total; i++) {
        int at = (int)(mix(luck + i * 7919u) % total);
        for (auto* g : pool)
            if ((at -= g->chance) < 0) { out.push_back({g->id, 1}); break; }
    }
    return out;
}

std::vector<Pile> contents(const Good& g, int count, unsigned luck) {
    std::vector<Pile> out;
    if (g.kind == Kind::Crate) {
        for (int i = 0; i < count; i++)
            for (auto& p : crate(luck + i * 104729u)) out.push_back(p);
        return out;
    }
    for (int left = count; left > 0; left -= g.stack) out.push_back({g.id, std::min(left, g.stack)});
    return out;
}

Answer buy(Board& b, uint64_t who, const std::string& id, int count, float shown, float balance, int minute) {
    const Good* g = goodOf(id);
    if (!g || count < 1) return {false, "That is not for sale"};
    for (auto& o : offers(b)) {
        if (o.good != g) continue;
        if (o.left < count) return {false, "Sold out"};
        if (std::fabs(o.price - shown) > 0.5f) return {false, "The price has changed"};
        float price = o.price * count;
        if (std::any_of(b.orders.begin(), b.orders.end(), [](auto& x) { return x.state == State::Paying; })) return {false, "The last payment is still going through"};
        if (!(balance >= price)) return {false, "Not enough money on the card"};
        if ((int)std::count_if(b.orders.begin(), b.orders.end(), [](auto& x) { return x.state != State::Done; }) >= orderKeep) return {false, "Too many open orders"};
        Order n;
        n.number = b.next++, n.who = who, n.good = id, n.count = count, n.paid = price, n.before = balance, n.placed = minute;
        n.ready = minute + 240 + (int)(mix(b.seed + n.number) % 360);
        n.rest = contents(*g, count, mix(((unsigned long long)n.number << 32) | b.seed));
        b.sold[id] += count;
        b.orders.push_back(n);
        return {true, "Ordered. You will hear where to pick it up", price, n.number};
    }
    return {false, "That is not for sale any more"};
}

std::string billOf(const Order& o) { return "Unmarked delivery #" + std::to_string(o.number); }

int settle(Board& b, const std::function<bool(const std::string&)>& billed) {
    int count = 0;
    for (auto& o : b.orders)
        if (o.state == State::Paying && billed(billOf(o))) o.state = State::Paid, count++;
    return count;
}

bool cancel(Board& b, int number) {
    auto o = std::find_if(b.orders.begin(), b.orders.end(), [&](auto& x) { return x.number == number; });
    if (o == b.orders.end()) return false;
    if (auto it = b.sold.find(o->good); it != b.sold.end()) it->second = std::max(0, it->second - o->count);
    b.orders.erase(o);
    return true;
}

int resolve(Board& b, float balance, int minute) {
    std::vector<int> gone;
    for (auto& o : b.orders) {
        if (o.state == State::Paying && balance <= o.before - o.paid + 1) o.state = State::Paid;
        if (o.state == State::Paying || o.placed / 1440 > minute / 1440) gone.push_back(o.number);
    }
    for (int number : gone) cancel(b, number);
    return (int)gone.size();
}

bool deliver(Order& o, const std::string& drop) {
    if (o.state != State::Paid || o.rest.empty()) return false;
    o.rest.erase(o.rest.begin());
    if (o.drop.find(drop) == std::string::npos) o.drop += (o.drop.empty() ? "" : " and ") + drop;
    if (o.rest.empty()) o.state = State::Done;
    return o.rest.empty();
}

std::vector<Order*> due(Board& b, int minute) {
    std::vector<Order*> out;
    for (auto& o : b.orders)
        if (o.state == State::Paid && !o.rest.empty() && minute >= o.ready) out.push_back(&o);
    return out;
}

void tidy(Board& b) {
    int done = 0;
    for (auto& o : b.orders) done += o.state == State::Done;
    std::erase_if(b.orders, [&](auto& o) { return o.state == State::Done && done-- > 4; });
}

std::string carOf(const Good& g) { return g.kind == Kind::Car ? g.id.substr(4) : ""; }

void heat(Board& b, const std::string& guid, int colour, int day) {
    if (guid.empty() || isHot(b, guid)) return;
    b.hot.push_back({guid, colour, day});
    if (b.hot.size() > 16) b.hot.erase(b.hot.begin());
}

bool cool(Board& b, const std::string& guid, int colour, int day) {
    return std::erase_if(b.hot, [&](const Hot& h) { return h.guid == guid && (h.colour != colour || day - h.since >= hotDays || day < h.since); }) > 0;
}

bool isHot(const Board& b, const std::string& guid) {
    return std::any_of(b.hot.begin(), b.hot.end(), [&](const Hot& h) { return h.guid == guid; });
}

std::string numbered(int object) {
    char text[33];
    snprintf(text, sizeof text, "%032x", (unsigned)object);
    return text;
}

Board renamed(const Board& b, const std::map<std::string, std::string>& names) {
    Board out = b;
    out.hot.clear();
    for (auto& h : b.hot)
        if (auto it = names.find(h.guid); it != names.end()) out.hot.push_back({it->second, h.colour, h.since});
    return out;
}

static std::string clean(std::string s) {
    std::replace_if(s.begin(), s.end(), [](unsigned char c) { return c < 32 || c == ';' || c == ',' || c == ':' || c == '='; }, ' ');
    return s;
}

std::string pack(const Board& b) {
    std::ostringstream out;
    out.precision(9);
    out << mark << ';' << b.seed << ',' << b.period << ',' << b.next << ';';
    for (auto& [id, n] : b.sold) out << id << ':' << n << ',';
    out << ';';
    for (auto& h : b.hot) out << h.guid << ':' << h.colour << ':' << h.since << ',';
    for (auto& o : b.orders) {
        out << ';' << o.number << ',' << o.who << ',' << o.good << ',' << o.count << ',' << o.paid << ',' << o.before << ',' << o.placed << ',' << o.ready << ',' << (int)o.state << ',' << clean(o.drop) << ',';
        for (auto& p : o.rest) out << p.id << ':' << p.count << ':';
    }
    return out.str();
}

static std::vector<std::string> split(const std::string& s, char by) {
    std::vector<std::string> out;
    std::istringstream in(s);
    for (std::string part; std::getline(in, part, by);) out.push_back(part);
    return out;
}

static bool readOrder(const std::string& text, Order& o) {
    auto f = split(text, ',');
    if (f.size() < 10 || !goodOf(f[2])) return false;
    int state = std::atoi(f[8].c_str());
    if (state < 0 || state > 2) return false;
    o.number = std::atoi(f[0].c_str()), o.who = std::strtoull(f[1].c_str(), nullptr, 10), o.good = f[2];
    o.count = std::atoi(f[3].c_str()), o.paid = (float)std::atof(f[4].c_str()), o.before = (float)std::atof(f[5].c_str()), o.placed = std::atoi(f[6].c_str()), o.ready = std::atoi(f[7].c_str());
    o.state = (State)state, o.drop = f[9];
    auto rest = f.size() > 10 ? split(f[10], ':') : std::vector<std::string>{};
    for (size_t i = 0; i + 1 < rest.size(); i += 2)
        if (int n = std::atoi(rest[i + 1].c_str()); n > 0 && goodOf(rest[i])) o.rest.push_back({rest[i], n});
    return o.number > 0 && o.count > 0;
}

bool unpack(const std::string& text, Board& out) {
    auto f = split(text, ';');
    if (f.size() < 2 || f[0] != mark) return false;
    auto head = split(f[1], ',');
    if (head.size() != 3) return false;
    Board b;
    b.seed = (unsigned)std::strtoul(head[0].c_str(), nullptr, 10), b.period = std::atoi(head[1].c_str()), b.next = std::max(1, std::atoi(head[2].c_str()));
    if (f.size() > 2)
        for (auto& s : split(f[2], ','))
            if (auto at = s.find(':'); at != std::string::npos && goodOf(s.substr(0, at))) b.sold[s.substr(0, at)] = std::max(0, std::atoi(s.c_str() + at + 1));
    if (f.size() > 3)
        for (auto& s : split(f[3], ','))
            if (auto h = split(s, ':'); h.size() == 3 && h[0].size() == 32) b.hot.push_back({h[0], std::atoi(h[1].c_str()), std::atoi(h[2].c_str())});
    for (size_t i = 4; i < f.size(); i++)
        if (Order o; readOrder(f[i], o)) b.next = std::max(b.next, o.number + 1), b.orders.push_back(o);
    out = std::move(b);
    return true;
}

Book parse(std::istream& in) {
    Book book;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto at = line.find('\t');
        if (at == std::string::npos) continue;
        std::string key = line.substr(0, at), text = line.substr(at + 1);
        auto fresh = key.rfind("#new@");
        if (fresh == std::string::npos) { book[key].kept = text; continue; }
        auto& s = book[key.substr(0, fresh)];
        s.stamp = std::strtoull(key.c_str() + fresh + 5, nullptr, 10), s.fresh = text;
    }
    return book;
}

void format(const Book& book, std::ostream& out) {
    for (auto& [key, s] : book) {
        if (!s.kept.empty()) out << key << '\t' << s.kept << '\n';
        if (s.stamp) out << key << "#new@" << s.stamp << '\t' << s.fresh << '\n';
    }
}

const std::string& current(const Saved& s, unsigned long long worldTime) { return s.stamp && worldTime >= s.stamp ? s.fresh : s.kept; }
}
