#pragma once
#include <map>

namespace il {
class HookChain {
    std::map<void*, void**> last;

public:
    void first(void* target, void** original) { last[target] = original; }
    bool join(void* target, void* replacement, void** original) {
        auto it = last.find(target);
        if (it == last.end() || !original || !it->second || !*it->second || it->second == original) return false;
        *original = *it->second;
        *it->second = replacement;
        it->second = original;
        return true;
    }
};
}
