#include "camera_options.hpp"
#include "common.hpp"
#include "style.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>

namespace camera {
Options opt;
std::atomic<bool> dirty{false};

static std::filesystem::path file() { return gameDir() + L"leet-camera.ini"; }

template <class F> static void entries(F&& each) {
    each("fov_foot", opt.foot), each("fov_sprint", opt.sprint), each("fov_vehicle", opt.car), each("fov_seat", opt.seat), each("fov_held", opt.held);
    each("distance", opt.distance), each("look_speed", opt.look), each("view_key", opt.key), each("shoulder_key", opt.swap);
    each("left_shoulder", opt.leftSide), each("look_returns", opt.returns), each("third_person", opt.outside), each("first_person_in_car", opt.inCar);
}

static void limit(std::atomic<float>& v, float lo, float hi, bool unset) {
    if (!unset || v != 0) v = std::clamp(v.load(), lo, hi);
}

void loadOptions() {
    std::ifstream f(file());
    std::map<std::string, std::string> found;
    for (std::string line; std::getline(f, line);)
        if (auto eq = line.find('='); eq != std::string::npos) found[line.substr(0, eq)] = line.substr(eq + 1);
    entries([&](const char* key, auto& value) {
        if (auto it = found.find(key); it != found.end()) value = (std::decay_t<decltype(value.load())>)std::atof(it->second.c_str());
    });
    for (auto* v : {&opt.foot, &opt.car, &opt.seat, &opt.held}) limit(*v, 50, 110, true);
    limit(opt.sprint, 0, 25, false), limit(opt.distance, 1.2f, 4.5f, false), limit(opt.look, 0.3f, 2, false);
}

void saveOptions() {
    std::ofstream f(file());
    entries([&](const char* key, auto& value) { f << key << '=' << value.load() << '\n'; });
    dirty = false;
}

static std::string keyName(int vk) {
    char name[32] = "";
    if (vk) GetKeyNameTextA(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC) << 16, name, sizeof name);
    return vk ? *name ? name : "Key " + std::to_string(vk) : "None";
}

static int pressed() {
    for (int vk = 8; vk < 0xDF; vk++) {
        bool usable = vk == VK_BACK || vk == VK_TAB || (vk >= VK_SPACE && vk != VK_LWIN && vk != VK_RWIN && (vk < VK_LSHIFT || vk > VK_RMENU));
        if (usable && GetAsyncKeyState(vk) & 0x8000) return vk;
    }
    return 0;
}

bool keyRow(const char* label, std::atomic<int>& key) {
    using ui::G;
    static const char* waiting;
    bool mine = waiting == label;
    ImGui::PushID(label);
    ImVec2 p = ui::gameRow(label);
    ImGui::SetCursorScreenPos({p.x + ImGui::GetContentRegionAvail().x - 130 * G, p.y + 4 * G});
    std::string text = mine ? "Press a key" : keyName(key);
    if (ui::gameButton(text.c_str(), {120 * G, 26 * G}, 0x707070, 0x4D4D4D, 14)) waiting = mine ? nullptr : label;
    ImGui::SetCursorScreenPos({p.x, p.y + 34 * G});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
    if (!mine) return false;
    if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) waiting = nullptr;
    int vk = waiting ? pressed() : 0;
    if (!vk) return false;
    key = vk == VK_BACK ? 0 : vk;
    waiting = nullptr;
    return true;
}

void drawSettings() {
    static bool changed;
    auto tick = [&](const char* label, std::atomic<bool>& value) {
        bool on = value;
        if (ui::gameTick(label, on)) value = on, changed = true;
    };
    auto view = [&](const char* label, std::atomic<float>& value) {
        if (value > 0) changed |= ui::gameSlider(label, value, 50, 110, "%.0f\xC2\xB0");
    };
    view("Field of view on foot", opt.foot);
    changed |= ui::gameSlider("Wider while sprinting", opt.sprint, 0, 25, "%.0f%%");
    view("Field of view in vehicles", opt.car);
    view("Field of view in the driver's seat", opt.seat);
    view("Field of view of held items", opt.held);
    if (opt.foot <= 0) ui::hintText("The field of view sliders appear once you have been in a world.");
    changed |= keyRow("Change view", opt.key);
    changed |= keyRow("Swap shoulder", opt.swap);
    changed |= ui::gameSlider("Third person distance", opt.distance, 1.2f, 4.5f, "%.1f m");
    ui::hintText("Tap the view key to change view. Hold it and scroll to move the camera closer or further away.");
    changed |= ui::gameSlider("Look speed in the driver's seat", opt.look, 0.3f, 2, "%.2f");
    tick("Look ahead again while driving", opt.returns);
    if (changed && !ImGui::IsMouseDown(0)) saveOptions(), changed = false;
}
}
