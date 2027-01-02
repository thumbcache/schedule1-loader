#pragma once
#include <functional>
#include <string>

namespace substances {
enum class Kind { Weed, Meth, Cocaine, Mushroom, Lsd, Mdma, Ketamine, Dmt, Hash, Edible, Vape, Beer, Wine, Spirit, Cocktail, Heroin, Count };
enum class Way { Joint, Pipe, Bong, Snort, Blotter, Swallow, Eat, Vape, Drink, Shot, Count };

struct Dose {
    Kind kind = Kind::Weed;
    Way way = Way::Joint;
    float strength = 0.5f, amount = 1;
    std::string item;
};

void describe(const std::string& itemId, const Dose& dose);
const Dose* doseOf(const std::string& itemId);

bool consume(const Dose& dose, std::function<void()> taken = {});
bool consuming();

void hit(const Dose& dose);
float level(Kind kind);
float drunk();
}
