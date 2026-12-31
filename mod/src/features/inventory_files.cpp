#include "inventory_slot.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace inv {
namespace fs = std::filesystem;
static constexpr int kept = 12;

std::wstring wide(const std::string& text) {
    int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), n);
    return out;
}

std::string readText(const std::wstring& path) {
    std::ifstream f(fs::path(path), std::ios::binary);
    std::ostringstream out;
    out << f.rdbuf();
    return out.str();
}

static bool replace(const fs::path& path, const std::string& text) {
    fs::path part = path;
    part += L".tmp";
    HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD done = 0;
    bool ok = WriteFile(f, text.data(), (DWORD)text.size(), &done, nullptr) && done == text.size() && FlushFileBuffers(f);
    CloseHandle(f);
    return ok && MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

static fs::path folder(const Files& f) { return fs::path(gameDir()) / L"leet-inventory" / wide(f.world) / wide(f.player); }

static fs::path fileOf(const Files& f, int number) {
    wchar_t name[32];
    swprintf(name, 32, L"%06d.txt", number);
    return folder(f) / name;
}

int Files::newest() const {
    int n = 0;
    for (auto& s : all) n = std::max(n, s.number);
    return n;
}

void Files::open(const std::string& worldName, const std::string& playerName) {
    world = safeName(worldName);
    player = safeName(playerName);
    all.clear();
    std::error_code e;
    fs::create_directories(folder(*this), e);
    for (auto& entry : fs::directory_iterator(folder(*this), e)) {
        if (entry.path().extension() != L".txt") continue;
        if (auto s = decode(readText(entry.path().wstring()))) {
            all.push_back(*s);
            continue;
        }
        logf("inventory file %s is damaged, kept as .damaged", entry.path().filename().string().c_str());
        fs::path aside = entry.path();
        aside += L".damaged";
        fs::rename(entry.path(), aside, e);
    }
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.number < b.number; });
}

bool Files::write(Stored stored, bool pending) {
    if (world.empty() || player.empty()) return false;
    stored.number = newest() + 1;
    bool ok = replace(pending ? folder(*this) / L"pending.txt" : fileOf(*this, stored.number), encode(stored));
    if (!ok) logf("inventory file could not be written, error %lu", GetLastError());
    if (!ok || pending) return ok;
    all.push_back(stored);
    std::error_code e;
    for (; (int)all.size() > kept; all.erase(all.begin())) fs::remove(fileOf(*this, all.front().number), e);
    return true;
}

bool Files::hasPending() const {
    std::error_code e;
    return fs::exists(folder(*this) / L"pending.txt", e);
}

void Files::dropPending() {
    std::error_code e;
    fs::remove(folder(*this) / L"pending.txt", e);
}
}
