#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace party {
inline constexpr int modVersion = 210;
inline constexpr int olderMod = 1;

enum class Stage { Idle, Connecting, Waiting, Prologue, HostLoading, SigningIn, Loading, Joined, Failed };
enum class Why { None, Full, NotFriend, Banned, Kicked, Whitelist, GameVersion, HostLeft, Closed, NotAllowed, TimedOut, Connection, Limited, TooFast, Steam };
enum class Act { None, Leave, Abort };
enum HostState { InMenu, InPrologue, IsLoading, InGame };

struct Card {
    int version = 0;
    bool full = false;
    Stage stage = Stage::Idle;
    int turn = 0;
};
std::string pack(const Card& card);
bool unpack(const std::string& text, Card& out);
bool fresher(const Card& known, const Card& next);

struct Notice { Why why = Why::None; int turn = 0; };
std::string pack(const Notice& notice);
Notice noticeIn(const std::string& text);

struct Seen {
    uint64_t lobby = 0;
    bool hostHere = true, stranger = false, loading = false, loaded = false, lost = false;
    int hostState = InMenu, status = 0;
    Notice told;
};

struct Joiner {
    Stage stage = Stage::Idle;
    Why why = Why::None;
    uint64_t lobby = 0;
    double since = 0;
    bool ask(uint64_t wanted, double now);
    bool entered(uint64_t which, int answer, double now);
    void fail(Why reason, double now);
    Act see(const Seen& s, double now);
    Act cancel(double now);
    void dismiss();
    bool busy() const { return stage != Stage::Idle && stage != Stage::Joined && stage != Stage::Failed; }
    bool canRetry() const;

private:
    int status = -1, heard = 0;
    double moved = 0, gone = -1, idle = -1;
    bool listening = false, playing = false;
    void go(Stage next, double now);
    Act drop(Why reason, bool loading, double now);
    Act inLobby(const Seen& s, double now);
    Act inLoad(const Seen& s, double now);
    Act inWorld(const Seen& s, double now);
};

struct Member {
    uint64_t id = 0;
    std::string name;
    Card card;
    bool known = false, host = false, me = false, here = false;
};

int hostStateOf(const std::string& text);
struct Room { std::string text; bool full = false; };
Room roomOf(const std::string& state, int players, int limit);
Why refusal(int answer);
std::string stageText(const Joiner& j, const std::string& host, double now);
std::string whyText(Why why, const std::string& host);
std::string versionText(int version);
std::string shortVersion(const Member& m);
std::string rowText(const Member& m, bool hostInWorld);
std::string compare(const Card& mine, bool known, const Card& theirs, const std::string& name);
std::vector<std::string> differences(const Card& mine, const std::vector<Member>& all);
int openLimit(int wanted, int members, bool everyoneHasMod);
const char* logName(Stage stage);
const char* logName(Why why);
std::string withoutIds(const std::string& text);
std::string plainStep(const std::string& text);
std::string stepOf(const std::string& line);
}
