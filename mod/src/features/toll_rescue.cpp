#include "toll_rescue.hpp"
#include <sstream>

namespace toll {
std::string write(const Report& r) {
    std::ostringstream out;
    out << "1 " << (int)r.phase << ' ' << r.crisis << ' ' << r.left;
    for (auto& a : r.asks) out << " a " << a.to << ' ' << a.crisis << ' ' << a.number;
    for (auto& a : r.replies) out << " r " << a.to << ' ' << a.number << ' ' << (int)a.answer;
    return out.str();
}

bool read(const std::string& text, Report& report) {
    std::istringstream in(text.substr(0, 2000));
    Report r;
    int form = 0, phase = 0;
    if (!(in >> form >> phase >> r.crisis >> r.left) || form != 1 || phase < 0 || phase > (int)Phase::Panic) return false;
    r.phase = (Phase)phase;
    for (std::string kind; in >> kind && r.asks.size() + r.replies.size() < 40;) {
        if (kind == "a") {
            Ask a;
            if (!(in >> a.to >> a.crisis >> a.number)) break;
            r.asks.push_back(a);
        } else if (kind == "r") {
            Reply a;
            int answer = 0;
            if (!(in >> a.to >> a.number >> answer) || answer <= 0 || answer > (int)Answer::Away) break;
            a.answer = (Answer)answer, r.replies.push_back(a);
        } else break;
    }
    report = std::move(r);
    return true;
}

Answer Taker::hear(uint64_t from, const Ask& ask, long long crisis, bool beside, const std::function<Answer()>& inject) {
    auto& mine = given[from];
    if (ask.number <= (mine.empty() ? 0 : mine.back().number)) return Answer::None;
    Answer answer = !crisis || ask.crisis != crisis ? Answer::TooLate : !beside ? Answer::Away : inject();
    mine.push_back({from, ask.number, answer});
    if (mine.size() > 5) mine.erase(mine.begin());
    return answer;
}

std::vector<Reply> Taker::replies() const {
    std::vector<Reply> out;
    for (auto& [from, list] : given) out.insert(out.end(), list.begin(), list.end());
    return out;
}

bool Giver::start(uint64_t to, long long crisis, long long number, int carried) {
    if (!to || !crisis || carried <= open()) return false;
    list.push_back({{to, crisis, number}});
    return true;
}

std::vector<Giver::News> Giver::hear(uint64_t self, uint64_t from, const Report& report) {
    std::vector<News> out;
    long long newest = 0;
    for (auto& reply : report.replies) {
        if (reply.to != self) continue;
        newest = std::max(newest, reply.number);
        bool worked = reply.answer == Answer::Works || reply.answer == Answer::Stretches;
        if (std::erase_if(list, [&](const Open& o) { return o.ask.to == from && o.ask.number == reply.number; })) out.push_back({worked, false, reply.answer, from});
    }
    std::erase_if(list, [&](const Open& o) { return o.ask.to == from && o.ask.number < newest; });
    return out;
}

std::vector<Giver::News> Giver::step(float dt) {
    std::vector<News> out;
    for (auto& o : list)
        if ((o.age += dt) > patience && o.shown) o.shown = false, out.push_back({false, true, Answer::None, o.ask.to});
    return out;
}

void Giver::present(const std::vector<uint64_t>& here) {
    std::erase_if(list, [&](const Open& o) { return std::find(here.begin(), here.end(), o.ask.to) == here.end(); });
}

std::vector<Ask> Giver::asks() const {
    std::vector<Ask> out;
    for (auto& o : list)
        if (o.shown) out.push_back(o.ask);
    return out;
}

bool Giver::waitingFor(uint64_t to) const {
    for (auto& o : list)
        if (o.ask.to == to && o.shown) return true;
    return false;
}
}
