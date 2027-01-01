#pragma once
#include "toll_core.hpp"
#include <cstdint>
#include <map>

namespace toll {
struct Ask { uint64_t to = 0; long long crisis = 0, number = 0; };
struct Reply { uint64_t to = 0; long long number = 0; Answer answer = Answer::None; };
struct Report {
    Phase phase = Phase::Calm;
    long long crisis = 0;
    int left = 0;
    std::vector<Ask> asks;
    std::vector<Reply> replies;
    bool danger() const { return phase == Phase::Signs || phase == Phase::Last || phase == Phase::Down; }
};
std::string write(const Report& report);
bool read(const std::string& text, Report& report);

class Taker {
public:
    Answer hear(uint64_t from, const Ask& ask, long long crisis, bool beside, const std::function<Answer()>& inject);
    std::vector<Reply> replies() const;
    void clear() { given.clear(); }

private:
    std::map<uint64_t, std::vector<Reply>> given;
};

class Giver {
public:
    static constexpr float patience = 8;
    struct News { bool useUp = false, silent = false; Answer answer = Answer::None; uint64_t from = 0; };
    bool start(uint64_t to, long long crisis, long long number, int carried);
    std::vector<News> hear(uint64_t self, uint64_t from, const Report& report);
    std::vector<News> step(float dt);
    void present(const std::vector<uint64_t>& here);
    std::vector<Ask> asks() const;
    bool waitingFor(uint64_t to) const;
    int open() const { return (int)list.size(); }
    void clear() { list.clear(); }

private:
    struct Open { Ask ask; float age = 0; bool shown = true; };
    std::vector<Open> list;
};
}
