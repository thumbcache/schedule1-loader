#include "fights_vault.hpp"
#include "gangs.hpp"
#include "market_core.hpp"
#include <filesystem>
#include <fstream>
#include <optional>
#include <utility>

namespace nights {
namespace fs = std::filesystem;
static fs::path pathOf(const Vault& v) { return fs::path(gameDir()) / v.file; }

static std::optional<market::Book> read(const Vault& v) {
    std::error_code e;
    if (!fs::exists(pathOf(v), e)) return e ? std::nullopt : std::optional<market::Book>(market::Book{});
    std::ifstream f(pathOf(v));
    if (!f) return std::nullopt;
    market::Book book = market::parse(f);
    return f.bad() ? std::nullopt : std::optional<market::Book>(std::move(book));
}

static bool write(const Vault& v, const market::Book& book) {
    auto fresh = pathOf(v);
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::trunc);
        market::format(book, f);
        f.flush();
        if (!f) return false;
    }
    std::error_code e;
    fs::rename(fresh, pathOf(v), e);
    return !e;
}

void Vault::open(const std::string& key, unsigned long long worldTime, const std::function<bool(const std::string&)>& take) {
    close();
    auto book = read(*this);
    if (!book) return logf("%s: closed, the state file cannot be read", name);
    auto it = book->find(key);
    std::string text = it == book->end() ? "" : market::current(it->second, worldTime);
    bool known = !text.empty() && take(text);
    loaded = storable = write(*this, *book);
    logf("%s: %s%s", name, known ? "state read" : "new world", loaded ? "" : ", closed because the state file cannot be written");
}

void Vault::before(const std::string& key, unsigned long long stamp, unsigned long long worldTime, const std::string& text) {
    if (!loaded) return;
    storable = false;
    auto book = read(*this);
    if (!book) return logf("%s: state could not be read before the save", name);
    market::Saved& mine = (*book)[key];
    if (mine.stamp) mine.kept = std::string(market::current(mine, worldTime));
    mine.fresh = text, mine.stamp = stamp;
    storable = write(*this, *book);
    if (!storable) logf("%s: state could not be written", name);
}

void Vault::after(const std::string& key, unsigned long long worldTime) {
    auto book = loaded ? read(*this) : std::nullopt;
    if (!book) return;
    auto it = book->find(key);
    if (it == book->end() || !it->second.stamp || worldTime < it->second.stamp) return;
    it->second = {it->second.fresh, "", 0};
    write(*this, *book);
}

bool saving() { return gangs::saving(); }
}
