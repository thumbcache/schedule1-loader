#pragma once
#include "common.hpp"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace servers {
struct Server {
    std::string name = "My server";
    int slot = 0, access = 0, police = 1, bonus = 0, limit = 8;
    bool hurt = true, whitelist = false, paid = false;
    float time = 1;
    std::map<uint64_t, std::string> allowed, banned;
};
struct Slot { bool used = false; std::string name; float worth = 0; };
struct Found { uint64_t lobby = 0; std::string host, name, rules; int players = 0, limit = 4; };
struct Contact { uint64_t id = 0; std::string name; };

void load();
std::vector<Server> list();
void update(int index, const Server& server);
int add();
void remove(int index);
void host(int index);
void join(uint64_t lobby);
int active();
bool busy();
std::string note();
std::vector<Slot> slots();
std::vector<Found> found();
std::vector<Contact> contacts();
void invite();
void kick(uint64_t id);
void ban(uint64_t id, const std::string& name);

bool open();
void setOpen(bool value);
bool atMenu();
bool hasButton();

void menuTick();
void worldTick(void* player, bool hosting);
float timeSpeed();
float uiScale(float height);
void demo();
}
