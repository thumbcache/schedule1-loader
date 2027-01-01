#pragma once
#include <functional>
#include <string>
#include <vector>

namespace cleanup {
struct Options { int dropMinutes = 30, litterMinutes = 15, dropMost = 48, litterMost = 1000, rate = 100; };
inline const std::vector<int> times{0, 5, 10, 15, 30, 60};
inline const std::vector<int> dropCounts{16, 32, 48, 64};
inline const std::vector<int> litterCounts{200, 500, 1000, 1500, 2000};
inline const std::vector<int> rates{0, 25, 50, 100, 200};
int indexOf(const std::vector<int>& choices, int value, int fallback);
std::string encode(const Options& options);
Options decode(const std::string& text);

bool expired(float age, int minutes);
bool warns(float age, int minutes);
bool guarded(float age, bool kept, int minutes);
float noticed(float notice, bool due, float dt);
bool ripe(float notice);

struct Facts { bool bag = false, carried = false, special = false, owned = false, watched = false; };
bool sheltered(const Facts& facts);
struct Eye { float at[3] = {}, look[3] = {}; };
bool watched(const float at[3], const std::vector<Eye>& eyes);

int scaled(int count, int rate, float roll, int room);

struct Cursor { int age = 0, trim = 0; };
using Visit = std::function<bool(int)>;
bool sweep(Cursor& cursor, int most, int budget, const std::function<int()>& count, const Visit& expire, const Visit& trim);
}
