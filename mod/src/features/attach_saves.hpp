#pragma once
#include <functional>
#include <istream>
#include <map>
#include <ostream>
#include <string>
#include <vector>

namespace weapons {
struct Entry {
    std::string place, id;
    int slot = 0, quantity = 1, value = 0;
    bool swapped = false;
};
struct Record {
    std::vector<Entry> kept, fresh;
    unsigned long long stamp = 0;
};
using Records = std::map<std::string, Record>;
struct Here { std::string place, id; int slot = 0; };
struct Stock { std::vector<Entry> swapped, missing; };

Records parse(std::istream& in, const std::function<bool(const std::string&)>& known);
void format(const Records& all, std::ostream& out);
const std::vector<Entry>& current(const Record& record, unsigned long long worldTime);
Stock compare(const std::vector<Entry>& list, const std::vector<Here>& here);
}
