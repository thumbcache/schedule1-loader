#include "module.hpp"

extern const Module cameraModule;
extern const Module movesModule;
extern const Module menusModule;
extern const Module partyModule;
extern const Module gunplayModule;
extern const Module tollModule;
extern const Module inventoryModule;
extern const Module weaponsModule;
extern const Module attachModule;
extern const Module marketModule;
extern const Module carsModule;
extern const Module carPeopleModule;
extern const Module characterModule;
extern const Module drugsModule;
extern const Module useModule;
extern const Module drinksModule;
extern const Module goodsModule;
extern const Module finesModule;
extern const Module tripsModule;
extern const Module glassModule;
extern const Module lampsModule;
extern const Module showroomModule;
extern const Module locksModule;
extern const Module gardenModule;
extern const Module respawnModule;
extern const Module cleanupModule;
extern const Module injuriesModule;
extern const Module worldsModule;
extern const Module jobsModule;
extern const Module gangsModule;
extern const Module outfitsModule;
extern const Module npcsModule;
extern const Module policeModule;
extern const Module placesModule;
extern const Module insidesModule;
extern const Module defenceModule;
extern const Module barModule;
extern const Module weatherModule;
extern const Module clothesModule;
extern const Module robberyModule;
extern const Module garageModule;
extern const Module carSoundModule;
extern const Module fightsModule;
extern const Module clubModule;
extern const Module backroomModule;
extern const Module rouletteModule;
extern const Module casinoLimitsModule;
extern const Module probeModule;
extern const Module guestsModule;
extern const Module rosterModule;
extern const Module updateModule;

namespace modules {
const std::vector<const Module*>& all() {
    static const std::vector<const Module*> list = {&cameraModule, &movesModule, &menusModule, &partyModule, &rosterModule, &worldsModule, &gunplayModule, &tollModule, &inventoryModule, &weaponsModule, &attachModule, &marketModule, &carsModule, &carPeopleModule, &garageModule, &carSoundModule, &showroomModule, &characterModule, &drugsModule, &useModule, &drinksModule, &goodsModule, &finesModule, &tripsModule, &glassModule, &lampsModule, &gardenModule, &respawnModule, &cleanupModule, &injuriesModule, &jobsModule, &gangsModule, &outfitsModule, &npcsModule, &policeModule, &placesModule, &insidesModule, &defenceModule, &barModule, &weatherModule, &clothesModule, &robberyModule, &locksModule, &fightsModule, &clubModule, &backroomModule, &rouletteModule, &guestsModule, &casinoLimitsModule, &probeModule, &updateModule};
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
