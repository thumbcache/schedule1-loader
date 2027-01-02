#include "common.hpp"
#include "hook.hpp"
#include <cstdarg>
#include <cstdio>
#include <mutex>

static HMODULE self;

const std::wstring& gameDir() {
    static std::wstring dir = [] {
        wchar_t p[MAX_PATH];
        std::wstring s(p, GetModuleFileNameW(self, p, MAX_PATH));
        return s.substr(0, s.find_last_of(L"\\/") + 1);
    }();
    return dir;
}

void logf(const char* fmt, ...) {
    static std::mutex m;
    std::lock_guard lock(m);
    static bool moved = MoveFileExW((gameDir() + L"leet-menu.log").c_str(), (gameDir() + L"leet-menu-before.log").c_str(), MOVEFILE_REPLACE_EXISTING);
    (void)moved;
    static FILE* f = _wfopen((gameDir() + L"leet-menu.log").c_str(), L"w");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fflush(f);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        self = h;
        DisableThreadLibraryCalls(h);
        if (HANDLE t = CreateThread(nullptr, 0, hook::start, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
