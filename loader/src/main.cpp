#include "core.hpp"
#include <windows.h>
#include <commdlg.h>
#include <d2d1.h>
#include <dwmapi.h>
#include <dwrite_3.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <windowsx.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

enum { Tell = WM_APP + 1, Fresh, Done, Again };
enum Result { Failed, Ready, Removed };
enum Id { Close, Minimize, Main, Erase, Keep, Folder, News, Count };
struct Said { std::wstring text; double part; };
struct Fresher { std::wstring name; std::vector<std::wstring> notes; };
struct Button { D2D1_RECT_F box; bool shown = false, enabled = true; float glow = 0; };

static constexpr float width = 420, height = 588, bar = 48, middle = width / 2;
static HWND window;
static ID2D1Factory* factory;
static ID2D1HwndRenderTarget* target;
static IDWriteFactory* writer;
static IWICImagingFactory* imaging;
static ITaskbarList3* taskbar;
static HICON picture;
static Button buttons[Count];
static int hover = -1, pressed = -1, focus = -1;
static bool keyboard, asking, reading;
static IDWriteFontCollection* fonts;
static const wchar_t* family = L"Segoe UI";
static std::atomic<bool> busy{false};
static Result state = Failed;
static bool started;
static std::wstring status = L"Starting", version = L"";
static std::vector<std::wstring> notes;
static fs::path game;
static double wantPart = 0, part = 0;
static bool canRemove;

static std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

static float scale() {
    static auto dpiOf = (UINT(WINAPI*)(HWND))(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    UINT dpi = dpiOf && window ? dpiOf(window) : 0;
    return dpi ? dpi / 96.f : 1.f;
}

static void tell(const std::string& text, double done) { PostMessageW(window, Tell, 0, (LPARAM) new Said{wide(text), done}); }

static void work(bool removing) {
    if (busy.exchange(true)) return;
    asking = reading = false;
    started = true;
    wantPart = part = 0;
    std::thread([removing] {
        Result result = Failed;
        auto* found = new fs::path;
        try {
            *found = findGame();
            if (found->empty()) throw Problem{"Schedule I was not found. Choose the folder it is installed in."};
            if (removing) {
                removeAll(*found);
                tell("All gone. Your saves and settings are still here.", 0);
                result = Removed;
            } else {
                tell("Looking for updates", 0);
                Manifest next = latest();
                auto* news = new Fresher{wide(next.name), {}};
                for (auto& n : next.notes) news->notes.push_back(wide(n));
                PostMessageW(window, Fresh, 0, (LPARAM)news);
                if (updateSelf(next)) {
                    wchar_t self[MAX_PATH] = {};
                    GetModuleFileNameW(nullptr, self, MAX_PATH);
                    ShellExecuteW(nullptr, L"open", self, nullptr, nullptr, SW_SHOWNORMAL);
                    busy = false;
                    delete found;
                    PostMessageW(window, WM_CLOSE, 0, 0);
                    return;
                }
                update(*found, next, tell);
                tell("All set, have fun!", 1);
                result = Ready;
            }
        } catch (Problem& p) {
            tell(p.text, 0);
        } catch (std::exception&) {
            tell("Something went wrong. Try again.", 0);
        }
        PostMessageW(window, Done, result, (LPARAM)found);
    }).detach();
}

static bool lost() { return started && !busy && state == Failed && game.empty(); }

static void arrange() {
    for (auto& b : buttons) b.shown = false;
    auto put = [](Id id, float x, float y, float w, float h, bool enabled = true) { buttons[id].box = {x, y, x + w, y + h}, buttons[id].shown = true, buttons[id].enabled = enabled; };
    put(Close, width - 44, 9, 30, 30);
    put(Minimize, width - 78, 9, 30, 30);
    if (asking) {
        put(Keep, middle - 156, 428, 150, 54);
        put(Erase, middle + 6, 428, 150, 54);
    } else {
        put(Main, middle - 120, 428, 240, 54, !busy);
        std::vector<std::pair<Id, float>> row;
        if (!lost()) row.push_back({Folder, 84});
        if (!notes.empty()) row.push_back({News, 112});
        if (canRemove) row.push_back({Erase, 92});
        float all = -8;
        for (auto& [id, w] : row) all += w + 8;
        float x = middle - all / 2;
        for (auto& [id, w] : row) put(id, x, 514, w, 36, !busy || id == News), x += w + 8;
    }
    if (focus >= 0 && (!buttons[focus].shown || !buttons[focus].enabled)) focus = -1;
}

struct Pen {
    ID2D1RenderTarget* t;
    ID2D1SolidColorBrush* brush = nullptr;
    explicit Pen(ID2D1RenderTarget* to) : t(to) { t->CreateSolidColorBrush(D2D1::ColorF(0), &brush); }
    ~Pen() { brush->Release(); }
    ID2D1Brush* of(UINT32 rgb, float a = 1) {
        brush->SetColor(D2D1::ColorF(rgb, a));
        return brush;
    }
    float text(const std::wstring& s, D2D1_RECT_F box, float size, UINT32 rgb, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, bool wrap = false, bool middle = false, float a = 1) {
        IDWriteTextFormat* format = nullptr;
        IDWriteTextLayout* layout = nullptr;
        writer->CreateTextFormat(family, fonts, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &format);
        format->SetTextAlignment(align);
        format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        if (middle) format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        IDWriteInlineObject* dots = nullptr;
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, L'\\', 2};
        if (SUCCEEDED(writer->CreateEllipsisTrimmingSign(format, &dots))) format->SetTrimming(&trim, dots);
        float tall = 0;
        if (SUCCEEDED(writer->CreateTextLayout(s.c_str(), (UINT32)s.size(), format, box.right - box.left, box.bottom - box.top, &layout))) {
            DWRITE_TEXT_METRICS m;
            layout->GetMetrics(&m);
            tall = m.height;
            t->DrawTextLayout({box.left, box.top}, layout, of(rgb, a), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            layout->Release();
        }
        if (dots) dots->Release();
        format->Release();
        return tall;
    }
};

static constexpr UINT32 ground = 0xfff6f3, white = 0xffffff, blush = 0xffe2e5, ink = 0x5b3f38, soft = 0x9a7d76, accent = 0xe0647f, honey = 0xeaa557;
static constexpr auto bold = DWRITE_FONT_WEIGHT_EXTRA_BOLD, plain = DWRITE_FONT_WEIGHT_SEMI_BOLD;
static constexpr auto centre = DWRITE_TEXT_ALIGNMENT_CENTER;

static void button(Pen& p, Id id, const wchar_t* label, bool strong) {
    Button& b = buttons[id];
    if (!b.shown) return;
    float a = b.enabled ? 1 : 0.45f, grow = (pressed == id ? -1.5f : 1.5f * b.glow), tall = (b.box.bottom - b.box.top) / 2;
    D2D1_RECT_F at{b.box.left - grow, b.box.top - grow, b.box.right + grow, b.box.bottom + grow};
    D2D1_ROUNDED_RECT shape{at, tall + grow, tall + grow};
    if (strong && b.enabled)
        for (int i = 4; i > 0; i--) p.t->FillRoundedRectangle({{at.left - i, at.top + 4 - i, at.right + i, at.bottom + 5 + i}, tall + i, tall + i}, p.of(accent, 0.05f));
    p.t->FillRoundedRectangle(shape, p.of(strong ? accent : blush, a));
    if (b.glow > 0) p.t->FillRoundedRectangle(shape, p.of(strong ? white : accent, 0.12f * b.glow));
    if (keyboard && focus == id) p.t->DrawRoundedRectangle({{at.left - 4, at.top - 4, at.right + 4, at.bottom + 4}, tall + 4, tall + 4}, p.of(ink, 0.8f), 2);
    p.text(label, {at.left, at.top - 1, at.right, at.bottom - 1}, strong ? 19.f : id == Keep ? 17.f : 14.f, strong ? white : ink, strong ? bold : plain, centre, false, true, a);
}

static ID2D1Bitmap* load(ID2D1RenderTarget* t) {
    IWICBitmap* raw = nullptr;
    IWICFormatConverter* ready = nullptr;
    ID2D1Bitmap* out = nullptr;
    if (picture && SUCCEEDED(imaging->CreateBitmapFromHICON(picture, &raw)) && SUCCEEDED(imaging->CreateFormatConverter(&ready)) &&
        SUCCEEDED(ready->Initialize(raw, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
        t->CreateBitmapFromWicBitmap(ready, nullptr, &out);
    if (ready) ready->Release();
    if (raw) raw->Release();
    return out;
}

static void face(ID2D1RenderTarget* t, ID2D1Bitmap* icon, D2D1_POINT_2F at, float radius) {
    ID2D1BitmapBrush* brush = nullptr;
    if (!icon || FAILED(t->CreateBitmapBrush(icon, &brush))) return;
    float size = icon->GetSize().width, s = radius * 2 / (size * 0.84f);
    brush->SetInterpolationMode(D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    brush->SetTransform(D2D1::Matrix3x2F::Scale(s, s) * D2D1::Matrix3x2F::Translation(at.x - size * 0.47f * s, at.y - size * 0.46f * s));
    t->FillEllipse({at, radius, radius}, brush);
    brush->Release();
}

static void arc(ID2D1RenderTarget* t, ID2D1Brush* brush, D2D1_POINT_2F at, float radius, float amount) {
    if (amount < 0.004f) return;
    if (amount > 0.998f) return t->DrawEllipse({at, radius, radius}, brush, 6);
    ID2D1PathGeometry* path = nullptr;
    ID2D1GeometrySink* sink = nullptr;
    ID2D1StrokeStyle* round = nullptr;
    float angle = amount * 6.2831853f;
    factory->CreatePathGeometry(&path);
    path->Open(&sink);
    sink->BeginFigure({at.x, at.y - radius}, D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc({{at.x + std::sin(angle) * radius, at.y - std::cos(angle) * radius}, {radius, radius}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, amount > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    sink->Close();
    factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0, &round);
    t->DrawGeometry(path, brush, 6, round);
    round->Release(), sink->Release(), path->Release();
}

static void draw(ID2D1RenderTarget* t) {
    Pen p(t);
    t->Clear(D2D1::ColorF(ground));
    ID2D1Bitmap* icon = load(t);
    face(t, icon, {27, 24}, 12);
    p.text(L"Leet Loader", {47, 0, 220, bar - 2}, 14, ink, bold, DWRITE_TEXT_ALIGNMENT_LEADING, false, true);
    for (Id id : {Close, Minimize}) {
        Button& b = buttons[id];
        float x = (b.box.left + b.box.right) / 2, y = (b.box.top + b.box.bottom) / 2;
        t->FillEllipse({{x, y}, 15, 15}, p.of(id == Close ? accent : blush, b.glow));
        ID2D1StrokeStyle* round = nullptr;
        factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0, &round);
        ID2D1Brush* mark = p.of(id == Close && b.glow > 0.5f ? white : soft);
        if (id == Minimize) t->DrawLine({x - 5, y}, {x + 5, y}, mark, 2, round);
        else t->DrawLine({x - 4.5f, y - 4.5f}, {x + 4.5f, y + 4.5f}, mark, 2, round), t->DrawLine({x + 4.5f, y - 4.5f}, {x - 4.5f, y + 4.5f}, mark, 2, round);
        round->Release();
    }

    if (reading) {
        p.text(L"What's new", {30, 72, width - 30, 104}, 24, ink, bold, centre);
        t->FillRoundedRectangle({{30, 120, width - 30, 404}, 26, 26}, p.of(white));
        float y = 142;
        for (auto& n : notes) {
            if (y > 372) break;
            t->FillEllipse({{54, y + 9}, 4, 4}, p.of(accent));
            y += p.text(n, {70, y, width - 50, 400}, 14, ink, plain, DWRITE_TEXT_ALIGNMENT_LEADING, true) + 12;
        }
    } else {
        D2D1_POINT_2F at{middle, 156};
        bool wrong = started && !busy && state == Failed;
        t->FillEllipse({at, 82, 82}, p.of(white));
        t->DrawEllipse({at, 82, 82}, p.of(blush), 6);
        arc(t, p.of(state == Ready && !busy ? honey : accent), at, 82, (float)part);
        face(t, icon, at, 72);
        p.text(L"Leet Loader", {20, 258, width - 20, 298}, 30, ink, bold, centre);
        std::wstring below = version.empty() ? L"for Schedule I" : L"Schedule I, " + version;
        for (auto& c : below)
            if (c == L'V' && !version.empty()) c = L'v';
        p.text(below, {20, 298, width - 20, 320}, 14, soft, plain, centre);
        std::wstring say = asking ? L"Remove the mod? Your saves and settings stay." : status;
        if (busy && part > 0.001) say += L"  " + std::to_wstring((int)std::floor(part * 100)) + L"%";
        p.text(say, {44, 338, width - 44, 416}, 15, wrong && !asking ? 0xc23a55 : ink, plain, centre, true);
    }
    if (icon) icon->Release();

    if (asking) button(p, Keep, L"Keep it", false), button(p, Erase, L"Remove", true);
    else {
        button(p, Main, busy ? L"One moment" : lost() ? L"Choose game" : state == Ready ? L"Play" : state == Removed ? L"Install" : L"Try again", true);
        button(p, Folder, L"Folder", false), button(p, News, reading ? L"Back" : L"What's new", false), button(p, Erase, L"Remove", false);
    }
}

static void paint() {
    if (!target) {
        RECT r;
        GetClientRect(window, &r);
        float dpi = 96 * scale();
        if (FAILED(factory->CreateHwndRenderTarget(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), dpi, dpi), D2D1::HwndRenderTargetProperties(window, D2D1::SizeU(r.right, r.bottom)), &target))) return;
    }
    arrange();
    target->BeginDraw();
    draw(target);
    if (target->EndDraw() == (HRESULT)D2DERR_RECREATE_TARGET) target->Release(), target = nullptr;
}

static void animate() {
    bool moving = false;
    for (int i = 0; i < Count; i++) {
        float want = hover == i && buttons[i].enabled ? 1.f : 0.f;
        if (std::abs(buttons[i].glow - want) > 0.01f) buttons[i].glow += (want - buttons[i].glow) * 0.28f, moving = true;
        else buttons[i].glow = want;
    }
    if (std::abs(part - wantPart) > 0.0005) part += (wantPart - part) * 0.2, moving = true;
    else part = wantPart;
    if (!moving) KillTimer(window, 1);
    InvalidateRect(window, nullptr, FALSE);
}

static void wake() {
    SetTimer(window, 1, 15, nullptr);
    InvalidateRect(window, nullptr, FALSE);
}

static void loadFonts(HINSTANCE self) {
    IDWriteFactory5* five = nullptr;
    IDWriteInMemoryFontFileLoader* memory = nullptr;
    IDWriteFontSetBuilder1* builder = nullptr;
    IDWriteFontSet* set = nullptr;
    IDWriteFontCollection1* made = nullptr;
    if (FAILED(writer->QueryInterface(__uuidof(IDWriteFactory5), (void**)&five)) || FAILED(five->CreateInMemoryFontFileLoader(&memory)) || FAILED(five->RegisterFontFileLoader(memory)) || FAILED(five->CreateFontSetBuilder(&builder))) return;
    for (int id : {2, 3}) {
        HRSRC found = FindResourceW(self, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
        HGLOBAL held = found ? LoadResource(self, found) : nullptr;
        IDWriteFontFile* file = nullptr;
        if (!held || FAILED(memory->CreateInMemoryFontFileReference(five, LockResource(held), SizeofResource(self, found), nullptr, &file)) || FAILED(builder->AddFontFile(file))) return;
        file->Release();
    }
    if (FAILED(builder->CreateFontSet(&set)) || FAILED(five->CreateFontCollectionFromFontSet(set, &made))) return;
    UINT32 index = 0;
    BOOL there = FALSE;
    if (FAILED(made->FindFamilyName(L"Nunito", &index, &there)) || !there) return;
    fonts = made, family = L"Nunito";
}

static void pickGame() {
    wchar_t file[1024] = L"";
    std::wstring start = game.wstring();
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o, o.hwndOwner = window, o.lpstrFile = file, o.nMaxFile = 1024;
    o.lpstrFilter = L"Schedule I.exe\0Schedule I.exe\0";
    o.lpstrTitle = L"Choose Schedule I.exe";
    o.lpstrInitialDir = start.empty() ? nullptr : start.c_str();
    o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&o)) return;
    if (chooseGame(file)) return work(false);
    status = L"That is not the game folder. Pick the Schedule I.exe that Steam installed.";
    state = Failed;
}

static void press(int id) {
    if (id < 0 || !buttons[id].shown || !buttons[id].enabled) return;
    if (id == Close) PostMessageW(window, WM_CLOSE, 0, 0);
    else if (id == Minimize) ShowWindow(window, SW_MINIMIZE);
    else if (id == Folder) pickGame();
    else if (id == Keep) asking = false;
    else if (id == News) reading = !reading;
    else if (id == Erase) reading = false, asking ? work(true) : void(asking = true);
    else if (lost()) pickGame();
    else if (state != Ready) work(false);
    else if ((INT_PTR)ShellExecuteW(nullptr, L"open", L"steam://rungameid/3164500", nullptr, nullptr, SW_SHOWNORMAL) > 32) PostMessageW(window, WM_CLOSE, 0, 0);
    else status = L"Steam could not be opened. Start Schedule I from Steam.";
    wake();
}

static int under(LPARAM at) {
    float s = scale(), x = GET_X_LPARAM(at) / s, y = GET_Y_LPARAM(at) / s;
    for (int i = 0; i < Count; i++) {
        auto& b = buttons[i];
        if (b.shown && x >= b.box.left && x < b.box.right && y >= b.box.top && y < b.box.bottom) return i;
    }
    return -1;
}


static LRESULT CALLBACK onMessage(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
        case Again:
            if (started && !busy && state != Removed) work(false);
            return 0;
        case Tell: {
            Said* s = (Said*)b;
            if (s->part < wantPart) part = s->part;
            status = s->text, wantPart = s->part;
            if (taskbar) taskbar->SetProgressValue(w, (ULONGLONG)(wantPart * 1000), 1000);
            delete s;
            wake();
            return 0;
        }
        case Fresh: {
            Fresher* n = (Fresher*)b;
            version = n->name, notes = n->notes;
            delete n;
            wake();
            return 0;
        }
        case Done: {
            fs::path* found = (fs::path*)b;
            busy = false, state = (Result)a, game = *found;
            delete found;
            reading = false;
            canRemove = !game.empty() && installed(game).build > 0;
            if (taskbar) taskbar->SetProgressState(w, state == Failed ? TBPF_ERROR : TBPF_NOPROGRESS);
            wake();
            return 0;
        }
        case WM_TIMER:
            animate();
            return 0;
        case WM_PAINT:
            paint();
            ValidateRect(w, nullptr);
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_NCCALCSIZE:
            if (a) return 0;
            break;
        case WM_NCHITTEST: {
            POINT p{GET_X_LPARAM(b), GET_Y_LPARAM(b)};
            ScreenToClient(w, &p);
            return p.y >= 0 && p.y < bar * scale() && under(MAKELPARAM(p.x, p.y)) < 0 ? HTCAPTION : HTCLIENT;
        }
        case WM_NCACTIVATE: return DefWindowProcW(w, m, a, -1);
        case WM_MOUSEMOVE: {
            int now = under(b);
            if (now != hover) hover = now, wake();
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
            return 0;
        }
        case WM_MOUSELEAVE:
            hover = -1, wake();
            return 0;
        case WM_LBUTTONDOWN:
            pressed = under(b), keyboard = false;
            SetCapture(w), wake();
            return 0;
        case WM_LBUTTONUP: {
            int was = pressed;
            pressed = -1;
            ReleaseCapture();
            if (was >= 0 && was == under(b)) press(was);
            wake();
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(b) != HTCLIENT) break;
            SetCursor(LoadCursor(nullptr, hover >= 0 && buttons[hover].enabled ? IDC_HAND : IDC_ARROW));
            return TRUE;
        case WM_KEYDOWN:
            if (a == VK_TAB) {
                static const int order[] = {Main, Keep, Folder, News, Erase};
                int step = GetKeyState(VK_SHIFT) < 0 ? 4 : 1, at = focus < 0 ? (step == 1 ? 4 : 0) : int(std::find(order, order + 5, focus) - order);
                for (int i = 0; i < 5; i++) {
                    at = (at + step) % 5;
                    if (buttons[order[at]].shown && buttons[order[at]].enabled) {
                        focus = order[at], keyboard = true;
                        break;
                    }
                }
                wake();
            }
            if (a == VK_RETURN || a == VK_SPACE) press(focus >= 0 ? focus : asking ? Keep : Main);
            if (a == VK_ESCAPE && asking) press(Keep);
            else if (a == VK_ESCAPE && reading) press(News);
            return 0;
        case WM_DPICHANGED: {
            RECT* r = (RECT*)b;
            if (target) target->Release(), target = nullptr;
            SetWindowPos(w, nullptr, r->left, r->top, int(width * LOWORD(a) / 96), int(height * LOWORD(a) / 96), SWP_NOZORDER | SWP_NOACTIVATE);
            wake();
            return 0;
        }
        case WM_SIZE:
            if (target) target->Release(), target = nullptr;
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        case WM_CLOSE:
            if (busy && MessageBoxW(w, L"Leet Loader is still working. Close it anyway?", L"Leet Loader", MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
            break;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, a, b);
}

int WINAPI wWinMain(HINSTANCE self, HINSTANCE, PWSTR, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    HANDLE one = CreateMutexW(nullptr, TRUE, L"Local\\LeetLoader");
    if (GetLastError() == ERROR_ALREADY_EXISTS && WaitForSingleObject(one, 5000) == WAIT_TIMEOUT) {
        if (HWND other = FindWindowW(L"LeetLoader", nullptr)) ShowWindow(other, SW_RESTORE), SetForegroundWindow(other), PostMessageW(other, Again, 0, 0);
        return 0;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) || FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory)) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&writer)) || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&imaging)))) {
        MessageBoxW(nullptr, L"Windows could not open the Leet Loader window.", L"Leet Loader", MB_OK | MB_ICONERROR);
        return 1;
    }
    rememberSelf();
    loadFonts(self);
    picture = (HICON)LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, 256, 256, 0);
    WNDCLASSEXW c{};
    c.cbSize = sizeof c, c.lpfnWndProc = onMessage, c.hInstance = self, c.lpszClassName = L"LeetLoader";
    c.hCursor = LoadCursor(nullptr, IDC_ARROW);
    c.hIcon = (HICON)LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    c.hIconSm = (HICON)LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&c);
    window = CreateWindowExW(WS_EX_APPWINDOW, c.lpszClassName, L"Leet Loader", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, 0, 0, (int)width, (int)height, nullptr, nullptr, self, nullptr);
    int w = int(width * scale()), h = int(height * scale());
    SetWindowPos(window, nullptr, (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, SWP_NOZORDER | SWP_FRAMECHANGED);
    int round = 2;
    MARGINS shade{0, 0, 1, 0};
    DwmSetWindowAttribute(window, 33, &round, sizeof round);
    DwmExtendFrameIntoClientArea(window, &shade);
    if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&taskbar))) || FAILED(taskbar->HrInit())) taskbar = nullptr;
    work(false);
    ShowWindow(window, SW_SHOW);
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;) TranslateMessage(&m), DispatchMessageW(&m);
    return 0;
}
