#pragma once
#include <string>
#include <vector>

struct Object;

namespace goods {
enum Shops { GasMarts = 1, Boutique = 2, Hardware = 4 };
constexpr int gearKind = 100;
struct Coat { std::string image; float r, g, b, metal, gloss; bool clear = false; };
struct Good {
    const char *id, *key, *name, *about, *mesh, *icon;
    float price;
    int shops, glass;
    float scale, turn[3];
    std::vector<Coat> coats;
    bool tray() const { return glass < 0; }
};
const std::vector<Good>& all();
const Good* goodOf(const std::string& id);
const Good& trayNamed(const std::string& key);
std::string pickTray(const std::vector<std::string>& carried, const std::string& chosen);
const char* glassId(int glass);

std::string chosenTray();
}
