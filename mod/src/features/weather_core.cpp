#include "weather_core.hpp"

namespace weather {
const std::vector<Day>& days() {
    static const std::vector<Day> all = {
        {"clear", "Clear all day", 1, 0, 0, 0, 0},
        {"cleartolightrain", "Clear, light rain in the evening", 0.35f, 0.38f, 0, 0.27f, 0},
        {"foggytoclear", "Fog in the morning, then clear", 0.62f, 0, 0.38f, 0, 0},
        {"foggytoheavyrain", "Fog in the morning, then a storm", 0, 0, 0.36f, 0, 0.64f},
        {"foggytoovercast", "Fog in the morning, then clouds", 0, 0.64f, 0.36f, 0, 0},
        {"lightraintoovercast", "Showers and clouds", 0, 0.17f, 0, 0.83f, 0},
        {"lightraintoclear", "Rain in the morning, clear later", 0.49f, 0.29f, 0, 0.22f, 0},
        {"lightraintoheavyrain", "Rain that turns into a storm", 0, 0, 0, 0.55f, 0.45f},
        {"foggy", "Fog all day", 0, 0, 1, 0, 0},
        {"heavyrain", "Storm all day", 0, 0, 0, 0, 1},
        {"lightrain", "Light rain all day", 0, 0, 0, 1, 0},
        {"overcast", "Clouds all day", 0, 1, 0, 0, 0},
    };
    return all;
}

const Day* dayOf(const std::string& id) {
    for (auto& d : days())
        if (id == d.id) return &d;
    return nullptr;
}
bool daily(const std::string& id) { return dayOf(id) != nullptr; }
std::string lineOf(const std::string& id) { return daily(id) ? dayOf(id)->line : ""; }

const std::vector<std::string>& mixNames() {
    static const std::vector<std::string> names = {"The game's own", "Mostly dry", "Changing", "Foggy", "Rainy", "Stormy"};
    return names;
}

float weightOf(Mix mix, const std::string& id, float own) {
    const Day* d = dayOf(id);
    if (!d || mix == Mix::Own || mix >= Mix::Count) return own;
    static constexpr float taste[][5] = {{1, 1, 1, 1, 1}, {12, 2, 0.6f, 0.2f, 0.05f}, {1, 1, 1, 1, 1}, {0.7f, 0.8f, 9, 0.4f, 0.2f}, {0.5f, 1, 0.6f, 4, 1.2f}, {0.5f, 0.6f, 0.4f, 1.2f, 7}};
    const float* t = taste[(int)mix];
    return d->clear * t[0] + d->grey * t[1] + d->fog * t[2] + d->rain * t[3] + d->storm * t[4];
}
}
