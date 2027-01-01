#include "use_models.hpp"
#include "use_treat.hpp"
#include "goods.hpp"

namespace use {
using substances::Kind;

const char* fileOf(Model model) {
    if (const char* file = treat::file(model)) return file;
    static const char* const files[ModelCount] = {"joint", "ember", "lighter", "flame", "mirror", "powder", "straw", "blotter", "pill", "mushroom", "gummy", "brownie", "bottle", "bottlecap", "can", "cantab", "tumbler", "wineglass", "shotglass", "liquor", "pen", "vaporiser", "glasspipe", "fog", "led", "roll", "wrap", "strip", "slats", "straps", "pillbottle", "kitbox", "heap", "bag", "grains", "card", "powder", "bong", "stem", "column", "bubbles", "froth", "injector", "injectorcap", "heap1", "heap2", "heap3", "heap4", "dust", "crumbs"};
    return files[model];
}

std::string meshOf(Model model, const Look& look) { return model == Mirror ? goods::trayNamed(look.tray).mesh : std::string("use/") + fileOf(model) + ".mesh"; }

static std::vector<Finish> trayFinish(const std::string& name) {
    std::vector<Finish> out;
    for (auto& c : goods::trayNamed(name).coats) out.push_back({{c.r, c.g, c.b}, c.metal, c.gloss, 1, 0, c.image});
    return out;
}

std::vector<Finish> finishOf(Model model, const Look& look) {
    if (auto own = treat::finish(model); !own.empty()) return own;
    static const Finish glass{{0.82f, 0.88f, 0.9f}, 0, 0.95f, 0.16f, 0}, steel{{0.72f, 0.73f, 0.75f}, 1, 0.7f, 1, 0}, cream{{0.88f, 0.84f, 0.74f}, 0, 0.25f, 1, 0};
    switch (model) {
    case Joint: return {{{0.9f, 0.87f, 0.8f}, 0, 0.12f}, {{0.78f, 0.62f, 0.4f}, 0, 0.1f}, {{0.35f, 0.26f, 0.17f}, 0, 0.1f}, {{0.24f, 0.23f, 0.22f}, 0, 0.05f}};
    case Ember: return {{{1, 0.36f, 0.06f}, 0, 0.1f, 1, 1}};
    case Lighter: return {{{0.62f, 0.07f, 0.06f}, 0, 0.75f}, steel, {{0.2f, 0.2f, 0.21f}, 0.8f, 0.35f}, {{0.08f, 0.08f, 0.09f}, 0, 0.4f}};
    case Flame: return {{{1, 0.62f, 0.16f}, 0, 0, 0.75f, 1}, {{1, 0.93f, 0.66f}, 0, 0, 1, 1}};
    case Mirror: return trayFinish(look.tray);
    case Bag: return {{{0.86f, 0.89f, 0.9f}, 0, 0.8f, 0.3f}, {{0.16f, 0.36f, 0.62f}, 0, 0.5f}, {look.tint, 0, 0}};
    case Card: return {{{0.07f, 0.13f, 0.24f}, 0, 0.62f}, {{0.86f, 0.68f, 0.32f}, 1, 0.7f}, {{0.72f, 0.74f, 0.77f}, 0.6f, 0.6f}, {{0.03f, 0.03f, 0.03f}, 0, 0.35f}};
    case Heap:
    case Heap1:
    case Heap2:
    case Heap3:
    case Heap4:
    case SecondLine:
    case Powder: return {{look.tint, 0, 0, 1, 0, std::string("use/") + fileOf(model) + ".ltex"}};
    case Dust:
    case Crumbs:
    case Grains: return {{look.tint * 0.96f, 0, 0}};
    case Straw: return {{{0.74f, 0.79f, 0.66f}, 0, 0.12f}, {{0.62f, 0.67f, 0.54f}, 0, 0.1f}, {{0.3f, 0.45f, 0.3f}, 0, 0.1f}};
    case Blotter: return {{{0.93f, 0.9f, 0.82f}, 0, 0.08f}, {{0.56f, 0.2f, 0.52f}, 0, 0.08f}};
    case Pill: return {{look.tint, 0, 0.35f}, {look.tint * 0.6f, 0, 0.3f}};
    case Mushroom: return {{{0.8f, 0.73f, 0.6f}, 0, 0.15f}, {{0.33f, 0.22f, 0.16f}, 0, 0.08f}, {{0.62f, 0.4f, 0.2f}, 0, 0.35f}};
    case Gummy: return {{look.tint, 0, 0.55f}};
    case Brownie: return {{{0.2f, 0.11f, 0.06f}, 0, 0.12f}, {{0.27f, 0.15f, 0.08f}, 0, 0.4f}};
    case Bottle: return {{{0.24f, 0.1f, 0.03f}, 0, 0.92f, 0.82f}, cream, {{0.13f, 0.3f, 0.2f}, 0, 0.3f}};
    case BottleCap: return {{{0.13f, 0.3f, 0.2f}, 0.6f, 0.55f}};
    case Can: return {steel, {{0.12f, 0.24f, 0.4f}, 0.7f, 0.6f}, {{0.85f, 0.84f, 0.8f}, 0.4f, 0.5f}, {{0.03f, 0.03f, 0.03f}, 0, 0.1f}};
    case CanTab: return {steel};
    case Liquor: return {{{0.8f, 0.85f, 0.84f}, 0, 0.95f, 0.22f}, cream, {{0.36f, 0.12f, 0.1f}, 0, 0.3f}};
    case Pen: return {{look.tint, 0, 0.6f}, {{0.72f, 0.72f, 0.74f}, 0.9f, 0.7f}, {{0.83f, 0.47f, 0.08f}, 0, 0.93f}, {{0.03f, 0.03f, 0.032f}, 0, 0.5f}};
    case Vaporiser: return {glass, steel, {{0.07f, 0.075f, 0.085f}, 0.5f, 0.55f}, {look.tint, 0, 0.75f, 1, 0.25f}};
    case GlassPipe: return {glass, {look.tint, 0, 0.85f}};
    case Bong: return {glass, {{0.12f, 0.36f, 0.3f}, 0, 0.93f, 0.6f}};
    case Stem: return {glass, {{0.12f, 0.36f, 0.3f}, 0, 0.93f, 0.6f}, {{0.24f, 0.31f, 0.13f}, 0, 0.08f}};
    case Column: return {{{0.88f, 0.89f, 0.9f}, 0, 0.05f, 0.5f}};
    case Bubbles:
    case Froth: return {{{0.93f, 0.97f, 0.97f}, 0, 0.95f, 0.4f}};
    case Fog: return {{{0.88f, 0.89f, 0.9f}, 0, 0.05f, 0.55f}};
    case Led: return {{{0.55f, 0.8f, 1}, 0, 0.1f, 1, 1}};
    default: return {glass};
    }
}

Finish liquidFinish(const Look& look) { return {look.tint, 0, 0.85f, look.tint.x + look.tint.y + look.tint.z > 2.4f ? 0.3f : 0.72f, 0}; }

static bool has(const std::string& text, const char* word) { return text.find(word) != std::string::npos; }

bool wear(Look& look, const std::string& mesh, V colour) {
    if (look.model == Powder || look.model == Pen || look.model == Vaporiser) look.tint = colour;
    if (look.model == Pen) return has(mesh, "vape");
    if (look.model == Gummy || look.model == Brownie) look.model = has(mesh, "brownie") ? Brownie : Gummy;
    if (look.model == Blotter) return has(mesh, "tab");
    if (look.model == Pill) return has(mesh, "pill");
    return look.model == Brownie || (look.model == Gummy && has(mesh, "gummy"));
}

V within(V stretch, Q facing) {
    Q back = inverse(facing);
    V x = turn(back, {stretch.x, 0, 0}), y = turn(back, {0, stretch.y, 0}), z = turn(back, {0, 0, stretch.z});
    return {length({x.x, y.x, z.x}), length({x.y, y.y, z.y}), length({x.z, y.z, z.z})};
}

Fit fitOf(const std::string& mesh) {
    if (has(mesh, "vape")) return {1, around({0, 1, 0}, 90), {0, 0, 0.05f}};
    if (has(mesh, "tab")) return {0.23f, {}, {}};
    if (has(mesh, "pill")) return {0.29f, {}, {}};
    if (has(mesh, "brownie")) return {0.8f, {}, {}};
    if (has(mesh, "gummydrop")) return {0.66f, around({1, 0, 0}, 50), {}};
    return {0.56f, around({1, 0, 0}, 78), {}};
}
}
