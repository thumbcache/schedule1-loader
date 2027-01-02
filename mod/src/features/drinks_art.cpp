#include "drinks_art.hpp"
#include "common.hpp"
#include "packed_core.hpp"
#include <algorithm>
#include <cstdint>
#include <d3d11.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <vector>

namespace drinks::art {
struct Header { char magic[4]; uint32_t version, width, height, format, mips; };

static ID3D11Device* device;
static std::map<std::string, ID3D11ShaderResourceView*> ready;

static std::vector<char> readFile(const std::string& name) {
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"drinks" / (name + ".ltex"), std::ios::binary);
    return packed::open({std::istreambuf_iterator<char>(in), {}});
}

static ID3D11ShaderResourceView* load(const std::string& name) {
    auto bytes = readFile(name);
    Header h;
    if (bytes.size() < sizeof h) return nullptr;
    memcpy(&h, bytes.data(), sizeof h);
    if (memcmp(h.magic, "LTEX", 4) || h.version != 1 || h.format != 25 || !h.width || !h.height || h.width > 4096 || h.height > 4096 || !h.mips || h.mips > 13) return nullptr;
    std::vector<D3D11_SUBRESOURCE_DATA> levels;
    size_t at = sizeof h;
    for (uint32_t i = 0, w = h.width, y = h.height; i < h.mips; i++, w = std::max(w / 2, 1u), y = std::max(y / 2, 1u)) {
        UINT row = (w + 3) / 4 * 16;
        size_t size = size_t(row) * ((y + 3) / 4);
        if (at + size > bytes.size()) return nullptr;
        levels.push_back({bytes.data() + at, row, 0});
        at += size;
    }
    D3D11_TEXTURE2D_DESC d{h.width, h.height, h.mips, 1, DXGI_FORMAT_BC7_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    ID3D11Texture2D* texture = nullptr;
    ID3D11ShaderResourceView* view = nullptr;
    if (FAILED(device->CreateTexture2D(&d, levels.data(), &texture))) return nullptr;
    if (FAILED(device->CreateShaderResourceView(texture, nullptr, &view))) view = nullptr;
    texture->Release();
    return view;
}

ImTextureID find(const std::string& name) {
    void* backend = ImGui::GetIO().BackendRendererUserData;
    ID3D11Device* next = backend ? *(ID3D11Device**)backend : nullptr;
    if (!next) return {};
    if (next != device) {
        for (auto& [key, view] : ready)
            if (view) view->Release();
        ready.clear();
        device = next;
    }
    auto it = ready.find(name);
    if (it == ready.end()) {
        it = ready.emplace(name, load(name)).first;
        if (!it->second) logf("drinks: picture %s failed", name.c_str());
    }
    return (ImTextureID)(uintptr_t)it->second;
}
}
