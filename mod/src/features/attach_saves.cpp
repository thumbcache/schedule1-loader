#include "attach_saves.hpp"
#include <algorithm>
#include <sstream>

namespace weapons {
static const std::string freshMark = "#new", stampMark = "@stamp";

static bool stripped(std::string& key) {
    if (key.size() < freshMark.size() || key.compare(key.size() - freshMark.size(), freshMark.size(), freshMark)) return false;
    key.resize(key.size() - freshMark.size());
    return true;
}

Records parse(std::istream& in, const std::function<bool(const std::string&)>& known) {
    Records all;
    for (std::string line; std::getline(in, line);) {
        std::istringstream row(line);
        std::string key;
        Entry e;
        if (!std::getline(row, key, '\t') || !std::getline(row, e.place, '\t') || !std::getline(row, e.id, '\t')) continue;
        bool fresh = stripped(key);
        if (fresh && e.place == stampMark) {
            all[key].stamp = std::strtoull(e.id.c_str(), nullptr, 10);
            continue;
        }
        if (row >> e.slot >> e.quantity >> e.value >> e.swapped && known(e.id)) (fresh ? all[key].fresh : all[key].kept).push_back(e);
    }
    return all;
}

static void lines(std::ostream& out, const std::string& key, const std::vector<Entry>& entries) {
    for (auto& e : entries) out << key << '\t' << e.place << '\t' << e.id << '\t' << e.slot << ' ' << e.quantity << ' ' << e.value << ' ' << e.swapped << '\n';
}

void format(const Records& all, std::ostream& out) {
    for (auto& [key, r] : all) {
        lines(out, key, r.kept);
        if (!r.stamp) continue;
        out << key << freshMark << '\t' << stampMark << '\t' << r.stamp << "\t0 0 0 0\n";
        lines(out, key + freshMark, r.fresh);
    }
}

const std::vector<Entry>& current(const Record& r, unsigned long long worldTime) { return r.stamp && worldTime >= r.stamp ? r.fresh : r.kept; }

Stock compare(const std::vector<Entry>& list, const std::vector<Here>& here) {
    Stock s;
    std::map<std::string, int> found;
    for (auto& h : here) found[h.id]++;
    for (auto& e : list) {
        if (e.swapped) {
            s.swapped.push_back(e);
            continue;
        }
        bool there = std::any_of(here.begin(), here.end(), [&](const Here& h) { return h.place == e.place && h.slot == e.slot && h.id == e.id; });
        if (there) found[e.id]--;
        else s.missing.push_back(e);
    }
    std::erase_if(s.missing, [&](const Entry& e) { return found[e.id]-- > 0; });
    return s;
}
}
