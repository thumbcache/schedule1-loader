#include "module.hpp"

extern const Module menusModule;
extern const Module gunplayModule;
extern const Module inventoryModule;
extern const Module weaponsModule;
extern const Module carsModule;
extern const Module characterModule;
extern const Module drugsModule;
extern const Module useModule;
extern const Module drinksModule;
extern const Module tripsModule;
extern const Module glassModule;

namespace modules {
const std::vector<const Module*>& all() {
    static const std::vector<const Module*> list = {&menusModule, &gunplayModule, &inventoryModule, &weaponsModule, &carsModule, &characterModule, &drugsModule, &useModule, &drinksModule, &tripsModule, &glassModule};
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
