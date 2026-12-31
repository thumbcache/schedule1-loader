#include "common.hpp"
#include "inventory.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace inv {
Options options;
std::atomic<bool> demo{false};
static std::mutex lock;
static std::shared_ptr<const View> current = std::make_shared<View>();
static Orders orders;
static std::string message;
static DWORD messageAt;

static std::filesystem::path optionPath() { return std::filesystem::path(gameDir()) / L"leet-inventory" / L"settings.ini"; }

void loadOptions() {
    std::ifstream f(optionPath());
    std::string word;
    for (int n; f >> word >> n;) {
        if (word == "key" && n > 0 && n < 256) options.key = n;
        if (word == "dropkey" && n > 0 && n < 256) options.dropKey = n;
        if (word == "containers") options.containers = n != 0;
        if (word == "pickup") options.pickup = n != 0;
        if (word == "reload") options.reload = n != 0;
    }
}

void saveOptions() {
    std::error_code e;
    std::filesystem::create_directories(optionPath().parent_path(), e);
    std::ofstream(optionPath()) << "key " << options.key << "\ndropkey " << options.dropKey << "\ncontainers " << options.containers << "\npickup " << options.pickup << "\nreload " << options.reload << "\n";
}

std::shared_ptr<const View> view() {
    std::lock_guard g(lock);
    return current;
}

void show(View&& next) {
    std::lock_guard g(lock);
    if (GetTickCount() - messageAt < 5000) next.notice = message;
    current = std::make_shared<View>(std::move(next));
}

void say(const std::string& text) {
    std::lock_guard g(lock);
    message = text;
    messageAt = GetTickCount();
}

void act(const Action& action) {
    std::lock_guard g(lock);
    if (orders.moves.size() < 32) orders.moves.push_back(action);
}

void craftMore(const std::string& id, int count) {
    std::lock_guard g(lock);
    orders.crafts.push_back({id, count});
}

void dropJob(int index) {
    std::lock_guard g(lock);
    orders.drops.push_back(index);
}

void requestClose() {
    std::lock_guard g(lock);
    orders.close = true;
}

void orderToss(bool stack) {
    std::lock_guard g(lock);
    orders.toss = stack ? 2 : 1;
}

Orders takeOrders() {
    std::lock_guard g(lock);
    return std::exchange(orders, {});
}
}
