#include "module.hpp"

extern const Module cameraModule;
extern const Module movesModule;
extern const Module menusModule;
extern const Module gunplayModule;
extern const Module inventoryModule;
extern const Module weaponsModule;
extern const Module attachModule;
extern const Module carsModule;
extern const Module characterModule;
extern const Module drugsModule;
extern const Module useModule;
extern const Module drinksModule;
extern const Module goodsModule;
extern const Module finesModule;
extern const Module tripsModule;
extern const Module glassModule;
extern const Module respawnModule;
extern const Module injuriesModule;
extern const Module worldsModule;
extern const Module jobsModule;
extern const Module outfitsModule;
extern const Module updateModule;

namespace modules {
const std::vector<const Module*>& all() {
    static const std::vector<const Module*> list = {&cameraModule, &movesModule, &menusModule, &worldsModule, &gunplayModule, &inventoryModule, &weaponsModule, &attachModule, &carsModule, &characterModule, &drugsModule, &useModule, &drinksModule, &goodsModule, &finesModule, &tripsModule, &glassModule, &respawnModule, &injuriesModule, &jobsModule, &outfitsModule, &updateModule};
    return list;
}
bool covers() {
    for (auto* m : all())
        if (m->covers && m->covers()) return true;
    return false;
}
bool closeTop() {
    for (auto* m : all())
        if (m->covers && m->covers()) {
            if (m->close) m->close();
            return true;
        }
    return false;
}
bool key(int vk) {
    for (auto* m : all())
        if (m->key && m->key(vk)) return true;
    return false;
}
}
