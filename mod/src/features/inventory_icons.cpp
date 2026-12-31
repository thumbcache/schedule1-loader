#include "common.hpp"
#include "inventory.hpp"
#include <algorithm>
#include <cmath>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <map>
#include <mutex>

namespace inv::icons {
struct Offer { std::string id; IUnknown* texture; ImVec2 a, b; };
static std::mutex lock;
static std::vector<Offer> waiting;
static std::map<std::string, bool> seen;
static bool dropAll;

static ID3D11Device* device;
static ID3D11VertexShader* vertex;
static ID3D11PixelShader* pixel;
static ID3D11Buffer* constants;
static ID3D11SamplerState* sampler;
static ID3D11RasterizerState* raster;
static std::map<std::string, ID3D11ShaderResourceView*> ready;
static std::vector<ID3D11ShaderResourceView*> old;
static constexpr int size = 128;

static const char* source = R"(
cbuffer C : register(b0) { float2 a, b; float taps; float encode; float2 pad; };
Texture2D image : register(t0);
SamplerState smooth : register(s0);
struct P { float4 at : SV_Position; float2 uv : TEXCOORD0; };
P vs(uint i : SV_VertexID) {
    P o;
    float2 t = float2((i << 1) & 2, i & 2);
    o.uv = t;
    o.at = float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}
float4 ps(P p) : SV_Target {
    float4 sum = 0;
    float3 flat = 0;
    int n = (int)taps;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float2 uv = p.uv + (float2(x, y) + 0.5 - taps * 0.5) / taps / 128;
            float4 c = image.SampleLevel(smooth, lerp(a, b, saturate(uv)), 0);
            sum += float4(c.rgb * c.a, c.a);
            flat += c.rgb;
        }
    float3 rgb = sum.a > 0.001 ? sum.rgb / sum.a : flat / (n * n);
    if (encode > 0.5) rgb = pow(max(rgb, 0), 1 / 2.2);
    return float4(rgb, sum.a / (n * n));
}
)";

template <class T> static void release(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

static ID3DBlob* compile(const char* entry, const char* target) {
    ID3DBlob *code = nullptr, *problem = nullptr;
    if (FAILED(D3DCompile(source, strlen(source), nullptr, nullptr, nullptr, entry, target, 0, 0, &code, &problem)))
        logf("inventory icon shader: %s", problem ? (const char*)problem->GetBufferPointer() : "failed");
    release(problem);
    return code;
}

static bool setup(ID3D11Device* next) {
    static bool failed;
    if (device == next) return !failed;
    for (auto& [id, view] : ready) release(view);
    ready.clear();
    release(vertex), release(pixel), release(constants), release(sampler), release(raster);
    device = next;
    failed = true;
    ID3DBlob *v = compile("vs", "vs_5_0"), *p = compile("ps", "ps_5_0");
    D3D11_BUFFER_DESC b{32, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    D3D11_SAMPLER_DESC s{};
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    D3D11_RASTERIZER_DESC r{};
    r.FillMode = D3D11_FILL_SOLID;
    r.CullMode = D3D11_CULL_NONE;
    failed = !v || !p || FAILED(device->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vertex)) ||
             FAILED(device->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &pixel)) ||
             FAILED(device->CreateBuffer(&b, nullptr, &constants)) || FAILED(device->CreateSamplerState(&s, &sampler)) ||
             FAILED(device->CreateRasterizerState(&r, &raster));
    release(v), release(p);
    logf("inventory icons: %s", failed ? "setup failed" : "ready");
    return !failed;
}

static DXGI_FORMAT plain(DXGI_FORMAT f, bool& linear) {
    linear = false;
    switch (f) {
        case DXGI_FORMAT_BC1_TYPELESS: return DXGI_FORMAT_BC1_UNORM;
        case DXGI_FORMAT_BC3_TYPELESS: return DXGI_FORMAT_BC3_UNORM;
        case DXGI_FORMAT_BC7_TYPELESS: return DXGI_FORMAT_BC7_UNORM;
        case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_BC1_UNORM_SRGB: case DXGI_FORMAT_BC3_UNORM_SRGB: case DXGI_FORMAT_BC7_UNORM_SRGB:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: linear = true; return f;
        default: return f;
    }
}

static ID3D11ShaderResourceView* shrink(const Offer& offer) {
    ID3D11Texture2D *from = nullptr, *to = nullptr;
    ID3D11ShaderResourceView *in = nullptr, *out = nullptr;
    ID3D11RenderTargetView* target = nullptr;
    ID3D11DeviceContext *now = nullptr, *later = nullptr;
    ID3D11CommandList* list = nullptr;
    ID3D11Device* owner = nullptr;
    if (FAILED(offer.texture->QueryInterface(IID_PPV_ARGS(&from)))) return nullptr;
    from->GetDevice(&owner);
    D3D11_TEXTURE2D_DESC d{};
    from->GetDesc(&d);
    bool linear, ok = owner == device && d.SampleDesc.Count == 1 && (d.BindFlags & D3D11_BIND_SHADER_RESOURCE);
    D3D11_SHADER_RESOURCE_VIEW_DESC v{};
    v.Format = plain(d.Format, linear);
    v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    v.Texture2D.MipLevels = 1;
    D3D11_TEXTURE2D_DESC t{};
    t.Width = t.Height = size;
    t.ArraySize = t.SampleDesc.Count = 1;
    t.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    t.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    t.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ok = ok && SUCCEEDED(device->CreateShaderResourceView(from, &v, &in)) && SUCCEEDED(device->CreateTexture2D(&t, nullptr, &to)) &&
         SUCCEEDED(device->CreateRenderTargetView(to, nullptr, &target)) && SUCCEEDED(device->CreateDeferredContext(0, &later));
    if (ok) {
        float wide = std::max(std::fabs(offer.b.x - offer.a.x) * d.Width, std::fabs(offer.b.y - offer.a.y) * d.Height);
        float c[8] = {offer.a.x, offer.a.y, offer.b.x, offer.b.y, std::clamp(std::ceil(wide / size), 1.f, 8.f), linear ? 1.f : 0.f, 0, 0};
        D3D11_VIEWPORT port{0, 0, size, size, 0, 1};
        later->UpdateSubresource(constants, 0, nullptr, c, 0, 0);
        later->OMSetRenderTargets(1, &target, nullptr);
        later->RSSetViewports(1, &port);
        later->RSSetState(raster);
        later->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        later->VSSetShader(vertex, nullptr, 0);
        later->PSSetShader(pixel, nullptr, 0);
        later->PSSetConstantBuffers(0, 1, &constants);
        later->PSSetShaderResources(0, 1, &in);
        later->PSSetSamplers(0, 1, &sampler);
        later->Draw(3, 0);
        later->OMSetRenderTargets(0, nullptr, nullptr);
        ok = SUCCEEDED(device->CreateShaderResourceView(to, nullptr, &out));
        if (ok) later->GenerateMips(out);
        if (ok && SUCCEEDED(later->FinishCommandList(FALSE, &list))) {
            device->GetImmediateContext(&now);
            now->ExecuteCommandList(list, TRUE);
        } else release(out);
    }
    static bool told;
    if (!told) logf("inventory icon: %ux%u format %d %s", d.Width, d.Height, (int)d.Format, out ? "ok" : "failed");
    told = true;
    release(now), release(list), release(later), release(target), release(in), release(to), release(owner), release(from);
    return out;
}

void offer(const std::string& id, void* texture, ImVec2 a, ImVec2 b) {
    std::lock_guard g(lock);
    if (seen[id] || !texture) return;
    seen[id] = true;
    ((IUnknown*)texture)->AddRef();
    waiting.push_back({id, (IUnknown*)texture, a, b});
}

bool known(const std::string& id) {
    std::lock_guard g(lock);
    auto it = seen.find(id);
    return it != seen.end() && it->second;
}

void reset() {
    std::lock_guard g(lock);
    for (auto& w : waiting) w.texture->Release();
    waiting.clear();
    seen.clear();
    dropAll = true;
}

void prepare() {
    void* backend = ImGui::GetIO().BackendRendererUserData;
    ID3D11Device* next = backend ? *(ID3D11Device**)backend : nullptr;
    for (auto*& view : old) release(view);
    old.clear();
    std::vector<Offer> batch;
    {
        std::lock_guard g(lock);
        if (device && next != device) {
            for (auto& [id, view] : ready) seen.erase(id);
            dropAll = false;
        }
        if (dropAll) {
            for (auto& [id, view] : ready) old.push_back(view);
            ready.clear();
            dropAll = false;
        }
        while (!waiting.empty() && batch.size() < 6) {
            batch.push_back(waiting.back());
            waiting.pop_back();
        }
    }
    bool usable = next && setup(next);
    for (auto& o : batch) {
        if (usable)
            if (auto* view = shrink(o)) {
                auto& place = ready[o.id];
                if (place) old.push_back(place);
                place = view;
            }
        o.texture->Release();
    }
}

ImTextureID find(const std::string& id) {
    auto it = ready.find(id);
    return it == ready.end() ? ImTextureID{} : (ImTextureID)(uintptr_t)it->second;
}
}
