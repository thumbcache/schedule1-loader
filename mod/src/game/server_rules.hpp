#pragma once

namespace servers {
struct Rules {
    int police = 1;
    bool hurt = true;
    float time = 1;
    bool operator==(const Rules&) const = default;
};
}
