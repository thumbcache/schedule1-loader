#pragma once
#include "il2cpp.hpp"
#include "inventory.hpp"

namespace inv {
Item keep(Object* object);
int countOf(Object* item);
std::string idOf(Object* item);
std::string keyOf(Object* item);
bool isCash(Object* item);
float cashOf(Object* item);
struct GameSlot;
float takeCash(GameSlot& slot, bool half);
float putCash(GameSlot& slot, float amount);
Object* definitionOf(Object* item);
Object* definitionById(const std::string& id);
void forgetDefinitions();
bool backpack(std::vector<Object*>& slots, bool usable = false);
std::string whyNotNow();
void carriedChanged();
Cell cellOf(Object* item);
std::string itemText(Object* item);
Object* itemFrom(const std::string& text);
std::string iconOf(Object* item, Object* definition);

struct GameSlot : Slot {
    il::Held slot;
    bool echoes = false, settling = false;
    void expectEcho();
    void touched();
    explicit GameSlot(Object* object = nullptr) { slot.set(object); }
    GameSlot(const GameSlot&) = delete;
    ~GameSlot() override { slot.set(nullptr); }
    Object* item() const;
    Item held() const override;
    int count() const override;
    int limit(const Item& item) const override;
    bool canGive() const override;
    bool canTake() const override;
    bool allows(const Item& item) const override;
    bool stacks(const Item& item) const override;
    Item copy(const Item& item, int amount) const override;
    void put(const Item& item) override;
    void change(int by) override;
    void clear() override;
    std::string key() const override;
    std::string order() const override;
    std::string id() const override;
};

struct Files {
    std::string world, player;
    std::vector<Stored> all;
    int newest() const;
    void open(const std::string& worldName, const std::string& playerName);
    bool write(Stored stored, bool pending);
    void dropPending();
    bool hasPending() const;
};
std::string readText(const std::wstring& path);
std::wstring wide(const std::string& text);
}
