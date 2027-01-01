#pragma once
#include "common.hpp"
#include "server_rules.hpp"
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace servers {
struct Server : Rules {
    std::string name = "My server";
    int slot = 0, access = 0, bonus = 0, limit = 8;
    bool whitelist = false, paid = false;
    std::map<uint64_t, std::string> allowed, banned;
};
struct Slot { bool used = false; std::string name; float worth = 0; std::string world; };
struct Found { uint64_t lobby = 0; std::string host, name, rules; int players = 0, limit = 4; std::string mod, room; bool full = false; };
struct Contact { uint64_t id = 0; std::string name; };

void load();
std::vector<Server> list();
void update(int index, const Server& server);
int add();
void remove(int index);
void host(int index, bool ready = false);
void join(uint64_t lobby);
int active();
bool busy();
std::string note();
std::vector<Slot> slots();
std::vector<Found> found();
std::vector<Contact> contacts();
void invite();
void kick(uint64_t id);
void start();
void cancelJoin();
void retryJoin();
void dismissJoin();
void ban(uint64_t id, const std::string& name);

bool open();
void setOpen(bool value);
bool atMenu();
bool hasButton();

void menuTick();
void worldTick(void* player, bool hosting);
float timeSpeed();
float uiScale(float height);
Rules rulesOf(const Server& server);
Rules running();
void follow(const Rules& rules);
void settled(int index, const Rules& rules);
std::filesystem::path slotFolder(int slot);
std::string shared(const char* key);
void share(const char* key, const std::string& value);
void demo();
}
