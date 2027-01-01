#pragma once
#include "club_door.hpp"
#include "module.hpp"
#include "roulette_view.hpp"
#include <memory>

namespace roulette {
struct Options { std::atomic<bool> on{true}; };
extern Options options;

struct Outcome {
    bool known = false;
    int number = 0, paid = 0, staked = 0;
    Slip bets;
};
struct View {
    int desk = 0, hover = -1;
    Table table;
    Outcome outcome;
    Moment moment;
    Eye eye;
    bool settled = false, opened = true;
    float cash = 0, told = 0, left = 0;
    std::string words;
};
struct Order {
    std::string verb;
    int amount = 0;
    float x = 0, y = 0;
};
struct Pointer {
    float x = 0, y = 0, aspect = 16 / 9.f, top = 0.03f, bottom = 0.08f;
    bool on = false;
};

void overlay(const View& v, float shown);
void act(const Order& order);
void point(const Pointer& p);
void close();

struct Showing {
    int hover = -1, number = -1;
    float marker = 0, markerHigh = 0;
};
bool deskTick(int desk, bool wanted, float rotor, P3 ball);
bool deskPlace(int desk, Vec3& at, float& yaw);
bool deskSpace(int desk, Desk3& out);
void clearDesks();
void propsTick(int desk, const std::vector<ChipPose>& chips, const Showing& s);
void clearProps(int desk);
void forgetProps();

bool croupierTick(const Frame& f, int desk, bool wanted, const Croupier& pose, P3& hand);
void clearCroupier(int desk);

bool seatTick(const Frame& f, int desk, const Eye& target, Eye& shown);
bool seatBusy();
void seatLeave();

struct GuestPlace { Vec3 at; float yaw = 0; };
enum class Phase { Open, Closed, Spinning, Settled };
struct GuestRound {
    Phase phase = Phase::Closed;
    int round = 0;
    float left = 0;
    int number = -1;
};
int guestPlaces(int desk, std::vector<GuestPlace>& out);
bool guestTakes(int spot);
bool guestBet(int desk, int guest, int spot, int amount, const Vec3* from = nullptr);
void guestAway(int desk, int guest);
GuestRound guestRound(int desk);

enum class Noise { Chip, Tick, Drop };
void sound(Noise noise, Vec3 at, float loud, float pitch);
void rolling(int desk, bool on, Vec3 at, float speed);
void silence();

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);

inline Vec3 vec(P3 p) { return {p.x, p.y, p.z}; }
inline P3 local(Vec3 v) { return {v.x, v.y, v.z}; }
}
