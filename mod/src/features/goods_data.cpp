#include "goods.hpp"

namespace goods {
static Coat paint(float r, float g, float b, float metal, float gloss) { return {"", r, g, b, metal, gloss}; }
static Coat art(const char* key, float r, float g, float b, float metal, float gloss) { return {std::string("trays/") + key + ".ltex", r, g, b, metal, gloss}; }

static Good tray(const char* id, const char* key, const char* name, const char* about, const char* mesh, const char* icon, float price, int shops, Coat top, Coat body) {
    return {id, key, name, about, mesh, icon, price, shops, -1, 0.62f, {-38, 20, 0}, {top, body}};
}
static Good glass(const char* id, const char* key, const char* name, const char* about, const char* mesh, const char* icon, float price, int shops, int kind, float scale) {
    return {id, key, name, about, mesh, icon, price, shops, kind, scale, {0, 27, 0}, {{"", 0.86f, 0.92f, 0.94f, 0, 0.95f, true}}};
}

static Good gear(const char* id, const char* name, const char* about, const char* mesh, const char* icon, float price, std::vector<Coat> coats) {
    return {id, "", name, about, mesh, icon, price, Hardware, gearKind, 0.8f, {-20, 25, 0}, std::move(coats)};
}
static const Coat dark = paint(0.07f, 0.08f, 0.1f, 0.2f, 0.4f), darker = paint(0.1f, 0.11f, 0.13f, 0.2f, 0.4f), red = paint(0.55f, 0.07f, 0.06f, 0, 0.5f), steel = paint(0.62f, 0.64f, 0.67f, 0.9f, 0.65f), iron = paint(0.2f, 0.22f, 0.24f, 0.4f, 0.45f), brass = paint(0.72f, 0.56f, 0.2f, 0.3f, 0.5f);

const std::vector<Good>& all() {
    static const std::vector<Good> list = {
        tray("leet_tray_wood", "wood", "Wooden Board", "A plain board with plenty of knife marks. Prepare lines on it.", "trays/wood.mesh", "trays/icon_wood.ltex", 15, GasMarts, art("wood", 1, 1, 1, 0, 0.28f), paint(0.40f, 0.24f, 0.12f, 0, 0.28f)),
        tray("leet_tray_mirror", "mirror", "Mirror Tray", "You can watch yourself make bad decisions.", "trays/mirror.mesh", "trays/icon_mirror.ltex", 40, GasMarts | Boutique, paint(0.72f, 0.78f, 0.82f, 1, 0.94f), paint(0.05f, 0.05f, 0.055f, 0.2f, 0.5f)),
        tray("leet_tray_marble", "marble", "Marble Slab", "Cold, heavy and far too nice for this.", "trays/marble.mesh", "trays/icon_marble.ltex", 90, Boutique, art("marble", 1, 1, 1, 0, 0.88f), paint(0.80f, 0.80f, 0.79f, 0, 0.85f)),
        tray("leet_tray_waves", "waves", "Wave Dish", "Dark blue glaze with painted waves.", "trays/waves.mesh", "trays/icon_waves.ltex", 120, Boutique, art("waves", 1, 1, 1, 0, 0.9f), paint(0.05f, 0.12f, 0.25f, 0, 0.9f)),
        tray("leet_tray_petals", "petals", "Rose Tray", "Painted roses with a brass rim.", "trays/petals.mesh", "trays/icon_petals.ltex", 140, Boutique, art("petals", 1, 1, 1, 0, 0.62f), paint(0.70f, 0.52f, 0.22f, 1, 0.7f)),
        tray("leet_tray_carbon", "carbon", "Carbon Tray", "Woven, black and very light.", "trays/carbon.mesh", "trays/icon_carbon.ltex", 160, Boutique, art("carbon", 1, 1, 1, 0.35f, 0.82f), paint(0.03f, 0.03f, 0.034f, 0.3f, 0.7f)),
        tray("leet_tray_tiger", "tiger", "Tiger Tray", "Lacquered stripes. Nobody asks where you got it.", "trays/tiger.mesh", "trays/icon_tiger.ltex", 190, Boutique, art("tiger", 1, 1, 1, 0.1f, 0.78f), paint(0.04f, 0.035f, 0.03f, 0.2f, 0.7f)),
        tray("leet_tray_night", "night", "Night Sky Slab", "Polished stone with a whole sky in it.", "trays/night.mesh", "trays/icon_night.ltex", 240, Boutique, art("night", 1, 1, 1, 0.1f, 0.93f), paint(0.72f, 0.55f, 0.26f, 1, 0.75f)),
        tray("leet_tray_silver", "silver", "Silver Tray", "Engraved silver. Polishes up nicely.", "trays/silver.mesh", "trays/icon_silver.ltex", 350, Boutique, art("silver", 0.93f, 0.94f, 0.96f, 1, 0.8f), paint(0.78f, 0.79f, 0.81f, 1, 0.72f)),
        tray("leet_tray_gold", "gold", "Gold Tray", "Solid enough to make a point.", "trays/gold.mesh", "trays/icon_gold.ltex", 1200, Boutique, art("gold", 1, 0.93f, 0.8f, 1, 0.82f), paint(1, 0.74f, 0.3f, 1, 0.8f)),
        glass("leet_glass_shot", "shot", "Shot Glass", "Thick bottom, one swallow. Needed to pour shots.", "drinks/glass_shot.mesh", "drinks/icon_glass_shot.ltex", 4, GasMarts | Boutique, 0, 0.8f),
        glass("leet_glass_rocks", "rocks", "Tumbler", "Short and heavy. For drinks over ice.", "drinks/glass_rocks.mesh", "drinks/icon_glass_rocks.ltex", 7, GasMarts | Boutique, 1, 0.65f),
        glass("leet_glass_highball", "highball", "Tall Glass", "For long drinks with plenty of ice.", "drinks/glass_highball.mesh", "drinks/icon_glass_highball.ltex", 8, GasMarts | Boutique, 2, 0.58f),
        glass("leet_glass_coupe", "coupe", "Coupe", "Wide, thin and easy to spill from.", "drinks/glass_coupe.mesh", "drinks/icon_glass_coupe.ltex", 14, Boutique, 3, 0.58f),
        glass("leet_glass_pint", "pint", "Pint Glass", "Holds a whole beer and then some.", "drinks/glass_pint.mesh", "drinks/icon_glass_pint.ltex", 7, GasMarts | Boutique, 4, 0.55f),
        glass("leet_glass_wine", "wine", "Wine Glass", "Makes any wine taste two dollars better.", "drinks/glass_wine.mesh", "drinks/icon_glass_wine.ltex", 12, Boutique, 5, 0.5f),
        gear("leet_picks", "Lock Pick Set", "Thin picks in a pouch. Opens the plain locks of houses and small shops without a sound.", "locks/pouch.mesh", "locks/pouch.png", 180, {dark, darker, red, steel}),
        gear("leet_picks_pro", "Locksmith Set", "Everything a locksmith carries. Opens strong locks and safes, and every plain lock too.", "locks/case.mesh", "locks/case.png", 2400, {dark, darker, red, steel}),
        gear("leet_pliers", "Cutting Pliers", "Long handles and hard jaws. Cuts the padlock of a shop shutter. Slow, but quiet.", "locks/pliers.mesh", "locks/pliers.png", 140, {dark, red, steel}),
        gear("leet_grinder", "Angle Grinder", "Goes through shutters and safes in no time. The whole street hears it.", "locks/grinder.mesh", "locks/grinder.png", 950, {dark, red, steel, iron, brass}),
    };
    return list;
}

const Good* goodOf(const std::string& id) {
    for (auto& g : all())
        if (id == g.id) return &g;
    return nullptr;
}

const Good& trayNamed(const std::string& key) {
    static const Good scrap = tray("", "scrap", "", "", "trays/scrap.mesh", "", 0, 0, art("scrap", 1, 1, 1, 0, 0.05f), paint(0.44f, 0.32f, 0.2f, 0, 0.05f));
    for (auto& g : all())
        if (g.tray() && key == g.key) return g;
    return scrap;
}

std::string pickTray(const std::vector<std::string>& carried, const std::string& chosen) {
    const Good* best = nullptr;
    for (auto& id : carried) {
        const Good* g = goodOf(id);
        if (!g || !g->tray()) continue;
        if (id == chosen) return g->key;
        if (!best || g->price > best->price) best = g;
    }
    return best ? best->key : "scrap";
}

const char* glassId(int kind) {
    for (auto& g : all())
        if (g.glass == kind) return g.id;
    return "";
}
}
