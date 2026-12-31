#include "common.hpp"
#include "glass.hpp"
#include "shaders.inc"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

namespace glass {
struct Surface {
    ID3D11Texture2D* texture = nullptr;
    ID3D11ShaderResourceView* view = nullptr;
    ID3D11RenderTargetView* target = nullptr;
    float w = 0, h = 0;
};
struct Constants {
    float px[4], tone[4], color[4], film[4], air[4], lens[4], quality[4], light[4], up[4], sun[4], tint[4], shade[4], mode[4], front[4];
    Lamp lamps[lampLimit];
};
enum Shader { Deepen, Gather, Clean, LampLight, Down, Rise, Meter, Smooth, Compose, Defocus, Finish, Ballot, Soften, ShaderCount };
static constexpr int chainLength = 6;

static ID3D11VertexShader* vertex;
static ID3D11PixelShader* shader[ShaderCount];
static ID3D11SamplerState* sampler;
static ID3D11Buffer *constants, *stepData;

static Surface copy, small[2];
static D3D11_TEXTURE2D_DESC copied;
static Surface scene, plainScene, stage[2], flat, soft[2], marks[2], mist, down[chainLength], up[chainLength], meter[2], ballot;
static ID3D11Texture2D* ballotRead;
static D3D11_TEXTURE2D_DESC fitted;
static bool broken, meterReady;

static Surface depth[2];
static D3D11_TEXTURE2D_DESC depthDesc[2];
static std::atomic<bool> demoWanted{false};
static int votes, upright;
bool late;

struct Packet {
    IUnknown* depth = nullptr;
    View view;
};
static std::mutex packetLock;
static Packet packets[32];

static constexpr int timerFrames = 4, stamps = CostCount + 1;
static ID3D11Query *whole[timerFrames], *stamp[timerFrames][stamps];
static bool waiting[timerFrames];
static int timerAt;
static std::atomic<float> spent[CostCount];
float cost(int part) { return spent[part]; }

template <class T> static void drop(T*& p) {
    if (p) p->Release();
    p = nullptr;
}
static void drop(Surface& s) {
    drop(s.view), drop(s.target), drop(s.texture);
    s.w = s.h = 0;
}

static bool make(ID3D11Device* d, Surface& s, UINT w, UINT h, DXGI_FORMAT format, bool target = true, DXGI_FORMAT view = DXGI_FORMAT_UNKNOWN) {
    drop(s);
    D3D11_TEXTURE2D_DESC td{w, h, 1, 1, format, {1, 0}, D3D11_USAGE_DEFAULT, UINT(D3D11_BIND_SHADER_RESOURCE | (target ? D3D11_BIND_RENDER_TARGET : 0)), 0, 0};
    D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
    vd.Format = view == DXGI_FORMAT_UNKNOWN ? format : view;
    vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    vd.Texture2D.MipLevels = 1;
    s.w = (float)w, s.h = (float)h;
    return SUCCEEDED(d->CreateTexture2D(&td, nullptr, &s.texture)) && SUCCEEDED(d->CreateShaderResourceView(s.texture, &vd, &s.view)) &&
           (!target || SUCCEEDED(d->CreateRenderTargetView(s.texture, nullptr, &s.target)));
}

static DXGI_FORMAT stored(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ? DXGI_FORMAT_R8G8B8A8_TYPELESS : f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? DXGI_FORMAT_B8G8R8A8_TYPELESS : f;
}
static DXGI_FORMAT plain(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_UNORM;
        default: return f;
    }
}
static bool isLinear(DXGI_FORMAT f) { return f == DXGI_FORMAT_R16G16B16A16_FLOAT || f == DXGI_FORMAT_R11G11B10_FLOAT || f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; }

static bool prepare(ID3D11Device* d) {
    if (broken) return false;
    if (vertex) return true;
    const std::pair<const unsigned char*, size_t> code[ShaderCount] = {
        {code_deepen, sizeof code_deepen}, {code_gather, sizeof code_gather}, {code_clean, sizeof code_clean}, {code_lampLight, sizeof code_lampLight},
        {code_down, sizeof code_down}, {code_rise, sizeof code_rise}, {code_meter, sizeof code_meter}, {code_smooth, sizeof code_smooth},
        {code_compose, sizeof code_compose}, {code_defocus, sizeof code_defocus}, {code_finish, sizeof code_finish}, {code_ballot, sizeof code_ballot}, {code_soften, sizeof code_soften}};
    bool ok = SUCCEEDED(d->CreateVertexShader(code_vs, sizeof code_vs, nullptr, &vertex));
    for (int i = 0; i < ShaderCount && ok; i++) {
        ok = SUCCEEDED(d->CreatePixelShader(code[i].first, code[i].second, nullptr, &shader[i]));
        if (!ok) logf("shader %d was not accepted", i);
    }
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}, sb = bd;
    sb.ByteWidth = 16;
    ok = ok && SUCCEEDED(d->CreateSamplerState(&sd, &sampler)) && SUCCEEDED(d->CreateBuffer(&bd, nullptr, &constants)) && SUCCEEDED(d->CreateBuffer(&sb, nullptr, &stepData));
    D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT, 0}, time{D3D11_QUERY_TIMESTAMP, 0};
    for (int i = 0; i < timerFrames; i++) {
        d->CreateQuery(&disjoint, &whole[i]);
        for (auto& q : stamp[i]) d->CreateQuery(&time, &q);
    }
    if (!ok) {
        broken = true;
        logf("shaders disabled");
    }
    return ok;
}

static void dropScene() {
    for (auto* s : {&scene, &plainScene, &stage[0], &stage[1], &flat, &soft[0], &soft[1], &marks[0], &marks[1], &mist, &meter[0], &meter[1], &ballot}) drop(*s);
    for (int i = 0; i < chainLength; i++) drop(down[i]), drop(up[i]);
    drop(ballotRead);
    fitted = {};
    meterReady = false;
}

void reset() {
    drop(copy), drop(small[0]), drop(small[1]);
    copied = {};
    dropScene();
    drop(vertex), drop(sampler), drop(constants), drop(stepData);
    for (auto& s : shader) drop(s);
    for (int i = 0; i < timerFrames; i++) {
        drop(whole[i]), waiting[i] = false;
        for (auto& q : stamp[i]) drop(q);
    }
    for (int i = 0; i < 2; i++) drop(depth[i]), depthDesc[i] = {};
    broken = false;
}

int share(IUnknown* texture, const View& view) {
    std::lock_guard g(packetLock);
    static int next;
    Packet& p = packets[next];
    if (texture) texture->AddRef();
    drop(p.depth);
    p.depth = texture;
    p.view = view;
    int slot = next;
    next = (next + 1) % (int)std::size(packets);
    return slot;
}

View shared(int slot) {
    std::lock_guard g(packetLock);
    return packets[slot & 31].view;
}

static DXGI_FORMAT readable(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT: return DXGI_FORMAT_R32_FLOAT;
        case DXGI_FORMAT_R24G8_TYPELESS: case DXGI_FORMAT_D24_UNORM_S8_UINT: return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
        case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_D16_UNORM: return DXGI_FORMAT_R16_UNORM;
        default: return f;
    }
}
static DXGI_FORMAT storable(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_D32_FLOAT ? DXGI_FORMAT_R32_TYPELESS : f == DXGI_FORMAT_D24_UNORM_S8_UINT ? DXGI_FORMAT_R24G8_TYPELESS
         : f == DXGI_FORMAT_D32_FLOAT_S8X24_UINT ? DXGI_FORMAT_R32G8X24_TYPELESS : f == DXGI_FORMAT_D16_UNORM ? DXGI_FORMAT_R16_TYPELESS : f;
}

void keepDepth(ID3D11Device* d, ID3D11DeviceContext* c, int slot, bool front) {
    IUnknown* source = nullptr;
    {
        std::lock_guard g(packetLock);
        source = packets[slot & 31].depth;
        if (source) source->AddRef();
    }
    if (!source) return;
    ID3D11Texture2D* texture = nullptr;
    HRESULT hr = source->QueryInterface(IID_PPV_ARGS(&texture));
    source->Release();
    if (FAILED(hr)) return;
    D3D11_TEXTURE2D_DESC td;
    texture->GetDesc(&td);
    Surface& s = depth[front];
    D3D11_TEXTURE2D_DESC& had = depthDesc[front];
    if (had.Width != td.Width || had.Height != td.Height || had.Format != td.Format || had.SampleDesc.Count != td.SampleDesc.Count) {
        had = td;
        bool ok = td.SampleDesc.Count == 1 && td.ArraySize == 1 && make(d, s, td.Width, td.Height, storable(td.Format), false, readable(td.Format));
        if (!ok) drop(s);
        static int told;
        if (told++ < 6) logf("%s depth %ux%u format %d samples %u: %s", front ? "hands" : "scene", td.Width, td.Height, (int)td.Format, td.SampleDesc.Count, ok ? "ok" : "not usable");
    }
    if (s.texture) c->CopySubresourceRegion(s.texture, 0, 0, 0, 0, texture, 0, nullptr);
    texture->Release();
}

ID3D11ShaderResourceView* depthView(bool hands) { return depth[hands].view; }
bool depthTurned() { return !upright; }

static View demo;
void demoDepth() {
    demoWanted = late = demo.deep = true;
    demo.farPlane = 500;
    demo.sun[0] = 0.55f, demo.sun[1] = 0.62f, demo.sun[2] = -0.56f, demo.sun[3] = 1;
}
const View& demoView() { return demo; }
static void openDemo(ID3D11Device* d, ID3D11DeviceContext* c) {
    if (!demoWanted) return;
    demoWanted = false;
    std::vector<float> raw(960 * 540);
    FILE* f = fopen("depth.raw", "rb");
    if (!f) return;
    bool full = fread(raw.data(), 4, raw.size(), f) == raw.size();
    fclose(f);
    if (full && make(d, depth[0], 960, 540, DXGI_FORMAT_R32_FLOAT, false)) c->UpdateSubresource(depth[0].texture, 0, nullptr, raw.data(), 960 * 4, 0);
}

static bool fitScene(ID3D11Device* d, const D3D11_TEXTURE2D_DESC& src) {
    if (scene.texture && src.Width == fitted.Width && src.Height == fitted.Height && src.Format == fitted.Format) return true;
    dropScene();
    if (src.Width < 64 || src.Height < 64) return false;
    UINT w = src.Width, h = src.Height, hw = (w + 1) / 2, hh = (h + 1) / 2;
    auto wide = DXGI_FORMAT_R16G16B16A16_FLOAT, slim = DXGI_FORMAT_R11G11B10_FLOAT;
    bool ok = make(d, scene, w, h, stored(src.Format), false, plain(src.Format)) && make(d, plainScene, w, h, isLinear(plain(src.Format)) ? wide : DXGI_FORMAT_R8G8B8A8_UNORM) &&
              make(d, stage[0], w, h, wide) && make(d, stage[1], w, h, wide) && make(d, flat, hw, hh, DXGI_FORMAT_R32_FLOAT) && make(d, mist, hw, hh, wide);
    for (int i = 0; i < 2 && ok; i++) ok = make(d, soft[i], hw, hh, wide) && make(d, marks[i], hw, hh, DXGI_FORMAT_R8G8B8A8_UNORM) && make(d, meter[i], 1, 1, DXGI_FORMAT_R16_FLOAT);
    for (int i = 0; i < chainLength && ok; i++) ok = make(d, down[i], std::max(1u, w >> (i + 1)), std::max(1u, h >> (i + 1)), slim) && make(d, up[i], std::max(1u, w >> (i + 1)), std::max(1u, h >> (i + 1)), slim);
    ok = ok && make(d, ballot, 2, 1, DXGI_FORMAT_R32G32B32A32_FLOAT);
    D3D11_TEXTURE2D_DESC td{2, 1, 1, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0};
    ok = ok && SUCCEEDED(d->CreateTexture2D(&td, nullptr, &ballotRead));
    static int told;
    if (told++ < 6) logf("shader targets %ux%u format %d: %s", w, h, (int)src.Format, ok ? "ok" : "failed");
    if (!ok) dropScene();
    fitted = src;
    return ok;
}

static void bind(ID3D11DeviceContext* c) {
    c->IASetInputLayout(nullptr);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(vertex, nullptr, 0);
    c->PSSetSamplers(0, 1, &sampler);
    ID3D11Buffer* buffers[] = {constants, stepData};
    c->PSSetConstantBuffers(0, 2, buffers);
    c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    c->OMSetDepthStencilState(nullptr, 0);
    c->RSSetState(nullptr);
}

using Views = std::initializer_list<std::pair<int, ID3D11ShaderResourceView*>>;
static void run(ID3D11DeviceContext* c, Shader which, Views from, ID3D11RenderTargetView* to, float w, float h, float a = 0, float b = 0, float e = 0, ID3D11RenderTargetView* second = nullptr) {
    ID3D11ShaderResourceView *none[9] = {}, *views[9] = {};
    for (auto& [at, view] : from) views[at] = view;
    ID3D11RenderTargetView* targets[] = {to, second};
    D3D11_VIEWPORT vp{0, 0, w, h, 0, 1};
    float data[4] = {a, b, e, 0};
    c->PSSetShaderResources(0, 9, none);
    c->RSSetViewports(1, &vp);
    c->OMSetRenderTargets(second ? 2 : 1, targets, nullptr);
    c->UpdateSubresource(stepData, 0, nullptr, data, 0, 0);
    c->PSSetShader(shader[which], nullptr, 0);
    c->PSSetShaderResources(0, 9, views);
    c->Draw(3, 0);
    c->PSSetShaderResources(0, 9, none);
}
static void run(ID3D11DeviceContext* c, Shader which, Views from, const Surface& to, float a = 0, float b = 0, float e = 0) { run(c, which, from, to.target, to.w, to.h, a, b, e); }

void fit(ID3D11Device* d, ID3D11Texture2D* backbuffer) {
    D3D11_TEXTURE2D_DESC src;
    backbuffer->GetDesc(&src);
    if (!prepare(d) || (copy.texture && src.Width == copied.Width && src.Height == copied.Height && src.Format == copied.Format)) return;
    copied = src;
    bool ok = make(d, copy, src.Width, src.Height, stored(src.Format), false, plain(src.Format));
    for (auto& s : small) ok = ok && make(d, s, src.Width / 4 + 1, src.Height / 4 + 1, DXGI_FORMAT_R8G8B8A8_UNORM);
    logf("screen %ux%u format %d", src.Width, src.Height, (int)src.Format);
    if (!ok) drop(copy), drop(small[0]), drop(small[1]);
}

static void take(ID3D11DeviceContext* c, ID3D11Texture2D* to, ID3D11Texture2D* from) {
    D3D11_TEXTURE2D_DESC src;
    from->GetDesc(&src);
    if (src.SampleDesc.Count > 1) c->ResolveSubresource(to, 0, from, 0, plain(src.Format));
    else c->CopySubresourceRegion(to, 0, 0, 0, 0, from, 0, nullptr);
}

void capture(ID3D11Device*, ID3D11DeviceContext* c, ID3D11Texture2D* backbuffer) {
    if (broken || !vertex || !copy.texture || !small[1].target) return;
    take(c, copy.texture, backbuffer);
    bind(c);
    for (int i = 0; i < 6; i++) {
        float spread = 1 + float(i / 2) * 0.9f;
        const Surface& to = small[i & 1];
        run(c, Soften, {{0, i ? small[1 - (i & 1)].view : copy.view}}, to, i & 1 ? 0 : spread / to.w, i & 1 ? spread / to.h : 0);
    }
}

static void orient(ID3D11DeviceContext* c) {
    static int frame;
    static float straight, turned;
    if (votes >= 24 || frame++ % 12) return;
    run(c, Ballot, {{0, scene.view}, {2, depth[0].view}}, ballot);
    c->CopyResource(ballotRead, ballot.texture);
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(c->Map(ballotRead, 0, D3D11_MAP_READ, 0, &m))) return;
    float a = ((float*)m.pData)[0], b = ((float*)m.pData)[4];
    c->Unmap(ballotRead, 0);
    if (std::max(a, b) < 4) return;
    straight += a, turned += b;
    upright = straight >= turned;
    if (++votes == 24 || votes == 4) logf("depth direction: %s (%.1f against %.1f)", upright ? "same" : "flipped", straight, turned);
}

static void readTimers(ID3D11DeviceContext* c) {
    if (!waiting[timerAt]) return;
    waiting[timerAt] = false;
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT info;
    if (c->GetData(whole[timerAt], &info, sizeof info, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK || info.Disjoint || !info.Frequency) return;
    UINT64 at[stamps];
    for (int i = 0; i < stamps; i++)
        if (c->GetData(stamp[timerAt][i], &at[i], sizeof at[i], D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) return;
    for (int i = 0; i < CostCount; i++) {
        float ms = at[i + 1] > at[i] ? float(double(at[i + 1] - at[i]) * 1000 / double(info.Frequency)) : 0;
        spent[i] = spent[i] + (std::min(ms, 50.f) - spent[i]) * 0.1f;
    }
}

static void fill(Constants& k, const Look& look, const View& view, bool deep, DXGI_FORMAT target) {
    static const float slices[] = {1, 2, 2, 3, 4}, steps[] = {6, 6, 10, 12, 16}, taps[] = {12, 20, 32, 48, 64}, marches[] = {6, 8, 12, 16, 24};
    static int frame;
    int q = std::clamp(look.quality, 0, 4);
    auto set = [](float (&to)[4], float a, float b, float c, float d) { to[0] = a, to[1] = b, to[2] = c, to[3] = d; };
    set(k.px, 1 / scene.w, 1 / scene.h, 1 / flat.w, 1 / flat.h);
    set(k.tone, look.bloom, look.sharpen, look.vignette, look.night);
    set(k.color, look.contrast, look.saturation, look.warmth, look.exposure);
    set(k.film, look.filmic, look.grain, look.aberration, float(++frame % 64));
    set(k.air, deep ? look.haze : 0, look.bounce, look.farBlur, upright ? 0.f : 1.f);
    set(k.lens, view.nearPlane, view.farPlane, view.tangent, scene.w / scene.h);
    set(k.quality, slices[q], steps[q], taps[q], marches[q]);
    set(k.light, look.occlude, look.contact, look.glow, float(std::clamp(view.lamps, 0, lampLimit)));
    set(k.up, view.up[0], view.up[1], view.up[2], 0);
    std::copy(view.sun, view.sun + 4, k.sun);
    std::copy(look.tint, look.tint + 4, k.tint);
    std::copy(look.shade, look.shade + 4, k.shade);
    set(k.mode, isLinear(plain(fitted.Format)), isLinear(target), deep, look.adapt);
    set(k.front, view.front && depth[1].view, view.handsNear, view.handsFar, 0);
    std::copy(view.lamp, view.lamp + lampLimit, k.lamps);
}

bool enhance(ID3D11Device* d, ID3D11DeviceContext* c, ID3D11Texture2D* backbuffer, ID3D11RenderTargetView* target, const Look& look, const View& view) {
    D3D11_TEXTURE2D_DESC src;
    backbuffer->GetDesc(&src);
    if (!prepare(d) || !fitScene(d, src)) return false;
    openDemo(d, c);
    readTimers(c);
    bool timed = whole[timerAt] != nullptr;
    int mark = 0;
    auto stampNow = [&] { if (timed && stamp[timerAt][mark]) c->End(stamp[timerAt][mark]); mark++; };
    if (timed) c->Begin(whole[timerAt]);
    stampNow();

    bool wants = look.haze > 0 || look.bounce > 0 || look.farBlur > 0 || look.occlude > 0 || look.contact > 0 || look.glow > 0;
    bool deep = wants && view.deep && depth[0].view;
    take(c, scene.texture, backbuffer);
    bind(c);
    if (deep) orient(c);
    D3D11_RENDER_TARGET_VIEW_DESC out;
    target->GetDesc(&out);
    static Constants k;
    fill(k, look, view, deep, out.Format);
    c->UpdateSubresource(constants, 0, nullptr, &k, 0, 0);

    ID3D11ShaderResourceView *from = scene.view, *raw = depth[0].view, *hands = depth[1].view;
    if (look.smooth > 0) {
        run(c, Smooth, {{0, from}}, plainScene);
        from = plainScene.view;
    }
    stampNow();

    bool glows = look.bloom > 0 || look.adapt > 0 || (deep && (look.haze > 0 || look.bounce > 0));
    if (glows) {
        for (int i = 0; i < chainLength; i++) {
            const Surface& big = i ? down[i - 1] : scene;
            run(c, Down, {{0, i ? big.view : from}}, down[i], 1 / big.w, 1 / big.h, i ? 0.f : 1.f);
        }
        for (int i = chainLength - 2; i >= 0; i--) {
            const Surface& low = i == chainLength - 2 ? down[i + 1] : up[i + 1];
            run(c, Rise, {{0, down[i].view}, {1, low.view}}, up[i], 1 / low.w, 1 / low.h, 0.72f);
        }
    }
    if (look.adapt > 0) {
        run(c, Meter, {{0, down[4].view}, {1, meterReady ? meter[0].view : nullptr}}, meter[1], std::clamp(view.seconds * 1.2f, 0.004f, 1.f));
        std::swap(meter[0], meter[1]);
        meterReady = true;
    }
    stampNow();

    if (deep) {
        run(c, Deepen, {{2, raw}, {3, hands}}, flat);
        if (look.bounce > 0 || look.occlude > 0 || look.contact > 0) {
            run(c, Gather, {{1, down[1].view}, {4, flat.view}}, soft[0].target, flat.w, flat.h, 0, 0, 0, marks[0].target);
            for (int i = 0; i < 2; i++)
                run(c, Clean, {{4, flat.view}, {5, soft[i].view}, {6, marks[i].view}}, soft[1 - i].target, flat.w, flat.h, float(1 + i), flat.w, flat.h, marks[1 - i].target);
        } else {
            float open[4] = {0, 0, 0, 1}, lit[4] = {1, 1, 1, 1};
            c->ClearRenderTargetView(soft[0].target, open);
            c->ClearRenderTargetView(marks[0].target, lit);
        }
    }
    stampNow();
    if (deep) {
        if (look.glow > 0 && view.lamps > 0) {
            run(c, LampLight, {{4, flat.view}}, soft[1]);
            run(c, Clean, {{4, flat.view}, {5, soft[1].view}, {6, marks[0].view}}, mist.target, flat.w, flat.h, 1, flat.w, flat.h, marks[1].target);
        } else {
            float dark[4] = {};
            c->ClearRenderTargetView(mist.target, dark);
        }
    }
    stampNow();

    run(c, Compose, {{0, from}, {2, raw}, {3, hands}, {4, flat.view}, {5, soft[0].view}, {6, marks[0].view}, {7, mist.view}, {8, up[3].view}}, stage[0], flat.w, flat.h);
    bool blurred = deep && look.farBlur > 0;
    if (blurred) run(c, Defocus, {{0, stage[0].view}, {2, raw}, {3, hands}}, stage[1]);
    stampNow();
    run(c, Finish, {{0, stage[blurred].view}, {1, up[0].view}, {7, meter[0].view}}, target, scene.w, scene.h);
    stampNow();
    if (timed) {
        c->End(whole[timerAt]);
        waiting[timerAt] = true;
        timerAt = (timerAt + 1) % timerFrames;
    }
    return true;
}

void draw(ImDrawList* list, ImVec2 a, ImVec2 b, float r, float alpha) {
    ImVec2 size = ImGui::GetIO().DisplaySize;
    auto white = [&](float o) { return IM_COL32(255, 255, 255, int(o * alpha * 255)); };
    auto black = [&](float o) { return IM_COL32(0, 0, 0, int(o * alpha * 255)); };
    list->PushClipRect({0, 0}, size);
    for (int i = 1; i <= 10; i++) {
        float g = i * 2.2f;
        list->AddRect({a.x - g, a.y - g + 5}, {b.x + g, b.y + g + 5}, black(0.045f * (1 - i / 11.f)), r + g, 2.4f);
    }
    if (small[1].view) {
        ImVec2 c{(a.x + b.x) / 2, (a.y + b.y) / 2};
        auto uv = [&](ImVec2 p) { return ImVec2{(c.x + (p.x - c.x) * 0.94f) / size.x, (c.y + (p.y - c.y) * 0.94f) / size.y}; };
        list->AddImageRounded((ImTextureID)(intptr_t)small[1].view, a, b, uv(a), uv(b), white(1), r);
        list->AddRectFilled(a, b, IM_COL32(14, 16, 22, int(alpha * 72)), r);
    } else {
        list->AddRectFilled(a, b, IM_COL32(18, 20, 26, int(alpha * 225)), r);
    }
    int from = list->VtxBuffer.Size;
    list->AddRectFilled(a, b, white(1), r);
    for (int i = from; i < list->VtxBuffer.Size; i++) {
        ImDrawVert& v = list->VtxBuffer[i];
        float t = ((v.pos.x - a.x) * 0.35f + (v.pos.y - a.y)) / ((b.x - a.x) * 0.35f + (b.y - a.y));
        float o = 0.13f * (1 - t) * (1 - t) + 0.015f;
        v.col = (v.col & 0x00FFFFFF) | (ImU32(((v.col >> 24) / 255.f) * o * 255) << 24);
    }
    from = list->VtxBuffer.Size;
    list->AddRect({a.x + 0.5f, a.y + 0.5f}, {b.x - 0.5f, b.y - 0.5f}, white(1), r, 1.2f);
    for (int i = from; i < list->VtxBuffer.Size; i++) {
        ImDrawVert& v = list->VtxBuffer[i];
        float t = ((v.pos.x - a.x) / (b.x - a.x) + (v.pos.y - a.y) / (b.y - a.y)) / 2;
        float o = 0.09f + 0.36f * (1 - t) * (1 - t) + 0.10f * t * t * t;
        v.col = (v.col & 0x00FFFFFF) | (ImU32(((v.col >> 24) / 255.f) * o * 255) << 24);
    }
    list->PopClipRect();
}
}
