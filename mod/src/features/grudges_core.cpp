#include "grudges_core.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace grudges {
static constexpr float weight[(int)Deed::Count] = {16, 22, 30, 55, 60}, daily = 11;
static constexpr size_t mostPeople = 300;

void wrong(Book& b, const std::string& who, Deed what, int day) {
    if (who.empty() || what < Deed::Aimed || what >= Deed::Count) return;
    if (!b.people.count(who) && b.people.size() >= mostPeople)
        b.people.erase(std::min_element(b.people.begin(), b.people.end(), [](auto& x, auto& y) { return x.second.anger < y.second.anger; }));
    Memory& m = b.people[who];
    m.anger = std::min(most, m.anger + weight[(int)what]);
    m.worst = std::max(m.worst, what), m.day = day;
}

void pass(Book& b, int day) {
    if (b.day < 0 || day < b.day) b.day = day;
    float off = daily * std::min(day - b.day, 60);
    b.day = day;
    if (off <= 0) return;
    std::erase_if(b.people, [&](auto& one) { return (one.second.anger -= off) <= 0; });
}

int priceOf(const Memory& m) { return std::max(20, int(m.anger * (1 + 0.5f * m.paid) / 5) * 10); }

bool sorry(Book& b, const std::string& who) {
    auto it = b.people.find(who);
    if (it == b.people.end()) return false;
    it->second.anger = std::min(it->second.anger, noticeable - 1), it->second.paid = std::min(it->second.paid + 1, 20);
    return true;
}

Mood moodOf(const Memory& m, const Person& p, bool wanted, float dice) {
    if (m.anger < noticeable) return Mood::None;
    if (m.anger < angry) return Mood::Wary;
    if (p.brave >= 0.6f && m.worst >= Deed::Hurt && dice < 0.7f) return Mood::Fight;
    if (p.caller && !wanted && dice < 0.45f) return Mood::Police;
    return Mood::Scared;
}

const char* lineFor(Mood mood, Deed worst, int pick) {
    static const char* const wary[][3] = {
        {"You pointed a gun at me. I have not forgotten.", "Keep that thing away from me.", "You again. No trouble, please."},
        {"I saw what you did.", "I know what you are.", "I am keeping my distance from you."},
        {"You hit me. Stay back.", "My jaw still hurts, thanks to you.", "Do not come closer."},
        {"You robbed me. I know that face.", "My money is gone because of you.", "I told everyone about you."},
        {"You left me lying in the street.", "I woke up in a hospital bed because of you.", "I thought I was going to die."},
    };
    static const char* const scared[] = {"Oh no. Not you!", "Help! It is the same one!", "Leave me alone!"};
    static const char* const police[] = {"I am calling the police on you.", "Yes, police? The one from the other day is here.", "You are not getting away with it."};
    static const char* const fight[] = {"Remember me? I remember you.", "This is for last time.", "You picked the wrong one."};
    int i = std::abs(pick % 3);
    switch (mood) {
        case Mood::Wary: return wary[std::clamp((int)worst, 0, (int)Deed::Count - 1)][i];
        case Mood::Scared: return scared[i];
        case Mood::Police: return police[i];
        case Mood::Fight: return fight[i];
        default: return "";
    }
}

static bool plain(const std::string& s) {
    return !s.empty() && s.size() < 80 && std::none_of(s.begin(), s.end(), [](char c) { return c == ',' || c == '|' || c == ';' || (unsigned char)c < 32; });
}

std::string pack(const Book& b) {
    std::ostringstream o;
    o << "grudges1;" << b.day << ';';
    for (auto& [who, m] : b.people)
        if (plain(who)) o << who << ',' << std::lround(m.anger * 10) << ',' << (int)m.worst << ',' << m.day << ',' << m.paid << '|';
    return o.str();
}

bool unpack(const std::string& text, Book& out) {
    std::istringstream in(text);
    std::string mark, day, row;
    if (!std::getline(in, mark, ';') || mark != "grudges1" || !std::getline(in, day, ';')) return false;
    Book b;
    b.day = std::clamp(std::atoi(day.c_str()), -1, 1 << 30);
    while (std::getline(in, row, '|') && b.people.size() < mostPeople) {
        std::istringstream one(row);
        std::string who, field;
        int n[4] = {}, k = 0;
        std::getline(one, who, ',');
        while (k < 4 && std::getline(one, field, ',')) n[k++] = std::atoi(field.c_str());
        if (k < 4 || !plain(who) || n[0] <= 0) continue;
        b.people[who] = {std::min(n[0], 1000) / 10.f, Deed(std::clamp(n[1], 0, (int)Deed::Count - 1)), n[2], std::clamp(n[3], 0, 20)};
    }
    out = std::move(b);
    return true;
}
}
