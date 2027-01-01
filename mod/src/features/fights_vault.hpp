#pragma once
#include "common.hpp"
#include <functional>

namespace nights {
struct Vault {
    const wchar_t* file;
    const char* name;
    bool loaded = false, storable = false;
    void open(const std::string& key, unsigned long long worldTime, const std::function<bool(const std::string&)>& read);
    void before(const std::string& key, unsigned long long stamp, unsigned long long worldTime, const std::string& text);
    void after(const std::string& key, unsigned long long worldTime);
    void close() { loaded = storable = false; }
    bool ready() const { return loaded && storable; }
};
bool saving();
}
