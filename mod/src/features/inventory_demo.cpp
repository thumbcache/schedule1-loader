#include "common.hpp"
#include "inventory.hpp"
#include <algorithm>
#include <cmath>
#include <d3d11.h>
#include <map>

namespace inv {
struct Kind { const char *id, *name, *category; int limit; float price; int shape; unsigned a, b; };
static const Kind kinds[] = {
    {"ogkush", "OG Kush", "Product", 20, 19, 0, 0x5E9B3C, 0x3B6B25}, {"baggie", "Baggie", "Packaging", 20, 0.5f, 1, 0xC9D6DE, 0x8FA3B0},
    {"battery", "Battery", "Ingredient", 20, 4, 2, 0x2C2F33, 0xE0A13A}, {"m1911mag", "M1911 Magazine", "Tools", 1, 10, 3, 0x6F767D, 0x3E444A},
    {"cap", "Cap", "Clothing", 1, 20, 4, 0x9C3030, 0x6E1F1F}, {"flashlight", "Flashlight", "Tools", 1, 7.5f, 5, 0x4A4F55, 0xF2E08A},
    {"soil", "Soil", "Agriculture", 10, 5, 1, 0x7A5230, 0x4F331C}, {"banana", "Banana", "Ingredient", 20, 1, 6, 0xF0CC3A, 0xB5922A},
    {"gasoline", "Gasoline", "Ingredient", 20, 2.5f, 7, 0xC0392B, 0x7E2219}, {"fertilizer", "Fertilizer", "Agriculture", 10, 15, 1, 0x4F8F4A, 0x2F5C2C},
    {"energydrink", "Energy Drink", "Ingredient", 20, 3, 2, 0x3178C6, 0xDADDE1}, {"speedgrow", "Speed Grow", "Agriculture", 10, 15, 7, 0x58B368, 0x2F7A3E},
    {"motoroil", "Motor Oil", "Ingredient", 20, 3, 7, 0x35383C, 0xC9A227}, {"metalsign", "Metal Sign", "Decoration", 10, 10, 8, 0xA9B0B7, 0x6C737A},
};
struct Thing { const Kind* kind; int quality, value, count; std::string pack; };

struct FakeSlot : Slot {
    Item item;
    int clothing = 0;
    Thing* thing() const { return (Thing*)item.get(); }
    Item held() const override { return item; }
    int count() const override { return item ? thing()->count : 0; }
    int limit(const Item& i) const override { return ((Thing*)i.get())->kind->limit; }
    bool canGive() const override { return true; }
    bool canTake() const override { return true; }
    bool allows(const Item& i) const override { return !clothing || (clothing == 9 && ((Thing*)i.get())->kind->shape == 4); }
    static std::string keyOf(const Thing& t) { return std::string(t.kind->id) + "|" + std::to_string(t.quality) + "|" + std::to_string(t.value) + "|" + t.pack; }
    bool stacks(const Item& i) const override { return item && keyOf(*thing()) == keyOf(*(Thing*)i.get()); }
    Item copy(const Item& i, int n) const override {
        auto t = std::make_shared<Thing>(*(Thing*)i.get());
        t->count = n;
        return t;
    }
    void put(const Item& i) override { item = i; }
    void change(int by) override {
        thing()->count += by;
        if (thing()->count <= 0) item = nullptr;
    }
    void clear() override { item = nullptr; }
    std::string key() const override { return keyOf(*thing()); }
    std::string order() const override { return std::string(thing()->kind->category) + key(); }
    std::string id() const override { return thing()->kind->id; }
};

static const Kind* kindOf(const std::string& id) {
    for (auto& k : kinds)
        if (id == k.id) return &k;
    return nullptr;
}

static Item make(const char* id, int count, int quality = -1, int value = -1, const char* pack = "") { return std::make_shared<Thing>(Thing{kindOf(id), quality, value, count, pack}); }

static Cell cellOf(const FakeSlot& s) {
    Cell c;
    if (!s.item) return c;
    auto& t = *s.thing();
    c.key = s.key();
    c.name = t.kind->name;
    c.category = t.kind->category;
    c.icon = t.kind->id;
    c.count = t.count;
    c.limit = t.kind->limit;
    c.grade = t.quality;
    c.value = t.kind->price * t.count;
    if (t.value >= 0) c.detail = "Loaded " + std::to_string(t.value);
    if (!t.pack.empty()) c.detail = "Packed in " + t.pack;
    return c;
}

static std::vector<FakeSlot>* const slots = new std::vector<FakeSlot>[AreaCount];

static void stock() {
    slots[Back].resize(24), slots[Bar].resize(8), slots[Wear].resize(10), slots[Box].resize(20);
    for (int i = 0; i < 10; i++) slots[Wear][i].clothing = i + 1;
    auto fill = [](Area area, std::vector<std::pair<int, Item>> items) {
        for (auto& [i, item] : items) slots[area][i].item = item;
    };
    fill(Back, {{0, make("ogkush", 14, 3, -1, "Baggie")}, {1, make("ogkush", 20, 2)}, {2, make("battery", 6)}, {4, make("m1911mag", 1, -1, 7)}, {5, make("m1911mag", 1, -1, 3)}, {8, make("soil", 8)}, {9, make("banana", 17)}, {10, make("cap", 1)}, {13, make("gasoline", 9)}, {17, make("energydrink", 12)}, {19, make("baggie", 20)}, {20, make("battery", 3)}, {22, make("motoroil", 4)}});
    fill(Bar, {{0, make("flashlight", 1)}, {1, make("ogkush", 5, 4, -1, "Baggie")}, {3, make("baggie", 12)}, {7, make("m1911mag", 1, -1, 7)}});
    fill(Wear, {{8, make("cap", 1)}});
    fill(Box, {{0, make("fertilizer", 10)}, {1, make("fertilizer", 4)}, {2, make("speedgrow", 6)}, {5, make("ogkush", 20, 1)}, {6, make("ogkush", 11, 0)}, {12, make("metalsign", 3)}});
}

static const std::vector<Recipe>& book() {
    static const auto all = readRecipes("flashlight 1 | 8 | battery 2\nspeedgrow 1 | 30 | energydrink 3, banana 3, gasoline 1\nfertilizer 1 | 30 | soil 2, banana 5\nbattery 2 | 20 | metalsign 1\nmetalsign 1 | 20 | battery 2, motoroil 1\nleet_missing 1 | 5 | battery 1\n");
    return all;
}

static Slots pointers(Area area) {
    Slots out;
    for (auto& s : slots[area]) out.push_back(&s);
    return out;
}

static void publish(const std::vector<Job>& queue, bool box) {
    View v;
    v.ready = true;
    v.box = box;
    v.boxTitle = "Large Storage Rack";
    v.player = "Leet";
    for (int a = 0; a < AreaCount; a++)
        for (auto& s : slots[a])
            if (a != Box || box) v.area[a].push_back(cellOf(s));
    if (box && !v.area[Box][13].has()) {
        Cell& c = v.area[Box][13];
        c.key = "cash", c.name = "Cash", c.category = "Cash", c.count = c.limit = 1, c.cash = 750, c.frozen = true;
    }
    Slots carried = pointers(Bar), back = pointers(Back);
    carried.insert(carried.end(), back.begin(), back.end());
    for (auto& r : book()) {
        auto* k = kindOf(r.id);
        if (!k) continue;
        RecipeView out{r.id, k->name, k->category, k->id, r.amount, possible(r, carried), r.seconds, false, {}};
        for (auto& p : r.parts) out.parts.push_back({kindOf(p.id)->name, p.amount, total(carried, p.id)});
        v.recipes.push_back(out);
    }
    for (auto& j : queue) v.queue.push_back({kindOf(j.id)->name, j.id, j.waiting, j.left, std::min(1.f, j.elapsed / recipeOf(book(), j.id)->seconds)});
    v.mixes = {{"OG Kush", "Cuke", "Green Lantern"}, {"OG Kush", "Banana", "Sticky Breeze"}, {"Green Lantern", "Battery", "Night Shift"}};
    show(std::move(v));
}

void demoTick() {
    static std::vector<Job> queue;
    static DWORD last = GetTickCount();
    static bool box = true;
    if (slots[Back].empty()) stock();
    float dt = (GetTickCount() - last) / 1000.f;
    last = GetTickCount();
    Orders orders = takeOrders();
    Sets sets;
    for (int a = 0; a < AreaCount; a++)
        if (a != Box || box) sets.area[a] = pointers((Area)a);
    for (auto& a : orders.moves)
        if (std::string problem = perform(a, sets, [](const Item&) { return std::string(); }); !problem.empty()) say(problem);
    for (auto& [id, n] : orders.crafts) queue.push_back({id, n});
    for (int i : orders.drops)
        if (i < (int)queue.size()) queue.erase(queue.begin() + i);
    Slots all = sets.area[Bar];
    all.insert(all.end(), sets.area[Back].begin(), sets.area[Back].end());
    if (!queue.empty()) advance(queue, dt, [&](const std::string& id) -> std::string {
        auto* r = recipeOf(book(), id);
        if (queue.front().elapsed < r->seconds) return "wait";
        return craft(*r, make(id.c_str(), 1), all, all) == Craft::Done ? "" : "Waiting for ingredients";
    });
    if (orders.close) demoClose(), box = !box;
    publish(queue, box);
}

static bool part(int shape, float x, float y, int layer) {
    auto rect = [&](float a, float b, float c, float d) { return x > a && y > b && x < c && y < d; };
    auto round = [&](float cx, float cy, float rx, float ry) { return (x - cx) * (x - cx) / (rx * rx) + (y - cy) * (y - cy) / (ry * ry) < 1; };
    switch (shape) {
        case 0: return layer ? round(0.42f, 0.45f, 0.1f, 0.1f) || round(0.6f, 0.62f, 0.09f, 0.09f) || rect(0.47f, 0.75f, 0.53f, 0.95f) : round(0.35f, 0.5f, 0.23f, 0.23f) || round(0.65f, 0.5f, 0.23f, 0.23f) || round(0.5f, 0.28f, 0.2f, 0.22f) || round(0.5f, 0.68f, 0.23f, 0.2f);
        case 1: return layer ? rect(0.22f, 0.16f, 0.78f, 0.26f) || rect(0.35f, 0.5f, 0.65f, 0.7f) : rect(0.2f, 0.12f, 0.8f, 0.9f);
        case 2: return layer ? rect(0.33f, 0.18f, 0.67f, 0.4f) || rect(0.44f, 0.08f, 0.56f, 0.18f) : rect(0.33f, 0.18f, 0.67f, 0.92f);
        case 3: return layer ? rect(0.36f, 0.1f, 0.64f, 0.2f) || rect(0.32f, 0.82f, 0.7f, 0.92f) : rect(0.36f, 0.1f, 0.66f, 0.9f);
        case 4: return layer ? rect(0.45f, 0.55f, 0.95f, 0.66f) : round(0.45f, 0.6f, 0.33f, 0.34f) && y < 0.64f;
        case 5: return layer ? round(0.8f, 0.5f, 0.06f, 0.2f) : rect(0.08f, 0.4f, 0.62f, 0.6f) || rect(0.6f, 0.3f, 0.8f, 0.7f);
        case 6: return layer ? rect(0.76f, 0.13f, 0.84f, 0.24f) : round(0.45f, 0.4f, 0.42f, 0.45f) && !round(0.34f, 0.26f, 0.42f, 0.4f) && y > 0.18f;
        case 7: return layer ? rect(0.36f, 0.45f, 0.64f, 0.72f) || rect(0.42f, 0.08f, 0.58f, 0.18f) : rect(0.28f, 0.26f, 0.72f, 0.92f) || rect(0.42f, 0.16f, 0.58f, 0.3f);
        default: return layer ? rect(0.2f, 0.4f, 0.8f, 0.46f) || rect(0.2f, 0.54f, 0.65f, 0.6f) : rect(0.1f, 0.25f, 0.9f, 0.75f);
    }
}

void demoIcons() {
    static bool done;
    void* backend = ImGui::GetIO().BackendRendererUserData;
    if (done || !backend) return;
    done = true;
    ID3D11Device* device = *(ID3D11Device**)backend;
    constexpr int n = 512;
    std::vector<unsigned> pixels(n * n);
    for (auto& k : kinds) {
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float u = (x + 0.5f) / n, v = 1 - (y + 0.5f) / n;
                unsigned c = part(k.shape, u, v, 1) ? k.b : k.a;
                bool on = part(k.shape, u, v, 0) || part(k.shape, u, v, 1);
                pixels[y * n + x] = (on ? 0xFF000000 : 0) | (c & 255) << 16 | (c & 0xFF00) | c >> 16;
            }
        D3D11_TEXTURE2D_DESC d{n, n, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
        D3D11_SUBRESOURCE_DATA data{pixels.data(), n * 4, 0};
        ID3D11Texture2D* texture = nullptr;
        if (FAILED(device->CreateTexture2D(&d, &data, &texture))) return;
        icons::offer(k.id, texture, {0, 1}, {1, 0});
        texture->Release();
    }
}
}
