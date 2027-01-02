#include "update_core.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "place.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "imgui_internal.h"
#include <bcrypt.h>
#include <shellapi.h>
#include <winhttp.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>

namespace updates {
using namespace ui;
using Bytes = std::vector<unsigned char>;

static std::mutex lock;
static Release next;
static std::atomic<bool> found{false}, shown{false}, leaving{false}, hasLoader{false};

struct Net {
    HINTERNET h = nullptr;
    ~Net() { if (h) WinHttpCloseHandle(h); }
    operator HINTERNET() const { return h; }
};

static Bytes fetch(const std::string& name, size_t most) {
    std::string whole = baseUrl + name;
    std::wstring address(whole.begin(), whole.end());
    wchar_t host[256] = {}, path[1024] = {};
    URL_COMPONENTS u{};
    u.dwStructSize = sizeof u, u.lpszHostName = host, u.dwHostNameLength = 255, u.lpszUrlPath = path, u.dwUrlPathLength = 1023;
    if (!WinHttpCrackUrl(address.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return {};
    Net session{WinHttpOpen(L"Loader", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0)};
    if (!session) return {};
    WinHttpSetTimeouts(session, 10000, 10000, 10000, 10000);
    Net link{WinHttpConnect(session, host, u.nPort, 0)};
    if (!link) return {};
    Net ask{WinHttpOpenRequest(link, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE)};
    if (!ask || !WinHttpAddRequestHeaders(ask, L"Cache-Control: no-cache", (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD) ||
        !WinHttpSendRequest(ask, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(ask, nullptr)) return {};
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(ask, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr);
    if (status != 200) return {};
    Bytes out;
    for (;;) {
        DWORD ready = 0, got = 0;
        if (!WinHttpQueryDataAvailable(ask, &ready)) return {};
        if (!ready) return out;
        size_t at = out.size();
        if (at + ready > most) return {};
        out.resize(at + ready);
        if (!WinHttpReadData(ask, out.data() + at, ready, &got)) return {};
        out.resize(at + got);
    }
}

static bool genuine(const Bytes& data, const Bytes& signature) {
    if (data.empty() || signature.size() != 64) return false;
    BCRYPT_ALG_HANDLE sha = nullptr, curve = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    unsigned char digest[32], blob[72];
    BCRYPT_ECCKEY_BLOB head{BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32};
    memcpy(blob, &head, 8);
    memcpy(blob + 8, publicKey, 64);
    bool ok = !BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, nullptr, 0) && !BCryptCreateHash(sha, &hash, nullptr, 0, nullptr, 0, 0) &&
              !BCryptHashData(hash, (PUCHAR)data.data(), (ULONG)data.size(), 0) && !BCryptFinishHash(hash, digest, 32, 0) &&
              !BCryptOpenAlgorithmProvider(&curve, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) &&
              !BCryptImportKeyPair(curve, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, blob, sizeof blob, 0) &&
              !BCryptVerifySignature(key, nullptr, digest, 32, (PUCHAR)signature.data(), 64, 0);
    if (key) BCryptDestroyKey(key);
    if (hash) BCryptDestroyHash(hash);
    if (curve) BCryptCloseAlgorithmProvider(curve, 0);
    if (sha) BCryptCloseAlgorithmProvider(sha, 0);
    return ok;
}

static std::wstring loaderPath() {
    wchar_t text[1024] = {};
    DWORD size = sizeof text - 2;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Schedule I Loader", L"Loader", RRF_RT_REG_SZ, nullptr, text, &size)) return {};
    std::filesystem::path file = text;
    std::error_code e;
    if (!file.is_absolute() || lstrcmpiW(file.extension().c_str(), L".exe") || !std::filesystem::is_regular_file(file, e)) return {};
    return file.wstring();
}

static void look() {
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-loader.txt", std::ios::binary);
    if (!in) return;
    Release now = read({std::istreambuf_iterator<char>(in), {}});
    Bytes list = fetch("manifest.txt", 4 << 20), signature = fetch("manifest.sig", 64);
    if (!genuine(list, signature)) return logf("updates: no answer");
    Release offered = read({list.begin(), list.end()});
    bool more = newer(now, offered);
    logf("updates: have %d, offered %d", now.build, offered.build);
    if (!more) return;
    hasLoader = !loaderPath().empty();
    std::lock_guard g(lock);
    next = offered;
    found = true;
}

static void openLoader() {
    std::wstring file = loaderPath();
    if (file.empty()) return;
    wchar_t windows[MAX_PATH] = {};
    GetWindowsDirectoryW(windows, MAX_PATH);
    std::wstring shell = std::wstring(windows) + L"\\explorer.exe", quoted = L"\"" + file + L"\"";
    ShellExecuteW(nullptr, L"open", shell.c_str(), quoted.c_str(), nullptr, SW_SHOWNORMAL);
}

static void menu() {
    static bool asked;
    if (!asked) {
        asked = true;
        if (game::plain()) std::thread([] {
            try {
                look();
            } catch (std::exception&) {
            }
        }).detach();
    }
    if (found && servers::atMenu() && !servers::open() && !modules::covers()) found = false, shown = true;
    if (!leaving.exchange(false)) return;
    openLoader();
    il::callStatic(il::cls("UnityEngine", "Application"), "Quit");
}

static bool covers() { return shown; }
static void later() { shown = false; }
static void hide(const Frame&) {
    if (shown.exchange(false)) found = true;
}

static float paragraph(float x, float y, float wide, const std::string& text, float px, ImU32 color) {
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.size();
        while (end > at && measure(text.substr(at, end - at).c_str(), px).x > wide * G) {
            size_t space = text.rfind(' ', end - 1);
            end = space == std::string::npos || space <= at ? end - 1 : space;
        }
        if (end == at) end++;
        write(inside(x, y + px / 2), text.substr(at, end - at).c_str(), px, color);
        y += px + 5;
        at = end;
        while (at < text.size() && text[at] == ' ') at++;
    }
    return y;
}

static std::atomic<bool> greet{false};
static void thanks() {
    static float age;
    constexpr float most = 8;
    if (!greet && !servers::atMenu()) return;
    if (age >= most) return;
    age += std::min(ImGui::GetIO().DeltaTime, 0.1f);
    float in = std::clamp(age / 0.5f, 0.f, 1.f), out = std::clamp((most - age) / 1.2f, 0.f, 1.f), t = in * out;
    const char* line = "Thanks for using leet loader and supporting us";
    ImVec2 text = measure(line, 18), size{text.x + 56 * G, 52 * G}, screen = ImGui::GetIO().DisplaySize, at{std::floor((screen.x - size.x) / 2), std::floor(44 * G - (1 - in) * 24 * G)};
    ImGui::SetNextWindowPos(at), ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(t, 0.01f));
    if (ImGui::Begin("thanks", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing)) {
        ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + size.x, at.y + size.y}, tone(0, 0.784f), 6 * G);
        write({at.x + 28 * G, at.y + size.y / 2}, line, 18, tone(0xFFFFFF));
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

static void draw() {
    thanks();
    static float t;
    if (!shown && t == 0) return;
    t += ((shown ? 1.f : 0.f) - t) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!shown && t < 0.01f) t = 0;
    if (t == 0) return;
    Release r;
    {
        std::lock_guard g(lock);
        r = next;
    }
    bool ready = hasLoader;
    if (gamePanel("update", "Update available", 520, 380, t)) {
        write(inside(30, 66), (r.name + " is ready to install.").c_str(), 16, tone(0xFFFFFF));
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(inside(20, 88), inside(500, 292), tone(0xFFFFFF, 0.05f), 5 * G);
        float y = 102;
        for (auto& n : r.notes) {
            if (y > 262) break;
            d->AddCircleFilled(inside(38, y + 7), 2.5f * G, tone(0x278218));
            y = paragraph(50, y, 430, n, 14, tone(0xFFFFFF, 0.85f)) + 6;
        }
        write(inside(30, 312), ready ? "The game closes and Leet Loader installs it." : "Close the game and open Leet Loader to install it.", 12, tone(0xA8A8A8));
        ImGui::SetCursorScreenPos(inside(ready ? 250 : 380, 334));
        if (gameButton(ready ? "Later" : "OK", {120 * G, 30 * G}, 0x707070, 0x4D4D4D, 14)) shown = false;
        if (ready) {
            ImGui::SetCursorScreenPos(inside(380, 334));
            if (gameButton("Update now", {120 * G, 30 * G}, 0x278218, 0x1B5C11, 14)) shown = false, leaving = true;
        }
    }
    endGamePanel();
}

static void demo() {
    static bool given;
    if (GetEnvironmentVariableA("LEET_THANKS", nullptr, 0)) greet = true;
    if (given || !GetEnvironmentVariableA("LEET_UPDATE", nullptr, 0)) return;
    given = true;
    std::lock_guard g(lock);
    next = {90, "Version 9", {"Being arrested takes everything you carry and wear", "Drug effects add up", "Rules and presets when a new world is made", "Outfit presets and side jobs", "Fast clicks in the inventory no longer lose or double items for friends who joined your game"}};
    hasLoader = true;
    shown = true;
}
}

extern const Module updateModule;
const Module updateModule{.name = "updates", .menu = updates::menu, .enter = updates::hide, .draw = updates::draw, .covers = updates::covers, .close = updates::later, .demo = updates::demo};
