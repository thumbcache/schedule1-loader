#include "party_core.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace party {
static constexpr double connectTime = 20, startTime = 20, signTime = 50, loadTime = 180, lostTime = 3, leaveTime = 8;

std::string pack(const Card& c) {
    char text[64];
    snprintf(text, sizeof text, "1;%d;%c;%d;%d", c.version, c.full ? 'f' : 'p', (int)c.stage, c.turn);
    return text;
}

bool unpack(const std::string& text, Card& out) {
    int form = 0, version = 0, stage = 0, turn = 0;
    char kind = 0;
    if (text.size() > 60 || sscanf(text.c_str(), "%d;%d;%c;%d;%d", &form, &version, &kind, &stage, &turn) != 5) return false;
    if (form < 1 || version < 1 || version > 100000 || turn < 0 || (kind != 'f' && kind != 'p')) return false;
    if (stage < 0 || stage > (int)Stage::Failed) stage = 0;
    out = {version, kind == 'f', (Stage)stage, turn};
    return true;
}

bool fresher(const Card& known, const Card& next) {
    return next.version != known.version || next.turn >= known.turn || known.turn - next.turn > 1000;
}

static constexpr char noticeLetters[] = "?ukbw";
static constexpr Why noticeReasons[] = {Why::None, Why::NotFriend, Why::Kicked, Why::Banned, Why::Whitelist};

std::string pack(const Notice& n) {
    for (int i = 1; i < 5; i++)
        if (noticeReasons[i] == n.why) return noticeLetters[i] + std::to_string(n.turn);
    return "";
}

Notice noticeIn(const std::string& text) {
    if (text.size() < 2 || text.size() > 12) return {};
    for (int i = 1; i < 5; i++)
        if (noticeLetters[i] == text[0]) return {noticeReasons[i], std::atoi(text.c_str() + 1)};
    return {};
}

int hostStateOf(const std::string& text) {
    static const char* const names[] = {"InMenu", "PlayingPrologue", "HostLoading", "InGame"};
    for (int i = 0; i < 4; i++)
        if (text == names[i] || text == std::to_string(i)) return i;
    return InMenu;
}

Room roomOf(const std::string& state, int players, int limit) {
    static const char* const names[] = {"In the menu", "In the prologue", "Loading", "Playing"};
    Room r;
    r.full = limit > 0 && players >= limit;
    r.text = state.empty() ? "" : names[hostStateOf(state)];
    if (r.full) r.text = "Full";
    if (players > 0 && limit > 0) r.text = std::to_string(players) + "/" + std::to_string(limit) + (r.text.empty() ? "" : "   " + r.text);
    return r;
}

Why refusal(int answer) {
    switch (answer) {
        case 1: return Why::None;
        case 2: return Why::Closed;
        case 3: return Why::NotAllowed;
        case 4: return Why::Full;
        case 6: return Why::Banned;
        case 7: case 9: return Why::Limited;
        case 10: case 11: return Why::NotAllowed;
        case 15: return Why::TooFast;
        default: return Why::Steam;
    }
}

void Joiner::go(Stage next, double now) {
    if (next == stage) return;
    stage = next, since = moved = now, status = -1, gone = idle = -1;
}

void Joiner::fail(Why reason, double now) {
    go(Stage::Failed, now);
    why = reason;
}

bool Joiner::ask(uint64_t wanted, double now) {
    if (!wanted || (wanted == lobby && (busy() || stage == Stage::Joined))) return false;
    stage = Stage::Idle;
    go(Stage::Connecting, now);
    lobby = wanted, why = Why::None, listening = playing = false;
    return true;
}

bool Joiner::entered(uint64_t which, int answer, double now) {
    if (stage == Stage::Connecting && which != lobby) return false;
    if (stage == Stage::Idle || stage == Stage::Failed) {
        if (lobby == which) return false;
        ask(which, now);
    } else if (which != lobby) ask(which, now);
    if (Why bad = refusal(answer); bad != Why::None) return fail(bad, now), true;
    if (stage == Stage::Connecting) go(Stage::Waiting, now);
    return true;
}

Act Joiner::drop(Why reason, bool loading, double now) {
    fail(reason, now);
    return loading ? Act::Abort : Act::Leave;
}

Act Joiner::cancel(double now) {
    if (!busy() && stage != Stage::Joined) return dismiss(), Act::None;
    bool loading = stage == Stage::SigningIn || stage == Stage::Loading;
    stage = Stage::Idle, why = Why::None, since = now;
    return loading ? Act::Abort : Act::Leave;
}

void Joiner::dismiss() { stage = Stage::Idle, why = Why::None; }

bool Joiner::canRetry() const {
    static constexpr Why final[] = {Why::NotFriend, Why::Banned, Why::Kicked, Why::Whitelist, Why::GameVersion, Why::HostLeft, Why::Closed, Why::Limited};
    return stage == Stage::Failed && lobby && std::find(std::begin(final), std::end(final), why) == std::end(final);
}

Act Joiner::inLobby(const Seen& s, double now) {
    if (s.loaded) return go(Stage::Joined, now), Act::None;
    if (s.loading && s.hostState == InGame && s.status != 5) return go(s.status == 6 || !s.status ? Stage::SigningIn : Stage::Loading, now), Act::None;
    if (s.hostState == InGame) {
        if (idle < 0) idle = now;
        return now - idle > startTime ? drop(Why::TimedOut, s.loading, now) : Act::None;
    }
    idle = -1;
    go(s.hostState == InPrologue ? Stage::Prologue : s.hostState == IsLoading ? Stage::HostLoading : Stage::Waiting, now);
    return Act::None;
}

Act Joiner::inLoad(const Seen& s, double now) {
    if (s.loaded) return go(Stage::Joined, now), Act::None;
    if (!s.loading) {
        if (idle < 0) idle = now;
        return now - idle > lostTime ? drop(Why::Connection, false, now) : Act::None;
    }
    idle = -1;
    if (s.status >= 1 && s.status <= 4) go(Stage::Loading, now);
    if (s.status != status) status = s.status, moved = now;
    bool late = now - moved > (stage == Stage::SigningIn ? signTime : loadTime);
    return late ? drop(Why::TimedOut, true, now) : Act::None;
}

Act Joiner::inWorld(const Seen& s, double now) {
    if (s.loaded || s.loading) return idle = -1, Act::None;
    if (s.hostState != InGame) return go(Stage::Waiting, now), Act::None;
    if (idle < 0) idle = now;
    return now - idle > lostTime ? drop(Why::Connection, false, now) : Act::None;
}

Act Joiner::see(const Seen& s, double now) {
    if (stage == Stage::Failed || (stage == Stage::Idle && !s.lobby)) return Act::None;
    if (stage == Stage::Idle) {
        if (s.lobby == lobby && now - since < leaveTime) return Act::None;
        ask(s.lobby, now), go(Stage::Waiting, now);
    }
    if (stage == Stage::Connecting && s.lobby != lobby) return now - since > connectTime ? drop(Why::TimedOut, false, now) : Act::None;
    if (stage == Stage::Connecting) go(Stage::Waiting, now);
    if (s.lobby != lobby) {
        if (s.lobby) return ask(s.lobby, now), go(Stage::Waiting, now), Act::None;
        if (s.lost) return drop(playing && gone < 0 ? Why::Connection : Why::HostLeft, false, now);
        if (s.loading && stage != Stage::Joined) return drop(Why::Connection, true, now);
        return stage = Stage::Idle, since = now, Act::None;
    }
    playing = s.hostState == InGame;
    if (!listening) listening = true, heard = s.told.turn;
    if (s.told.why != Why::None && s.told.turn != heard) return drop(s.told.why, s.loading && stage != Stage::Joined, now);
    if (s.stranger && stage != Stage::Joined) return drop(Why::NotFriend, s.loading, now);
    if (s.hostHere) gone = -1;
    else if (gone < 0) gone = now;
    if (gone >= 0 && now - gone > (stage == Stage::Joined ? leaveTime : lostTime)) return drop(Why::HostLeft, s.loading && stage != Stage::Joined, now);
    if (stage == Stage::Joined) return inWorld(s, now);
    if (stage == Stage::SigningIn || stage == Stage::Loading) return inLoad(s, now);
    return inLobby(s, now);
}

static std::string seconds(double from, double now) {
    int past = int(now - from);
    return past < 10 ? "" : ", " + std::to_string(past) + " s";
}

std::string stageText(const Joiner& j, const std::string& host, double now) {
    std::string who = host.empty() ? "the host" : host, Who = host.empty() ? "The host" : host;
    switch (j.stage) {
        case Stage::Connecting: return "Connecting" + seconds(j.since, now);
        case Stage::Waiting: return "Waiting for " + who + " to start a world";
        case Stage::Prologue: return Who + " is in the prologue. As soon as one of you finishes it, everyone goes into the town.";
        case Stage::HostLoading: return Who + " is loading the world" + seconds(j.since, now);
        case Stage::SigningIn: return "Signing in with " + who + seconds(j.since, now);
        case Stage::Loading: return "Loading the world" + seconds(j.since, now);
        case Stage::Joined: return "You are in the world of " + who;
        case Stage::Failed: return whyText(j.why, host);
        default: return "";
    }
}

std::string whyText(Why why, const std::string& host) {
    std::string who = host.empty() ? "the host" : host, Who = host.empty() ? "The host" : host;
    switch (why) {
        case Why::Full: return "This game is full.";
        case Why::NotFriend: return "You need to be Steam friends with " + who + " to join.";
        case Why::Banned: return "You are banned from this game.";
        case Why::Kicked: return "You were removed by " + who + ".";
        case Why::Whitelist: return Who + " only lets chosen players in, and you are not on the list.";
        case Why::GameVersion: return "You and " + who + " have different versions of the game. Update it in Steam on both computers.";
        case Why::HostLeft: return Who + " left the game.";
        case Why::Closed: return "This game no longer exists.";
        case Why::NotAllowed: return "Steam does not let you join this game. It may be invite only.";
        case Why::TimedOut: return "It took too long and was stopped.";
        case Why::Connection: return "The connection to " + who + " was lost.";
        case Why::Limited: return "Your Steam account can not join games right now.";
        case Why::TooFast: return "Steam asks you to wait a moment before you join again.";
        case Why::Steam: return "Steam could not open this game. Check that Steam is online.";
        default: return "";
    }
}

std::string versionText(int version) {
    if (version <= olderMod) return "an older version";
    std::string text = "version " + std::to_string(version / 10);
    if (version % 10) text += "." + std::to_string(version % 10);
    return text;
}

std::string shortVersion(const Member& m) {
    if (!m.known) return "no mod";
    if (!m.card.version) return "";
    if (m.card.version <= olderMod) return "old mod";
    return "v" + versionText(m.card.version).substr(8);
}

std::string rowText(const Member& m, bool hostInWorld) {
    if (m.host) return "Host";
    if (m.here) return m.me ? "You" : "In game";
    switch (m.card.stage) {
        case Stage::SigningIn: case Stage::Loading: return "Loading";
        case Stage::Connecting: return "Joining";
        case Stage::Joined: return hostInWorld ? "In game" : "Ready";
        case Stage::Failed: return "Not joined";
        default: return hostInWorld ? "Joining" : m.known || m.me ? "Ready" : "In lobby";
    }
}

std::string compare(const Card& mine, bool known, const Card& theirs, const std::string& name) {
    if (!known) return name + " does not have this mod. Custom items are off while you play together.";
    if (!theirs.version || theirs.version == mine.version) return "";
    if (theirs.version < mine.version) return name + " has " + versionText(theirs.version) + " of the mod and you have " + versionText(mine.version) + ". " + name + " should update.";
    return name + " has " + versionText(theirs.version) + " of the mod and you have " + versionText(mine.version) + ". You should update.";
}

std::vector<std::string> differences(const Card& mine, const std::vector<Member>& all) {
    std::vector<std::string> out;
    for (auto& m : all) {
        std::string line = m.me ? "" : compare(mine, m.known, m.card, m.name);
        if (!line.empty()) out.push_back(line);
    }
    return out;
}

int openLimit(int wanted, int members, bool everyoneHasMod) {
    return everyoneHasMod || wanted <= 4 ? wanted : std::max(4, members);
}

const char* logName(Stage stage) {
    static const char* const names[] = {"idle", "connecting", "waiting for the host", "host in the prologue", "host loading", "signing in", "loading", "in the world", "failed"};
    return names[(int)stage];
}

const char* logName(Why why) {
    static const char* const names[] = {"none", "full", "not a friend", "banned", "kicked", "not on the list", "other game version", "host left", "lobby gone", "not allowed", "timed out", "connection lost", "limited account", "too fast", "steam error"};
    return names[(int)why];
}

std::string withoutIds(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size();) {
        size_t end = i;
        while (end < text.size() && text[end] >= '0' && text[end] <= '9') end++;
        if (end - i >= 6) out += '#';
        else if (end > i) out += text.substr(i, end - i);
        else out += (unsigned char)text[end] < 32 ? ' ' : text[end], end++;
        i = end;
    }
    std::string safe;
    for (size_t i = 0; i < out.size();) {
        size_t end = std::min(out.find(' ', i), out.size() - 1) + 1;
        std::string word = out.substr(i, end - i);
        safe += word.find('\\') == std::string::npos ? word : "# ";
        i = end;
    }
    return safe.substr(0, 300);
}

std::string plainStep(const std::string& text) {
    std::string out;
    bool tag = false;
    for (char c : text) {
        if (c == '<') tag = true;
        else if (c == '>' && tag) tag = false;
        else if (!tag) out += c == '|' || (unsigned char)c < 32 ? ' ' : c;
    }
    if (out.size() > 90) {
        out.resize(90);
        while (!out.empty() && ((unsigned char)out.back() & 0xC0) == 0x80) out.pop_back();
        if (!out.empty() && (unsigned char)out.back() >= 0xC0) out.pop_back();
    }
    size_t from = out.find_first_not_of(' '), to = out.find_last_not_of(' ');
    return from == std::string::npos ? "" : out.substr(from, to - from + 1);
}
std::string stepOf(const std::string& line) { return line.rfind("at ", 0) == 0 ? plainStep(line.substr(3)) : ""; }
}
