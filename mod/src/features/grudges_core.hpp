#pragma once
#include <map>
#include <string>

namespace grudges {
enum class Deed { Aimed, Saw, Hurt, Robbed, Downed, Count };
enum class Mood { None, Wary, Scared, Police, Fight };

struct Memory {
    float anger = 0;
    Deed worst = Deed::Aimed;
    int day = 0, paid = 0;
};
struct Book {
    std::map<std::string, Memory> people;
    int day = -1;
};
struct Person { float brave = 0; bool caller = true; };

inline constexpr float noticeable = 12, angry = 45, most = 100;

void wrong(Book& b, const std::string& who, Deed what, int day);
void pass(Book& b, int day);
bool sorry(Book& b, const std::string& who);
int priceOf(const Memory& m);
Mood moodOf(const Memory& m, const Person& p, bool wanted, float dice);
const char* lineFor(Mood mood, Deed worst, int pick);
std::string pack(const Book& b);
bool unpack(const std::string& text, Book& out);
}
