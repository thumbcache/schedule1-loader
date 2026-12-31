#pragma once
#include <string>
#include <vector>

namespace trips {
using Key = const void*;
enum Touch : unsigned { Lids = 1, Eyes = 2, Pupils = 4, Sound = 8, Droop = 16 };
constexpr int mostLengths = 3;

unsigned touchedBy(const std::string& name);

struct Part {
    Key key = nullptr;
    unsigned touches = 0;
};
struct Active {
    Key product = nullptr;
    Part type;
    std::vector<Part> effects;
    int length = 0, left = 0, serial = 0;
    bool has(Key effect) const;
};
struct Taken {
    int serial = 0;
    Key oldType = nullptr;
    std::vector<Key> held;
};
struct Return {
    Key product = nullptr, effect = nullptr;
    bool whole = false;
    bool operator==(const Return&) const = default;
};
struct Ended {
    Key product = nullptr;
    bool type = false;
    std::vector<Key> effects;
    std::vector<Return> back;
};

class Stack {
public:
    Taken take(Active dose);
    std::vector<Ended> step(int minutes = 1);
    std::vector<Ended> keepNewest();
    std::vector<Ended> endAll();
    bool empty() const { return doses.empty(); }
    const Active* newest() const { return doses.empty() ? nullptr : &doses.back(); }
    const std::vector<Active>& all() const { return doses; }
    bool touches(Touch what) const;

private:
    const Active* lastOf(Key type) const;
    Ended end(size_t at, bool restore);
    std::vector<Return> returning(unsigned lost, std::vector<Return> first) const;
    std::vector<Active> doses;
    int serials = 0;
};
}
