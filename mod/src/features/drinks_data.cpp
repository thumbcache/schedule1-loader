#include "drinks.hpp"

namespace drinks {
const PartInfo partInfo[PartCount] = {
    {"Vodka", 1, 0xEAF2F6, 0.05f}, {"Whisky", 1, 0xA9580F, 0.8f}, {"Rum", 1, 0x6B2C0A, 0.9f}, {"Gin", 1, 0xE4F4F8, 0.05f}, {"Tequila", 1, 0xD9A441, 0.6f},
    {"Orange liqueur", 0.8f, 0xD9801F, 0.8f}, {"Coffee liqueur", 0.6f, 0x1B0C06, 1.3f}, {"Beer", 0.12f, 0xC98316, 0.75f}, {"Red wine", 0.32f, 0x4A0818, 1.1f},
    {"Cola", 0, 0x230B05, 1.1f}, {"Tonic", 0, 0xEEF6F2, 0.05f}, {"Soda water", 0, 0xF0F7FC, 0.04f}, {"Orange juice", 0, 0xF2A016, 1.1f}, {"Cranberry juice", 0, 0xA0102A, 0.95f},
    {"Sugar syrup", 0, 0xE2C684, 0.3f}, {"Lime juice", 0, 0xCFE08A, 0.35f}, {"Ice", 0, 0xDCEBF2, 0},
};

const std::vector<Bottle>& bottles() {
    static const std::vector<Bottle> all = {
        {"leet_beer", "Rustwater Lager", "Cold bottled lager. Five good swallows.", "beer", Beer, 5, 4, 0.230f, false, 4.8f},
        {"leet_beer_can", "Fizzwick Pilsner", "A pale pilsner in a can. Cheap and quick.", "beer_can", Beer, 4, 3, 0.120f, false, 4.6f},
        {"leet_wine", "Vale Morrow Red", "Dry red wine. Eight glasses, or one long evening.", "wine", Wine, 8, 22, 0.298f, true, 12.5f},
        {"leet_vodka", "Polnik Vodka", "Clear and cold. Hides in anything.", "vodka", Vodka, 14, 35, 0.285f, false, 40.0f},
        {"leet_whisky", "Old Tallow Creek", "Straight whisky with a lot of oak.", "whisky", Whisky, 14, 45, 0.258f, true, 43.0f},
        {"leet_rum", "Salt Gullet Rum", "Dark, sweet and a little smoky.", "rum", Rum, 14, 38, 0.233f, false, 40.0f},
        {"leet_gin", "Thistlewick Gin", "Smells like a hedge, in a good way.", "gin", Gin, 14, 42, 0.218f, true, 41.0f},
        {"leet_tequila", "Dos Zapatos Tequila", "Golden and warm. Walk home carefully.", "tequila", Tequila, 14, 44, 0.216f, false, 38.0f},
        {"leet_orange_liqueur", "Arancello Rosso", "Sweet orange liqueur for mixing.", "orange_liqueur", OrangeLiqueur, 14, 30, 0.222f, true, 24.0f},
        {"leet_coffee_liqueur", "Midnight Ledger", "Dark coffee liqueur. Keeps the party awake.", "coffee_liqueur", CoffeeLiqueur, 14, 30, 0.252f, true, 20.0f},
        {"leet_vodka_black", "Polnik Black Label", "Vodka for people who find vodka polite.", "vodka_black", Vodka, 14, 58, 0.285f, true, 60.0f},
        {"leet_overproof_rum", "Keelhaul Overproof", "Navy strength and then some. Keep it away from candles.", "overproof", Rum, 14, 66, 0.233f, true, 75.0f},
        {"leet_grain_spirit", "Widow's Grain Spirit", "Almost nothing but alcohol. One swallow is plenty.", "grain", Vodka, 14, 80, 0.285f, false, 95.0f},
        {"leet_cola", "Zibb Cola", "Mixer. Six measures.", "cola", Cola, 6, 3, 0.215f, false},
        {"leet_tonic", "Quillby's Tonic", "Mixer. Bitter and very fizzy. Four measures.", "tonic", Tonic, 4, 3, 0.194f, false},
        {"leet_soda", "Quillby's Soda", "Mixer. Plain soda water. Four measures.", "soda", Soda, 4, 2, 0.194f, false},
        {"leet_orange_juice", "Grovel Orange Juice", "Mixer. Eight measures.", "orange_juice", Juice, 8, 5, 0.206f, false},
        {"leet_cranberry_juice", "Grovel Cranberry Juice", "Mixer. Sharp and red. Eight measures.", "cranberry_juice", Cranberry, 8, 5, 0.206f, false},
        {"leet_syrup", "Sweet Ruin Syrup", "Sugar syrup. Takes the edge off a sour drink.", "syrup", Syrup, 16, 8, 0.227f, false},
        {"leet_lime", "Limes", "Enough for eight squeezes.", "lime", Lime, 8, 3, 0.055f, false},
        {"leet_ice", "Bucket of Ice", "Enough for twelve drinks. It never seems to melt.", "ice", Ice, 12, 6, 0.140f, false},
    };
    return all;
}

const GlassInfo glassInfo[GlassCount] = {
    {"Shot glass", "shot", 1.2f, 1, 0.0130f, 0.0631f, 0.0570f, 0.0254f, {0, 0.0171f, 0.0192f, 0.0196f, 0.0201f, 0.0206f, 0.0210f, 0.0215f, 0.0220f, 0.0224f, 0.0229f, 0.0242f}},
    {"Tumbler", "rocks", 4, 3, 0.0140f, 0.0931f, 0.0780f, 0.0425f, {0, 0.0363f, 0.0371f, 0.0375f, 0.0378f, 0.0381f, 0.0384f, 0.0388f, 0.0391f, 0.0394f, 0.0398f, 0.0411f}},
    {"Tall glass", "highball", 5.5f, 4, 0.0120f, 0.1589f, 0.1420f, 0.0340f, {0, 0.0292f, 0.0295f, 0.0297f, 0.0300f, 0.0302f, 0.0304f, 0.0307f, 0.0309f, 0.0312f, 0.0314f, 0.0327f}},
    {"Coupe", "coupe", 4, 3, 0.0940f, 0.1507f, 0.1430f, 0.0484f, {0, 0.0158f, 0.0253f, 0.0307f, 0.0346f, 0.0378f, 0.0406f, 0.0431f, 0.0450f, 0.0461f, 0.0464f, 0.0473f}},
    {"Pint glass", "pint", 7, 5, 0.0100f, 0.1589f, 0.1480f, 0.0432f, {0, 0.0295f, 0.0304f, 0.0314f, 0.0323f, 0.0332f, 0.0345f, 0.0371f, 0.0399f, 0.0406f, 0.0403f, 0.0411f}},
    {"Wine glass", "wine", 4.5f, 3, 0.0910f, 0.1967f, 0.1500f, 0.0389f, {0, 0.0213f, 0.0295f, 0.0337f, 0.0361f, 0.0372f, 0.0372f, 0.0364f, 0.0352f, 0.0341f, 0.0329f, 0.0325f}},
};

const std::vector<Recipe>& recipes() {
    static const std::vector<Recipe> all = {
        {"leet_mix_cuba_libre", "Cuba Libre", "Rum, cola and lime. Hard to get wrong.", "cuba_libre", Highball, Stir, true, 26, {{Rum, 1}, {Cola, 2}, {Lime, 0.5f}}},
        {"leet_mix_gin_tonic", "Gin and Tonic", "Bitter, cold and over too soon.", "gin_tonic", Highball, Stir, true, 28, {{Gin, 1}, {Tonic, 2}, {Lime, 0.5f}}},
        {"leet_mix_screwdriver", "Screwdriver", "Vodka that passes for breakfast.", "screwdriver", Highball, Stir, true, 25, {{Vodka, 1}, {Juice, 2}}},
        {"leet_mix_cape_codder", "Cape Codder", "Sharp, red and refreshing.", "cape_codder", Highball, Stir, true, 27, {{Vodka, 1}, {Cranberry, 2}, {Lime, 0.5f}}},
        {"leet_mix_margarita", "Margarita", "Tequila, orange and a lot of lime.", "margarita", Coupe, Shake, false, 38, {{Tequila, 1.5f}, {OrangeLiqueur, 0.5f}, {Lime, 1}}},
        {"leet_mix_daiquiri", "Daiquiri", "Three things, shaken properly.", "daiquiri", Coupe, Shake, false, 35, {{Rum, 1.5f}, {Lime, 1}, {Syrup, 0.5f}}},
        {"leet_mix_whisky_sour", "Whisky Sour", "Sweet first, sour after, warm at the end.", "whisky_sour", Rocks, Shake, true, 37, {{Whisky, 1.5f}, {Lime, 1}, {Syrup, 0.5f}}},
        {"leet_mix_old_fashioned", "Old Fashioned", "Whisky with manners.", "old_fashioned", Rocks, Stir, true, 42, {{Whisky, 2}, {Syrup, 0.5f}}},
        {"leet_mix_cosmopolitan", "Cosmopolitan", "Pink and stronger than it looks.", "cosmopolitan", Coupe, Shake, false, 40, {{Vodka, 1}, {OrangeLiqueur, 0.5f}, {Cranberry, 1}, {Lime, 0.5f}}},
        {"leet_mix_black_russian", "Black Russian", "Coffee and vodka. Sleep is optional.", "black_russian", Rocks, Stir, true, 36, {{Vodka, 1.5f}, {CoffeeLiqueur, 1}}},
        {"leet_mix_whisky_highball", "Whisky Highball", "Long, light and full of bubbles.", "whisky_highball", Highball, Stir, true, 30, {{Whisky, 1}, {Soda, 3}}},
        {"leet_mix_tom_collins", "Tom Collins", "Gin lemonade for adults, made with lime.", "tom_collins", Highball, Stir, true, 34, {{Gin, 1}, {Lime, 1}, {Syrup, 0.5f}, {Soda, 2}}},
        {"leet_mix_gimlet", "Gimlet", "Gin and lime with nothing to hide behind.", "gimlet", Coupe, Shake, false, 36, {{Gin, 2}, {Lime, 0.5f}, {Syrup, 0.5f}}},
        {"leet_mix_tequila_sunrise", "Tequila Sunrise", "Orange with a red sky in it.", "tequila_sunrise", Highball, Stir, true, 34, {{Tequila, 1}, {Juice, 2}, {Cranberry, 0.5f}}},
        {"leet_mix_long_island", "Long Island", "Five spirits and a splash of cola. Sit down first.", "long_island", Highball, Stir, true, 60, {{Vodka, 0.5f}, {Gin, 0.5f}, {Rum, 0.5f}, {Tequila, 0.5f}, {OrangeLiqueur, 0.5f}, {Lime, 0.5f}, {Cola, 1}}},
        {"leet_mix_kalimotxo", "Kalimotxo", "Red wine and cola. It works, do not ask why.", "kalimotxo", Highball, Stir, true, 22, {{Wine, 2}, {Cola, 2}}},
        {"leet_mix_madras", "Madras", "Vodka between two juices.", "madras", Highball, Stir, true, 29, {{Vodka, 1}, {Cranberry, 1.5f}, {Juice, 1}}},
        {"leet_mix_boilermaker", "Boilermaker", "A whisky dropped into a beer.", "boilermaker", Pint, None, false, 24, {{Beer, 4}, {Whisky, 1}}},
        {"leet_mix_spritz", "Rosso Spritz", "Wine, bubbles and orange for a slow evening.", "spritz", Goblet, Stir, true, 32, {{Wine, 2}, {OrangeLiqueur, 0.5f}, {Soda, 1}}},
    };
    return all;
}

const std::vector<Recipe>& houseMixes() {
    static const std::vector<Recipe> all = {
        {"leet_mix_shot", "House Shot", "One swallow. Do not sip it.", "mix_shot", Shot, None, false, 9, {}},
        {"leet_mix_sour", "House Sour", "Sour enough to wake you up.", "mix_sour", Coupe, Shake, false, 22, {}},
        {"leet_mix_fizz", "House Fizz", "Tall, cold and bubbly.", "mix_fizz", Highball, Stir, true, 18, {}},
        {"leet_mix_fruit", "House Punch", "Fruit on top, trouble underneath.", "mix_fruit", Highball, Stir, true, 20, {}},
        {"leet_mix_strong", "Stiff One", "Mostly spirit. There may be ice.", "mix_strong", Rocks, Stir, true, 24, {}},
        {"leet_mix_coffee", "Late Shift", "Dark, sweet and wide awake.", "mix_coffee", Rocks, Stir, true, 22, {}},
        {"leet_mix_beer", "House Pint", "Beer, more or less.", "mix_beer", Pint, None, false, 10, {}},
        {"leet_mix_wine", "House Wine", "Red wine, possibly improved.", "mix_wine", Goblet, None, false, 14, {}},
        {"leet_mix_soft", "Soft Drink", "No alcohol. Somebody has to drive.", "mix_soft", Highball, Stir, true, 8, {}},
        {"leet_mix_bad", "Bar Mat", "What drips off the counter, in a glass.", "mix_bad", Rocks, None, false, 3, {}},
    };
    return all;
}
}
