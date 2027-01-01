#pragma once
#include "party_core.hpp"

namespace party {
struct Row { uint64_t id = 0; std::string name, state; bool kick = false, differs = false; };
struct View {
    bool shown = false, inLobby = false, host = false, world = false, busy = false, failed = false, retry = false;
    std::string line;
    std::vector<std::string> notes;
    std::vector<Row> rows;
    int limit = 0;
};

void load();
void tick(bool world, bool hosting);
bool join(uint64_t lobby);
void cancel();
void retry();
void dismiss();
void tell(uint64_t id, Why why);
bool everyoneHasMod();
void prepareHost();
bool strangersLobby();
Card cardOf(uint64_t lobby);
std::string cardNote(uint64_t lobby, const std::string& host);
std::string status();
View view();
void log(const std::string& line);
void openLog();
void settings();
void demo(const View& sample);
}
