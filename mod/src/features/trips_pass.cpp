#include "common.hpp"
#include "glass.hpp"
#include "trips.hpp"
#include "trips_shaders.inc"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <mutex>

namespace trips {
struct Surface {
    ID3D11Texture2D* texture = nullptr;
    ID3D11ShaderResourceView* view = nullptr;
    ID3D11RenderTargetView* target = nullptr;
    UINT w = 0, h = 0;
};
struct Constants {
    Screen screen;
    float time, keep, aspect, hasPast;
    float px[2], nearPlane, farPlane;
    float tangent, hasDepth, hasHands, flip;
    float eye[4], right[4], above[4], ahead[4];
    float handLens[2], stepBy[2];
};
static_assert(sizeof(Screen) == 96 && sizeof(Constants) % 16 == 0);

static std::mutex lock;
static std::atomic<bool> visible{false};
static Screen screen;
static Eye eye;
static float clockNow;

static ID3D11Device* owner;
static bool broken;
static ID3D11VertexShader* vertex;
static ID3D11PixelShader *shrinkShader, *spreadShader, *tripShader;
static ID3D11SamplerState *mirror, *border;
static ID3D11Buffer* constants;
static Surface copy, soft[2], past[2];
static DXGI_FORMAT copied;
static DWORD drawnAt;

bool showing() { return visible; }
void show(const Screen& next, const Eye& from, float clock) {
    std::lock_guard g(lock);
    screen = next, eye = from, clockNow = clock;
    visible = next.any();
}
void hide() { visible = false; }

template <class T> static void drop(T*& p) {
    if (p) p->Release();
    p = nullptr;
}
static void drop(Surface& s) { drop(s.view), drop(s.target), drop(s.texture), s.w = s.h = 0; }

static void dropAll() {
    for (auto* s : {&copy, &soft[0], &soft[1], &past[0], &past[1]}) drop(*s);
    drop(vertex), drop(shrinkShader), drop(spreadShader), drop(tripShader), drop(mirror), drop(border), drop(constants), drop(owner);
    broken = false, drawnAt = 0;
}

static DXGI_FORMAT stored(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ? DXGI_FORMAT_R8G8B8A8_TYPELESS : f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? DXGI_FORMAT_B8G8R8A8_TYPELESS : f;
}
static DXGI_FORMAT plain(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
        default: return f;
    }
}

static bool make(ID3D11Device* d, Surface& s, UINT w, UINT h, DXGI_FORMAT format, bool target) {
    drop(s);
    D3D11_TEXTURE2D_DESC td{w, h, 1, 1, format, {1, 0}, D3D11_USAGE_DEFAULT, UINT(D3D11_BIND_SHADER_RESOURCE | (target ? D3D11_BIND_RENDER_TARGET : 0)), 0, 0};
    D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
    vd.Format = plain(format), vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D, vd.Texture2D.MipLevels = 1;
    s.w = w, s.h = h;
    return SUCCEEDED(d->CreateTexture2D(&td, nullptr, &s.texture)) && SUCCEEDED(d->CreateShaderResourceView(s.texture, &vd, &s.view)) &&
           (!target || SUCCEEDED(d->CreateRenderTargetView(s.texture, nullptr, &s.target)));
}

static bool sampler(ID3D11Device* d, D3D11_TEXTURE_ADDRESS_MODE mode, ID3D11SamplerState** out) {
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR, sd.AddressU = sd.AddressV = sd.AddressW = mode, sd.MaxLOD = D3D11_FLOAT32_MAX;
    return SUCCEEDED(d->CreateSamplerState(&sd, out));
}

static bool prepare(ID3D11Device* d) {
    if (d != owner) {
        dropAll();
        owner = d;
        d->AddRef();
        D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
        broken = FAILED(d->CreateVertexShader(code_vs, sizeof code_vs, nullptr, &vertex)) || FAILED(d->CreatePixelShader(code_shrink, sizeof code_shrink, nullptr, &shrinkShader)) ||
                 FAILED(d->CreatePixelShader(code_spread, sizeof code_spread, nullptr, &spreadShader)) || FAILED(d->CreatePixelShader(code_trip, sizeof code_trip, nullptr, &tripShader)) ||
                 !sampler(d, D3D11_TEXTURE_ADDRESS_MIRROR, &mirror) || !sampler(d, D3D11_TEXTURE_ADDRESS_CLAMP, &border) || FAILED(d->CreateBuffer(&bd, nullptr, &constants));
        logf("trips: shaders %s", broken ? "failed" : "ok");
    }
    return !broken;
}

static bool fit(ID3D11Device* d, const D3D11_TEXTURE2D_DESC& src) {
    if (copy.texture && copy.w == src.Width && copy.h == src.Height && copied == src.Format) return true;
    if (src.Width < 64 || src.Height < 64) return false;
    copied = src.Format, drawnAt = 0;
    bool ok = make(d, copy, src.Width, src.Height, stored(src.Format), false);
    for (auto& s : soft) ok = ok && make(d, s, src.Width / 4, src.Height / 4, DXGI_FORMAT_R10G10B10A2_UNORM, true);
    for (auto& s : past) ok = ok && make(d, s, src.Width, src.Height, DXGI_FORMAT_R10G10B10A2_UNORM, true);
    logf("trips: picture %ux%u format %d, %s", src.Width, src.Height, (int)src.Format, ok ? "ok" : "failed");
    if (!ok) broken = true;
    return ok;
}

static void put(float (&to)[4], Vec3 v) { to[0] = v.x, to[1] = v.y, to[2] = v.z, to[3] = 0; }

static void paint(ID3D11DeviceContext* c, ID3D11PixelShader* shader, std::initializer_list<ID3D11ShaderResourceView*> from, ID3D11RenderTargetView* to, UINT w, UINT h, ID3D11RenderTargetView* second = nullptr) {
    ID3D11ShaderResourceView *none[5] = {}, *views[5] = {};
    std::copy(from.begin(), from.end(), views);
    ID3D11RenderTargetView* targets[] = {to, second};
    D3D11_VIEWPORT vp{0, 0, (float)w, (float)h, 0, 1};
    c->PSSetShaderResources(0, 5, none);
    c->OMSetRenderTargets(second ? 2 : 1, targets, nullptr);
    c->RSSetViewports(1, &vp);
    c->PSSetShader(shader, nullptr, 0);
    c->PSSetShaderResources(0, 5, views);
    c->Draw(3, 0);
    c->PSSetShaderResources(0, 5, none);
}

static void bind(ID3D11DeviceContext* c) {
    ID3D11SamplerState* samplers[] = {mirror, border};
    c->IASetInputLayout(nullptr);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(vertex, nullptr, 0);
    c->PSSetSamplers(0, 2, samplers);
    c->PSSetConstantBuffers(0, 1, &constants);
    c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    c->OMSetDepthStencilState(nullptr, 0);
    c->RSSetState(nullptr);
}

static void fill(Constants& k, const glass::View& view, float step) {
    {
        std::lock_guard g(lock);
        k.screen = screen, k.time = clockNow;
        put(k.eye, eye.at), put(k.right, eye.right), put(k.above, eye.up), put(k.ahead, eye.ahead);
    }
    k.keep = std::min(std::exp(-step / std::max(k.screen.trails * 0.26f, 0.001f)), 0.94f);
    k.aspect = (float)copy.w / copy.h;
    k.nearPlane = view.nearPlane, k.farPlane = view.farPlane, k.tangent = view.tangent;
    k.hasDepth = view.deep && glass::depthView(false), k.hasHands = k.hasDepth > 0 && view.front && glass::depthView(true), k.flip = glass::depthTurned();
    k.handLens[0] = view.handsNear, k.handLens[1] = view.handsFar;
}

bool draw(ID3D11Device* d, ID3D11DeviceContext* c, ID3D11Texture2D* buffer, ID3D11RenderTargetView* target, const glass::View& view, float step) {
    if (!visible) return false;
    D3D11_TEXTURE2D_DESC src;
    buffer->GetDesc(&src);
    if (!prepare(d) || !fit(d, src)) return false;
    DWORD now = GetTickCount();
    bool follows = drawnAt && now - drawnAt < 150;
    static Constants k;
    fill(k, view, step > 0 ? step : view.seconds);
    k.hasPast = follows;
    drawnAt = now ? now : 1;
    if (src.SampleDesc.Count > 1) c->ResolveSubresource(copy.texture, 0, buffer, 0, plain(src.Format));
    else c->CopySubresourceRegion(copy.texture, 0, 0, 0, 0, buffer, 0, nullptr);
    bind(c);
    auto send = [&](float px, float py, float x, float y) {
        k.px[0] = px, k.px[1] = py, k.stepBy[0] = x, k.stepBy[1] = y;
        c->UpdateSubresource(constants, 0, nullptr, &k, 0, 0);
    };
    float w = 1.f / copy.w, h = 1.f / copy.h;
    send(w, h, 1.f / soft[0].w, 0);
    paint(c, shrinkShader, {copy.view}, soft[0].target, soft[0].w, soft[0].h);
    paint(c, spreadShader, {soft[0].view}, soft[1].target, soft[0].w, soft[0].h);
    send(w, h, 0, 1.f / soft[0].h);
    paint(c, spreadShader, {soft[1].view}, soft[0].target, soft[0].w, soft[0].h);
    paint(c, tripShader, {copy.view, soft[0].view, past[0].view, glass::depthView(false), glass::depthView(true)}, target, copy.w, copy.h, past[1].target);
    std::swap(past[0], past[1]);
    return true;
}
}
