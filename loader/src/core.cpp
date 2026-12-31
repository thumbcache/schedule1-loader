#include "core.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <tlhelp32.h>
#include <winhttp.h>
#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>
#include "place.hpp"

static constexpr uint64_t maxFile = 256ull << 20, maxTotal = 4ull << 30;
static constexpr size_t maxFiles = 5000;

static std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

static fs::path under(const fs::path& game, const std::string& path) { return game / fs::path(wide(path)); }

static bool hex(const std::string& s) {
    return s.size() == 64 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return isdigit(c) || (c >= 'a' && c <= 'f'); });
}

bool safePath(const std::string& path) {
    if (path == "version.dll") return true;
    if (path.rfind("leet-assets/", 0) != 0 || path.size() > 180 || path.back() == '/') return false;
    std::istringstream pieces(path);
    for (std::string piece; std::getline(pieces, piece, '/');) {
        if (piece.empty() || piece.front() == '.' || piece.front() == ' ' || piece.back() == '.' || piece.back() == ' ') return false;
        for (unsigned char c : piece)
            if (!isalnum(c) && !strchr("._- ()+", c)) return false;
        std::string stem = piece.substr(0, piece.find('.'));
        for (auto& c : stem) c = (char)tolower(c);
        while (!stem.empty() && stem.back() == ' ') stem.pop_back();
        static const std::set<std::string> devices{"con", "prn", "aux", "nul"};
        if (devices.count(stem) || (stem.size() == 4 && (stem.rfind("com", 0) == 0 || stem.rfind("lpt", 0) == 0) && isdigit((unsigned char)stem[3]))) return false;
    }
    return true;
}

Manifest parse(const std::string& text) {
    Manifest m;
    m.text = text;
    uint64_t filled = 0;
    auto full = [&] { return m.packs.empty() || filled == m.packs.back().size; };
    std::set<std::string> seen;
    uint64_t total = 0;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        if (line.empty()) continue;
        std::istringstream row(line);
        std::string kind, path;
        row >> kind;
        if (kind == "build") row >> m.build;
        else if (kind == "name") std::getline(row >> std::ws, m.name);
        else if (kind == "note") {
            std::string note;
            std::getline(row >> std::ws, note);
            if (m.notes.size() < 8 && note.size() <= 160) m.notes.push_back(note);
        } else if (kind == "loader" || kind == "file" || kind == "pack") {
            Item item;
            row >> item.hash >> item.size;
            if (!row || !hex(item.hash) || !item.size || item.size > maxFile) throw Problem{"The update list is damaged."};
            total += item.size;
            if (kind == "loader") {
                m.loader = item;
                continue;
            }
            if (kind == "pack") {
                if (!full()) throw Problem{"The update list is damaged."};
                m.packs.push_back(item), filled = 0;
                continue;
            }
            if (m.packs.empty()) throw Problem{"The update list is damaged."};
            item.pack = m.packs.size() - 1, item.at = filled, filled += item.size;
            std::getline(row >> std::ws, path);
            std::string low = path;
            for (auto& c : low) c = (char)tolower((unsigned char)c);
            if (!safePath(path) || !seen.insert(low).second) throw Problem{"The update list has a file name that is not allowed."};
            m.files[path] = item;
        } else throw Problem{"The update list is newer than this Loader. Download the Loader again."};
    }
    if (!full() || m.build <= 0 || m.name.size() > 60 || !m.files.count("version.dll") || m.files.size() > maxFiles || total > maxTotal) throw Problem{"The update list is damaged."};
    return m;
}

struct Hasher {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    Hasher() {
        if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) || BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0)) throw Problem{"Windows could not check the files."};
    }
    ~Hasher() {
        if (hash) BCryptDestroyHash(hash);
        if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    }
    void add(const void* data, size_t n) {
        if (n && BCryptHashData(hash, (PUCHAR)data, (ULONG)n, 0)) throw Problem{"Windows could not check the files."};
    }
    Bytes raw() {
        Bytes out(32);
        if (BCryptFinishHash(hash, out.data(), 32, 0)) throw Problem{"Windows could not check the files."};
        return out;
    }
    std::string text() {
        std::string out;
        for (uint8_t b : raw()) out += "0123456789abcdef"[b >> 4], out += "0123456789abcdef"[b & 15];
        return out;
    }
};

std::string hashOf(const Bytes& data) {
    Hasher h;
    h.add(data.data(), data.size());
    return h.text();
}

std::string hashOf(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    Hasher h;
    std::vector<char> part(1 << 20);
    while (in.read(part.data(), (std::streamsize)part.size()) || in.gcount()) h.add(part.data(), (size_t)in.gcount());
    return h.text();
}

bool genuine(const Bytes& data, const Bytes& signature) {
    if (signature.size() != 64) return false;
    Hasher h;
    h.add(data.data(), data.size());
    Bytes digest = h.raw(), blob(8 + 64);
    BCRYPT_ECCKEY_BLOB head{BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32};
    memcpy(blob.data(), &head, 8);
    memcpy(blob.data() + 8, publicKey, 64);
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = !BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) &&
              !BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, blob.data(), (ULONG)blob.size(), 0) &&
              !BCryptVerifySignature(key, nullptr, digest.data(), 32, (PUCHAR)signature.data(), 64, 0);
    if (key) BCryptDestroyKey(key);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

struct Net {
    HINTERNET h;
    ~Net() { if (h) WinHttpCloseHandle(h); }
    operator HINTERNET() const { return h; }
};

Bytes fetch(const std::string& name, uint64_t limit, const std::function<void(uint64_t)>& got) {
    std::wstring address = wide(std::string(baseUrl) + name), host(256, 0), path(2048, 0);
    URL_COMPONENTS u{};
    u.dwStructSize = sizeof u;
    u.lpszHostName = host.data(), u.dwHostNameLength = 256;
    u.lpszUrlPath = path.data(), u.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(address.c_str(), 0, 0, &u)) throw Problem{"This Loader has no update address."};
    bool secure = u.nScheme == INTERNET_SCHEME_HTTPS;
    if (!secure) throw Problem{"This Loader has no safe update address."};
    Net session{WinHttpOpen(L"Loader", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0)};
    WinHttpSetTimeouts(session, 15000, 15000, 30000, 30000);
    Net link{WinHttpConnect(session, host.c_str(), u.nPort, 0)};
    Net ask{WinHttpOpenRequest(link, L"GET", path.c_str(), nullptr, nullptr, nullptr, secure ? WINHTTP_FLAG_SECURE : 0)};
    DWORD status = 0, size = sizeof status;
    if (!WinHttpAddRequestHeaders(ask, L"Cache-Control: no-cache", (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD) || !WinHttpSendRequest(ask, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(ask, nullptr))
        throw Problem{"The update server could not be reached. Check your internet connection."};
    WinHttpQueryHeaders(ask, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr);
    if (status != 200) throw Problem{"The update server answered with error " + std::to_string(status) + "."};
    Bytes out;
    for (;;) {
        DWORD ready = 0, read = 0;
        if (!WinHttpQueryDataAvailable(ask, &ready)) throw Problem{"The download was cut off."};
        if (!ready) break;
        if (out.size() + ready > limit) throw Problem{"A download is larger than it should be."};
        size_t at = out.size();
        out.resize(at + ready);
        if (!WinHttpReadData(ask, out.data() + at, ready, &read)) throw Problem{"The download was cut off."};
        out.resize(at + read);
        if (got) got(out.size());
    }
    return out;
}

static std::string readText(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

bool isGame(const fs::path& folder) {
    std::error_code e;
    return folder.is_absolute() && fs::exists(folder / L"Schedule I.exe", e) && fs::exists(folder / L"GameAssembly.dll", e) && fs::is_directory(folder / L"Schedule I_Data", e);
}

static constexpr const wchar_t* settingsKey = L"Software\\Schedule I Loader";

bool chooseGame(const fs::path& exe) {
    fs::path folder = exe.parent_path();
    if (lstrcmpiW(exe.filename().c_str(), L"Schedule I.exe") || !isGame(folder)) return false;
    std::wstring text = folder.wstring();
    return RegSetKeyValueW(HKEY_CURRENT_USER, settingsKey, L"Game", REG_SZ, text.c_str(), DWORD((text.size() + 1) * 2)) == ERROR_SUCCESS;
}

static fs::path chosenGame() {
    wchar_t text[1024] = {};
    DWORD size = sizeof text - 2;
    if (RegGetValueW(HKEY_CURRENT_USER, settingsKey, L"Game", RRF_RT_REG_SZ, nullptr, text, &size) || !*text) return {};
    return isGame(text) ? fs::path(text) : fs::path();
}

fs::path findGame() {
    if (fs::path picked = chosenGame(); !picked.empty()) return picked;
    std::vector<fs::path> steam, libraries;
    for (auto [root, key, value] : {std::tuple{HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"}, std::tuple{HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"}}) {
        wchar_t text[1024] = {};
        DWORD size = sizeof text - 2;
        if (!RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, text, &size) && *text) steam.push_back(text);
    }
    for (auto& s : steam) {
        libraries.push_back(s);
        std::istringstream lines(readText(s / L"steamapps" / L"libraryfolders.vdf"));
        for (std::string line; std::getline(lines, line);) {
            size_t at = line.find("\"path\"");
            size_t from = at == std::string::npos ? at : line.find('"', at + 6), to = line.rfind('"');
            if (from == std::string::npos || to <= from) continue;
            std::string raw = line.substr(from + 1, to - from - 1), clean;
            for (size_t i = 0; i < raw.size(); i++) {
                clean += raw[i];
                if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '\\') i++;
            }
            libraries.push_back(wide(clean));
        }
    }
    std::error_code e;
    for (auto& l : libraries) {
        fs::path game = l / L"steamapps" / L"common" / L"Schedule I";
        if (fs::exists(l / L"steamapps" / L"appmanifest_3164500.acf", e) && isGame(game)) return game;
    }
    return {};
}

bool gameRunning() {
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W p{};
    p.dwSize = sizeof p;
    bool found = false;
    for (BOOL more = Process32FirstW(all, &p); more && !found; more = Process32NextW(all, &p)) found = !lstrcmpiW(p.szExeFile, L"Schedule I.exe");
    CloseHandle(all);
    return found;
}

void rememberSelf() {
    wchar_t self[1024] = {};
    DWORD n = GetModuleFileNameW(nullptr, self, 1024);
    if (n && n < 1024) RegSetKeyValueW(HKEY_CURRENT_USER, settingsKey, L"Loader", REG_SZ, self, (n + 1) * 2);
}

bool waitForGame(const Progress& say) {
    for (int i = 0; gameRunning(); i++) {
        if (i == 240) return false;
        if (!i) say("Close Schedule I to install the update", 0);
        Sleep(500);
    }
    return true;
}

Manifest latest() {
    Bytes list = fetch("manifest.txt", 4 << 20), signature = fetch("manifest.sig", 64);
    if (!genuine(list, signature)) throw Problem{"The update does not come from the maker of this Loader. Nothing was changed."};
    Manifest next = parse({list.begin(), list.end()});
    DWORD newest = 0, size = sizeof newest;
    if (RegGetValueW(HKEY_CURRENT_USER, settingsKey, L"Build", RRF_RT_REG_DWORD, nullptr, &newest, &size)) newest = 0;
    if (newest > (DWORD)next.build) throw Problem{"The server offers an older version than the one you have. Nothing was changed."};
    newest = (DWORD)next.build;
    RegSetKeyValueW(HKEY_CURRENT_USER, settingsKey, L"Build", REG_DWORD, &newest, sizeof newest);
    return next;
}

static fs::path listFile(const fs::path& game) { return game / L"leet-loader.txt"; }

Manifest installed(const fs::path& game) {
    std::string text = readText(listFile(game));
    if (text.empty()) return {};
    try {
        return parse(text);
    } catch (Problem&) {
        return {};
    }
}

bool foreignLoader(const fs::path& game) {
    std::error_code e;
    fs::path dll = game / L"version.dll";
    if (!fs::exists(dll, e)) return false;
    Manifest known = installed(game);
    if (auto it = known.files.find("version.dll"); it != known.files.end() && hashOf(dll) == it->second.hash) return false;
    return readText(dll).find("models: mesh %s %s") == std::string::npos;
}

static void writeFile(const fs::path& file, const void* data, size_t size) {
    HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD wrote = 0;
    bool ok = h != INVALID_HANDLE_VALUE && WriteFile(h, data, (DWORD)size, &wrote, nullptr) && wrote == size && FlushFileBuffers(h);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (!ok) throw Problem{"A file could not be written. Check that the disk is not full and that your virus scanner did not block it."};
}

static void clearFolders(const fs::path& game, const std::string& path) {
    for (size_t cut = path.rfind('/'); cut != std::string::npos && cut; cut = path.rfind('/', cut - 1))
        if (!RemoveDirectoryW(under(game, path.substr(0, cut)).c_str())) return;
}

void update(const fs::path& game, const Manifest& next, const Progress& say) {
    if (!isGame(game)) throw Problem{"Schedule I was not found. Choose the folder it is installed in."};
    if (foreignLoader(game)) throw Problem{"Another mod loader is already in the game folder (version.dll). Remove it first, then open Leet Loader again."};
    Manifest old = installed(game);
    if (old.build > next.build) throw Problem{"The server offers an older version than the one you have. Nothing was changed."};
    fs::path waiting = game / L"leet-update";
    std::error_code e;
    fs::create_directories(waiting, e);
    std::vector<std::pair<std::string, Item>> need;
    std::set<size_t> packs;
    uint64_t total = 0, done = 0;
    size_t looked = 0;
    for (auto& [path, item] : next.files) {
        say("Checking files", (double)looked++ / (double)next.files.size());
        fs::path at = under(game, path);
        if (fs::file_size(at, e) == item.size && !e && hashOf(at) == item.hash) continue;
        need.push_back({path, item});
        if (hashOf(waiting / wide(item.hash)) != item.hash && packs.insert(item.pack).second) total += next.packs[item.pack].size;
    }
    ULARGE_INTEGER room{};
    if (GetDiskFreeSpaceExW(game.c_str(), &room, nullptr, nullptr) && room.QuadPart < total * 2 + (100ull << 20)) throw Problem{"There is not enough free space on the disk."};
    for (size_t index : packs) {
        const Item& pack = next.packs[index];
        Bytes data;
        for (int attempt = 1;; attempt++) {
            try {
                data = fetch(pack.hash, pack.size, [&](uint64_t got) { say("Downloading " + next.name, (double)(done + got) / (double)total); });
                if (data.size() != pack.size || hashOf(data) != pack.hash) throw Problem{"A download was damaged."};
                break;
            } catch (Problem&) {
                if (attempt == 3) throw;
                Sleep(1500);
            }
        }
        for (auto& [path, item] : need) {
            if (item.pack != index) continue;
            Bytes piece(data.begin() + (ptrdiff_t)item.at, data.begin() + (ptrdiff_t)(item.at + item.size));
            if (hashOf(piece) != item.hash) throw Problem{"A download was damaged."};
            writeFile(waiting / wide(item.hash), piece.data(), piece.size());
        }
        done += pack.size;
    }
    if (need.empty() && old.text == next.text) {
        fs::remove_all(waiting, e);
        return;
    }
    if (!waitForGame(say)) throw Problem{"Close Schedule I first, then press Try again."};
    say("Installing", 1);
    std::stable_partition(need.begin(), need.end(), [](auto& n) { return n.first != "version.dll"; });
    for (auto& [path, item] : need) {
        fs::path at = under(game, path);
        fs::create_directories(at.parent_path(), e);
        if (!CopyFileW((waiting / wide(item.hash)).c_str(), (at.wstring() + L".new").c_str(), FALSE) || !MoveFileExW((at.wstring() + L".new").c_str(), at.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw Problem{"A file could not be replaced. Close the game and try again."};
    }
    auto lower = [](std::string s) {
        for (auto& c : s) c = (char)tolower((unsigned char)c);
        return s;
    };
    std::set<std::string> kept;
    for (auto& [path, item] : next.files) kept.insert(lower(path));
    for (auto& [path, item] : old.files)
        if (!kept.count(lower(path))) {
            fs::remove(under(game, path), e);
            clearFolders(game, path);
        }
    writeFile(listFile(game), next.text.data(), next.text.size());
    for (auto& [path, item] : next.files) fs::remove(waiting / wide(item.hash), e);
    fs::remove(waiting, e);
}

void removeAll(const fs::path& game) {
    if (!isGame(game)) throw Problem{"Schedule I was not found. Choose the folder it is installed in."};
    if (gameRunning()) throw Problem{"Close Schedule I first."};
    Manifest old = installed(game);
    if (old.files.empty()) throw Problem{"This Loader has not installed anything."};
    std::error_code e;
    for (auto& [path, item] : old.files) {
        fs::path at = under(game, path);
        if (path == "version.dll" && foreignLoader(game)) continue;
        if (!fs::remove(at, e) && fs::exists(at)) throw Problem{"A file could not be removed. Close the game and try again."};
        clearFolders(game, path);
    }
    fs::remove(listFile(game), e);
}

bool updateSelf(const Manifest& next) {
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring old = std::wstring(self) + L".old", fresh = std::wstring(self) + L".new";
    DeleteFileW(old.c_str());
    if (next.loader.hash.empty() || hashOf(fs::path(self)) == next.loader.hash) return false;
    Bytes data = fetch(next.loader.hash, next.loader.size);
    if (hashOf(data) != next.loader.hash) throw Problem{"A download was damaged."};
    try {
        writeFile(fresh, data.data(), data.size());
    } catch (Problem&) {
        return false;
    }
    if (!MoveFileExW(self, old.c_str(), MOVEFILE_REPLACE_EXISTING)) return false;
    if (!MoveFileExW(fresh.c_str(), self, MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(old.c_str(), self, MOVEFILE_REPLACE_EXISTING);
        return false;
    }
    return true;
}
