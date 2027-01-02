#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

struct Wire {
    explicit Wire(const char* name);
    void publish(const std::string& text);
    bool receive(std::string& text);
    void ask(const std::string& line);
    std::vector<std::pair<uint64_t, std::string>> asked();
    void clear();

private:
    void join(uint64_t lobby);
    std::string board, mail, published = "?", received;
    std::vector<std::string> recent;
    std::map<uint64_t, long long> handled;
    uint64_t lobby = 0, announced = 0;
    long long number = 0;
};
