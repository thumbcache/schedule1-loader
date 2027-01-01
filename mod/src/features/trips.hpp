#pragma once
#include "trips_model.hpp"
#include "game.hpp"
#include <atomic>
#include <functional>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;
struct ID3D11RenderTargetView;
namespace glass { struct View; }

namespace trips {
struct Options {
    std::atomic<float> strength{100};
    std::atomic<bool> gentle{false}, adds{true};
};
extern Options opt;

struct Eye { Vec3 at, right{1, 0, 0}, up{0, 1, 0}, ahead{0, 0, 1}; };

toll::Loads loads();
void change(const std::function<void(toll::Loads&)>& how);
void slept(float minutes);
void warnWith(const toll::Signs& signs);
bool wiped();

bool showing();
void show(const Screen& screen, const Eye& eye, float clock);
void hide();
bool draw(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* buffer, ID3D11RenderTargetView* target, const glass::View& view, float step = 0);
}
