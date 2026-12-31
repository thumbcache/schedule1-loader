#pragma once
#include "imgui.h"
#include <d3d11_1.h>
namespace glass {
constexpr int lampLimit = 16;
struct Lamp { float at[4], color[4], cone[4]; };
struct View {
    float nearPlane = 0.1f, farPlane = 1000, tangent = 0.577f, seconds = 0.016f;
    float up[3] = {0, 1, 0}, sun[4] = {}, handsNear = 0.01f, handsFar = 1000;
    bool deep = false, front = false;
    int lamps = 0;
    Lamp lamp[lampLimit] = {};
};
struct Look {
    float bloom = 0, sharpen = 0, vignette = 0, night = 0, filmic = 0;
    float contrast = 1, saturation = 1, warmth = 0, exposure = 1;
    float haze = 0, bounce = 0, farBlur = 0, occlude = 0, contact = 0, glow = 0;
    float adapt = 0, smooth = 0, grain = 0, aberration = 0;
    float tint[4] = {1, 1, 1, 0}, shade[4] = {1, 1, 1, 1};
    int quality = 2;
};
enum Cost { CostEdges, CostBloom, CostLight, CostLamps, CostCompose, CostFinish, CostCount };
extern bool late;
float cost(int part);
int share(IUnknown* depth, const View& view);
View shared(int slot);
ID3D11ShaderResourceView* depthView(bool hands);
bool depthTurned();
void keepDepth(ID3D11Device* device, ID3D11DeviceContext* context, int slot, bool front);
void demoDepth();
const View& demoView();
void fit(ID3D11Device* device, ID3D11Texture2D* backbuffer);
void capture(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* backbuffer);
bool enhance(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* backbuffer, ID3D11RenderTargetView* target, const Look& look, const View& view);
void draw(ImDrawList* list, ImVec2 a, ImVec2 b, float rounding, float alpha);
void reset();
}
