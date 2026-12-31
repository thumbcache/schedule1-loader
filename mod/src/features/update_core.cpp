#include "update_core.hpp"
#include <sstream>

namespace updates {
static std::string plain(std::string s, size_t most) {
    std::string out;
    for (unsigned char c : s)
        if (c >= 32 && c < 127) out += (char)c;
    if (out.size() > most) out.resize(most);
    return out;
}

Release read(const std::string& list) {
    Release r;
    std::istringstream lines(list);
    for (std::string line; std::getline(lines, line);) {
        std::istringstream row(line);
        std::string kind, rest;
        row >> kind;
        if (kind == "build") {
            if (!(row >> r.build) || r.build < 0) r.build = 0;
        } else if (kind == "name") {
            std::getline(row >> std::ws, rest);
            r.name = plain(rest, 40);
        } else if (kind == "note") {
            std::getline(row >> std::ws, rest);
            if (rest = plain(rest, 160); !rest.empty() && r.notes.size() < 8) r.notes.push_back(rest);
        }
    }
    return r;
}

bool newer(const Release& now, const Release& next) { return now.build > 0 && next.build > now.build && !next.name.empty(); }
}
